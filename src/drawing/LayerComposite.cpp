#include "drawing/LayerComposite.h"
#include <functional>

#include <cmath>

#include <QDataStream>
#include <QIODevice>

#include "drawing/Filters.h"

namespace flippad {

namespace {
QByteArray effectsKey(const CelRaster& in, const QList<LayerEffect>& effects, double scale, const QRect& limit)
{
    QByteArray key;
    QDataStream s(&key, QIODevice::WriteOnly);
    s << quint8('E') << in.image.cacheKey() << in.origin << scale << limit;
    for (const LayerEffect& e : effects)
        if (e.enabled)
            s << quint8(e.type) << e.hue << e.saturation << e.brightness << e.radius << e.amount << e.monochrome << e.seed;
    return key;
}
} // namespace

CelRaster EffectCache::lookup(const QByteArray& key)
{
    auto it = entries_.find(key);
    if (it == entries_.end())
        return {};
    it->used = ++tick_;
    return it->raster;
}

void EffectCache::insert(const QByteArray& key, const CelRaster& raster)
{
    const qint64 size = raster.image.sizeInBytes();
    if (size > budget_)
        return;
    while (bytes_ + size > budget_ && !entries_.isEmpty()) { // sai o usado há mais tempo
        auto oldest = entries_.begin();
        for (auto it = entries_.begin(); it != entries_.end(); ++it)
            if (it->used < oldest->used)
                oldest = it;
        bytes_ -= oldest->bytes;
        entries_.erase(oldest);
    }
    entries_.insert(key, Entry{raster, size, ++tick_});
    bytes_ += size;
}

void EffectCache::clear()
{
    entries_.clear();
    bytes_ = 0;
    live_ = {};
}

CelRaster EffectCache::effects(const CelRaster& in, const QList<LayerEffect>& effects, double scale, const QRect& limit)
{
    if (in.isNull() || !filters::hasEnabled(effects))
        return in;
    const QByteArray key = effectsKey(in, effects, scale, limit);
    CelRaster out = lookup(key);
    if (out.isNull()) {
        out = filters::applyChain(in, effects, scale, limit);
        insert(key, out);
    }
    return out;
}

CelRaster EffectCache::effectsLive(quint64 source, const CelRaster& in, const QList<LayerEffect>& effects, double scale,
                                   const QRect& limit, const QRect& dirty)
{
    if (in.isNull() || !filters::hasEnabled(effects))
        return in;
    const bool same = !live_.out.isNull() && live_.source == source && live_.inRect == in.rect() && live_.effects == effects &&
                      live_.scale == scale && live_.limit == limit;
    if (same && live_.inKey == in.image.cacheKey())
        return live_.out; // nada mudou desde o último pedido
    if (same && !dirty.isEmpty()) {
        // alcance da cadeia inteira (+2 por efeito: as caixas do desfoque podem ler um pouco além de 3σ)
        int reach = 0;
        for (const LayerEffect& e : effects)
            if (e.enabled)
                reach += int(std::ceil(filters::reach(e) * scale)) + 2;
        const QRect area = live_.out.rect();
        const QRect changed = dirty.adjusted(-reach, -reach, reach, reach).intersected(area);    // saída afetada
        const QRect input = changed.adjusted(-reach, -reach, reach, reach).intersected(area);   // o que ela lê
        if (!changed.isEmpty()) {
            QImage work(input.size(), QImage::Format_ARGB32_Premultiplied);
            work.fill(Qt::transparent);
            {
                QPainter p(&work);
                p.setCompositionMode(QPainter::CompositionMode_Source);
                p.drawImage(in.origin - input.topLeft(), in.image);
            }
            for (const LayerEffect& e : effects)
                if (e.enabled)
                    filters::apply(work, input.topLeft(), e, scale);
            QPainter p(&live_.out.image); // normalmente sem cópia: ninguém mais segura esta imagem entre duas pinturas
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.drawImage(changed.topLeft() - area.topLeft(), work, changed.translated(-input.topLeft()));
        }
        live_.inKey = in.image.cacheKey();
        return live_.out;
    }
    live_.source = source;
    live_.inKey = in.image.cacheKey();
    live_.inRect = in.rect();
    live_.effects = effects;
    live_.scale = scale;
    live_.limit = limit;
    live_.out = filters::applyChain(in, effects, scale, limit);
    live_.out.image.detach(); // só o cache ao vivo escreve nela
    return live_.out;
}

CelRaster EffectCache::masked(const CelRaster& layer, const CelRaster& mask, LayerMask mode)
{
    QByteArray key;
    {
        QDataStream s(&key, QIODevice::WriteOnly);
        s << quint8('M') << layer.image.cacheKey() << layer.origin << mask.image.cacheKey() << mask.origin << quint8(mode);
    }
    CelRaster out = lookup(key);
    if (out.isNull()) {
        out = applyMask(layer, mask, mode);
        if (!out.isNull())
            insert(key, out);
    }
    return out;
}

CelRaster applyMask(const CelRaster& layer, const CelRaster& mask, LayerMask mode)
{
    if (layer.isNull() || mask.isNull())
        return {};
    const QRect area = layer.rect().intersected(mask.rect());
    if (area.isEmpty())
        return {};
    QImage out(area.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < area.height(); ++y) {
        const QRgb* src = reinterpret_cast<const QRgb*>(layer.image.constScanLine(area.top() + y - layer.origin.y())) +
                          (area.left() - layer.origin.x());
        const QRgb* m = reinterpret_cast<const QRgb*>(mask.image.constScanLine(area.top() + y - mask.origin.y())) +
                        (area.left() - mask.origin.x());
        QRgb* dst = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < area.width(); ++x) {
            // pré-multiplicado: o "brilho" já vem multiplicado pelo alfa (luminância × alfa)
            const int k = mode == LayerMask::Luminance ? (qRed(m[x]) * 299 + qGreen(m[x]) * 587 + qBlue(m[x]) * 114 + 500) / 1000
                                                       : qAlpha(m[x]);
            const QRgb p = src[x];
            dst[x] = qRgba((qRed(p) * k + 127) / 255, (qGreen(p) * k + 127) / 255, (qBlue(p) * k + 127) / 255, (qAlpha(p) * k + 127) / 255);
        }
    }
    return CelRaster{out, area.topLeft()};
}

