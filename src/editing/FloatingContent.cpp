#include "editing/FloatingContent.h"
#include <climits>

#include <algorithm>
#include <cmath>

#include <QPainter>

#include "drawing/Filters.h"

namespace flippad {

namespace {
// linha da máscara (Alpha8) correspondente à linha `y` do quadro; a coluna 0 é x = área.left()
const uchar* maskRow(const SelectionMask& mask, int y)
{
    const QRect a = mask.area();
    if (y < a.top() || y > a.bottom())
        return nullptr;
    return mask.image().constScanLine(y - a.top());
}

// pixel pré-multiplicado × k/255 (k = 0..255), arredondado
QRgb scaled(QRgb p, int k)
{
    return qRgba((qRed(p) * k + 127) / 255, (qGreen(p) * k + 127) / 255, (qBlue(p) * k + 127) / 255, (qAlpha(p) * k + 127) / 255);
}
} // namespace

FloatingSelection::FloatingSelection(const CelRaster& base, const SelectionMask& mask, const QRect& limit)
    : base_(base)
    , limit_(limit)
{
    if (base.isNull())
        return;
    const QRect sel = mask.bounds().intersected(base.rect());
    hole_ = base.image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    holeChanged_ = sel;
    QImage selected(sel.size().isEmpty() ? QSize(1, 1) : sel.size(), QImage::Format_ARGB32_Premultiplied);
    selected.fill(Qt::transparent);
    int x0 = INT_MAX, y0 = INT_MAX, x1 = INT_MIN, y1 = INT_MIN;
    for (int y = sel.top(); y <= sel.bottom() && !sel.isEmpty(); ++y) {
        QRgb* h = reinterpret_cast<QRgb*>(hole_.scanLine(y - base.origin.y()));
        QRgb* f = reinterpret_cast<QRgb*>(selected.scanLine(y - sel.top()));
        const uchar* m = maskRow(mask, y) + (sel.left() - mask.area().left()); // sel está dentro da área da máscara
        for (int x = sel.left(); x <= sel.right(); ++x) {
            const int c = m[x - sel.left()];
            const QRgb p = h[x - base.origin.x()];
            if (c == 0 || qAlpha(p) == 0)
                continue;
            f[x - sel.left()] = scaled(p, c);
            h[x - base.origin.x()] = scaled(p, 255 - c);
            x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
        }
    }
    if (x1 < x0)
        return; // nada com tinta dentro da seleção
    sourceRect_ = QRect(QPoint(x0, y0), QPoint(x1, y1));
    floating_ = selected.copy(sourceRect_.translated(-sel.topLeft()));
    // a seleção pegou TODA a tinta, por inteiro?
    whole_ = true;
    const QRect area = mask.area();
    for (int y = 0; y < base.image.height() && whole_; ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(base.image.constScanLine(y));
        const int cy = base.origin.y() + y;
        const uchar* m = maskRow(mask, cy);
        for (int x = 0; x < base.image.width(); ++x) {
            if (!qAlpha(row[x]))
                continue;
            const int cx = base.origin.x() + x;
            if (!m || cx < area.left() || cx > area.right() || m[cx - area.left()] < 255) {
                whole_ = false;
                break;
            }
        }
    }
}

FloatingSelection FloatingSelection::placing(const CelRaster& base, const QImage& image, const QRect& limit)
{
    FloatingSelection f;
    if (image.isNull())
        return f;
    f.base_ = base;
    f.limit_ = limit;
    if (!base.isNull())
        f.hole_ = base.image.convertToFormat(QImage::Format_ARGB32_Premultiplied); // o desenho continua inteiro
    f.floating_ = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    f.sourceRect_ = QRect(QPoint(0, 0), image.size());
    f.whole_ = false; // nunca vetorial: a imagem é feita de pixels
    return f;
}

QRect FloatingSelection::affectedRect(const QTransform& m) const
{
    if (isEmpty())
        return {};
    const QRect moved = m.mapRect(QRectF(sourceRect_)).toAlignedRect().adjusted(-1, -1, 1, 1); // folga da suavização
    QRect r = holeChanged_.united(moved);
    if (!limit_.isEmpty())
        r = r.intersected(limit_);
    return r;
}

CelRaster FloatingSelection::compose(const QTransform& m) const
{
    const QRect area = affectedRect(m);
    if (area.isEmpty())
        return {};
    QImage out(area.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.drawImage(base_.origin - area.topLeft(), hole_); // o resto do desenho, exato
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true); // reamostragem bilinear, a partir do original
    p.setWorldTransform(m * QTransform::fromTranslate(-area.left(), -area.top()));
    p.drawImage(sourceRect_.topLeft(), floating_);
    p.end();
    return CelRaster{out, area.topLeft()};
}

CelRaster filterWithinSelection(const CelRaster& base, const SelectionMask& mask, const QList<LayerEffect>& effects, const QRect& limit)
{
    if (base.isNull() || !filters::hasEnabled(effects))
        return {};
    int reach = 0;
    for (const LayerEffect& e : effects)
        if (e.enabled)
            reach += filters::reach(e);
    // só onde há tinta (mais o alcance do filtro): o transparente longe do desenho continua transparente
    QRect region = mask.bounds().intersected(base.rect().adjusted(-reach, -reach, reach, reach));
    if (!limit.isEmpty())
        region = region.intersected(limit);
    if (region.isEmpty())
        return {};
    QRect input = region.adjusted(-reach, -reach, reach, reach);
    if (!limit.isEmpty())
        input = input.intersected(limit);
    QImage work(input.size(), QImage::Format_ARGB32_Premultiplied);
    work.fill(Qt::transparent);
    {
        QPainter p(&work);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(base.origin - input.topLeft(), base.image);
    }
    const QImage original = work.copy(region.translated(-input.topLeft()));
    for (const LayerEffect& e : effects)
        if (e.enabled)
            filters::apply(work, input.topLeft(), e, 1.0);
    QImage out = original;
    for (int y = 0; y < region.height(); ++y) {
        QRgb* o = reinterpret_cast<QRgb*>(out.scanLine(y));
        const QRgb* f = reinterpret_cast<const QRgb*>(work.constScanLine(region.top() - input.top() + y)) + (region.left() - input.left());
        const uchar* m = maskRow(mask, region.top() + y) + (region.left() - mask.area().left()); // region está dentro da área
        for (int x = 0; x < region.width(); ++x) {
            const int c = m[x];
            if (c == 0)
                continue; // fora da seleção: o pixel original, exato
            if (c == 255) {
                o[x] = f[x];
                continue;
            }
            const QRgb a = o[x], b = f[x];
            const auto mix = [c](int u, int v) { return u + ((v - u) * c + (v >= u ? 127 : -127)) / 255; };
            o[x] = qRgba(mix(qRed(a), qRed(b)), mix(qGreen(a), qGreen(b)), mix(qBlue(a), qBlue(b)), mix(qAlpha(a), qAlpha(b)));
        }
    }
    return CelRaster{out, region.topLeft()};
}

CelRaster pasted(const CelRaster& base, const CelRaster& part)
{
    if (part.isNull())
        return base;
    if (base.isNull())
        return part;
    const QRect area = base.rect().united(part.rect());
    QImage out(area.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.drawImage(base.origin - area.topLeft(), base.image);
    p.drawImage(part.origin - area.topLeft(), part.image);
    p.end();
    return CelRaster{out, area.topLeft()};
}

} // namespace flippad