QList<LayerSurface> composeLayers(const QList<Layer>& layers, const std::function<CelRaster(const Layer&)>& rasterOf, double scale,
                                  const QRect& limit, EffectCache* cache, const std::function<std::optional<QRect>(const Layer&)>& liveDirtyOf)
{
    QHash<int, CelRaster> done; // índice -> raster com efeitos (calculado só quando alguém precisa)
    const auto post = [&](int i) -> CelRaster {
        const auto it = done.constFind(i);
        if (it != done.constEnd())
            return *it;
        const CelRaster raw = rasterOf(layers[i]);
        const std::optional<QRect> live = liveDirtyOf ? liveDirtyOf(layers[i]) : std::nullopt;
        const CelRaster r = cache && live ? cache->effectsLive(layers[i].id, raw, layers[i].effects, scale, limit, *live)
                            : cache       ? cache->effects(raw, layers[i].effects, scale, limit)
                                          : filters::applyChain(raw, layers[i].effects, scale, limit);
        done.insert(i, r);
        return r;
    };
    QList<LayerSurface> out;
    int base = -1; // última camada sem máscara (a base de um recorte)
    for (int i = 0; i < layers.size(); ++i) {
        const Layer& layer = layers[i];
        const LayerMask mask = i == 0 ? LayerMask::None : layer.mask; // a de baixo de todas não tem o que usar
        if (mask == LayerMask::None)
            base = i;
        if (mask == LayerMask::Alpha || mask == LayerMask::Luminance) { // a camada de baixo vira máscara: não aparece
            for (int k = int(out.size()) - 1; k >= 0; --k)
                if (out[k].index == i - 1) {
                    out.removeAt(k);
                    break;
                }
        }
        if (!layer.visible)
            continue;
        CelRaster r = post(i);
        if (r.isNull())
            continue;
        if (mask == LayerMask::Clip) {
            if (base < 0 || base == i || !layers[base].visible)
                continue;
            const CelRaster m = post(base);
            r = cache ? cache->masked(r, m, LayerMask::Clip) : applyMask(r, m, LayerMask::Clip);
        } else if (mask != LayerMask::None) {
            const CelRaster m = post(i - 1);
            r = cache ? cache->masked(r, m, mask) : applyMask(r, m, mask);
        }
        if (r.isNull())
            continue;
        out.append(LayerSurface{layer.id, i, r, layer.opacity, compositionModeFor(layer.blend)});
    }
    return out;
}

} // namespace flippad
