#include "rendering/FrameRenderer.h"
#include "drawing/LineBoil.h"

#include "drawing/Filters.h"

#include <cmath>

#include <QPen>

#include "drawing/LayerComposite.h"
#include "drawing/Paper.h"
#include "drawing/StrokeRasterizer.h"
#include "drawing/StrokeRenderer.h"

namespace flippad {
namespace {

// Desenha só a parte do raster esparso que cobre `clip` (coordenadas do painter). O raster ocupa
// `r.rect()` no canvas; `canvas` é o tamanho do canvas (define a escala até `target`).
void drawRasterRegion(QPainter& painter, const QRectF& target, const QSize& canvas, const CelRaster& r,
                      const QRectF& clip)
{
    if (r.isNull())
        return;
    const qreal sx = target.width() / canvas.width();
    const qreal sy = target.height() / canvas.height();
    if (sx <= 0 || sy <= 0)
        return;
    const QRectF imageTarget(target.left() + r.origin.x() * sx, target.top() + r.origin.y() * sy,
                             r.image.width() * sx, r.image.height() * sy);
    const QRectF visible = imageTarget.intersected(clip);
    if (visible.isEmpty())
        return;
    QRectF src((visible.left() - imageTarget.left()) / sx - 1.0, (visible.top() - imageTarget.top()) / sy - 1.0,
               visible.width() / sx + 2.0, visible.height() / sy + 2.0);
    src = src.intersected(QRectF(QPointF(0, 0), QSizeF(r.image.size())));
    if (src.isEmpty())
        return;
    const QRectF dst(imageTarget.left() + src.left() * sx, imageTarget.top() + src.top() * sy, src.width() * sx,
                     src.height() * sy);
    painter.drawImage(dst, r.image, src);
}

void drawGrid(QPainter& painter, const QRectF& target, const QSize& canvas, int spacing, const QRectF& clip)
{
    const qreal stepX = spacing * target.width() / canvas.width();
    const qreal stepY = spacing * target.height() / canvas.height();
    if (stepX < 4 || stepY < 4)
        return; // grade densa demais para ser útil
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(QPen(gridColor(), 1));
    for (qreal x = target.left(); x <= clip.right(); x += stepX) {
        if (x >= clip.left() - 1)
            painter.drawLine(QLineF(std::round(x), clip.top(), std::round(x), clip.bottom()));
    }
    for (qreal y = target.top(); y <= clip.bottom(); y += stepY) {
        if (y >= clip.top() - 1)
            painter.drawLine(QLineF(clip.left(), std::round(y), clip.right(), std::round(y)));
    }
}

} // namespace

QImage FrameRenderer::tinted(const QImage& image, const QColor& color)
{
    const quint64 key = quint64(image.cacheKey()) * 1000003ULL ^ quint64(color.rgba());
    const auto it = tintCache_.constFind(key);
    if (it != tintCache_.constEnd())
        return *it;
    QImage out = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
        QPainter p(&out);
        p.setCompositionMode(QPainter::CompositionMode_SourceIn); // mantém o alfa do desenho, troca a cor
        p.fillRect(out.rect(), QColor(color.red(), color.green(), color.blue()));
    }
    if (tintCache_.size() >= 2 * kMaxOnionFrames + 2)
        tintCache_.clear(); // só os fantasmas da tela atual importam
    tintCache_.insert(key, out);
    return out;
}

FrameRenderer::FrameRenderer(DrawingEngine* engine, QObject* parent)
    : QObject(parent)
    , engine_(engine)
{
    connect(engine_->document(), &AnimationDocument::frameRemoved, this,
            [this](int, quint64 id) { frameThumbs_.remove(id); });

    // Pré-carga: acompanha o quadro atual; mudanças estruturais invalidam o mapeamento índice -> quadro.
    AnimationDocument* doc = engine_->document();
    connect(doc, &AnimationDocument::currentFrameChanged, this, [this](quint64, int index) {
        if (prefetch_)
            prefetchAround(index);
    });
    const auto restart = [this] {
        if (!prefetch_)
            return;
        lastPrefetchIndex_ = -1;
        prefetchAround(engine_->document()->currentIndex());
    };
    connect(doc, &AnimationDocument::frameInserted, this, restart);
    connect(doc, &AnimationDocument::frameRemoved, this, restart);
    connect(doc, &AnimationDocument::frameMoved, this, restart);

    // Traço ao vivo numa camada com efeitos (V.3 fase 5): junta as regiões sujas para a vista refazer os efeitos só ali.
    connect(engine_, &DrawingEngine::celImageChanged, this, [this](quint64 frame, quint64 layer, const QRect& dirty) {
        if (!engine_->isStroking())
            return;
        if (FrameId(frame) != liveFrame_ || LayerId(layer) != liveLayer_) {
            liveFrame_ = frame;
            liveLayer_ = layer;
            liveDirty_ = QRect();
            liveFull_ = true;
        }
        if (dirty.isEmpty())
            liveFull_ = true; // "a célula inteira"
        else
            liveDirty_ = liveDirty_.united(dirty);
    });
    connect(engine_, &DrawingEngine::strokingChanged, this, [this](bool) {
        liveFrame_ = kInvalidFrameId;
        liveLayer_ = kInvalidLayerId;
        liveDirty_ = QRect();
        liveFull_ = true;
        effects_.resetLive();
    });
}

void FrameRenderer::setPrefetchEnabled(bool enabled)
{
    if (enabled == prefetch_)
        return;
    prefetch_ = enabled;
    if (enabled) {
        lastPrefetchIndex_ = -1;
        prefetchAround(engine_->document()->currentIndex());
    } else {
        engine_->cache().cancelPrefetch();
    }
}

void FrameRenderer::setPrefetchWindow(int ahead, int behind)
{
    prefetchAhead_ = qBound(0, ahead, 64);
    prefetchBehind_ = qBound(0, behind, 64);
}

void FrameRenderer::enqueueFrame(int index)
{
    const AnimationDocument* doc = engine_->document();
    if (index < 0 || index >= doc->frameCount())
        return;
    const AnimationFrame& frame = doc->frameAt(index);
    for (int li = 0; li < doc->layerCount(); ++li) {
        const Layer& layer = doc->layerAt(li);
        if (layer.visible)
            engine_->cache().prefetch(frame.cel(layer.id)); // fora da interface: só lê conteúdos imutáveis
    }
}

void FrameRenderer::prefetchAround(int index)
{
    if (lastPrefetchIndex_ < 0 || qAbs(index - lastPrefetchIndex_) > 1)
        engine_->cache().cancelPrefetch(); // salto (arrastar, clicar em outro quadro): o que estava na fila perdeu a utilidade
    lastPrefetchIndex_ = index;
    for (int d = 1; d <= prefetchAhead_; ++d)
        enqueueFrame(index + d);
    for (int d = 1; d <= prefetchBehind_; ++d)
        enqueueFrame(index - d);
}

void FrameRenderer::drawCel(QPainter& painter, const QRectF& target, FrameId frame, LayerId layer, qreal opacity,
                            const QRectF& clip)
{
    const CelRaster raster = engine_->celRaster(frame, layer); // nulo = célula vazia
    if (raster.isNull())
        return;
    painter.setOpacity(opacity);
    drawRasterRegion(painter, target, engine_->cache().canvasSize(), raster, clip);
}

void FrameRenderer::setPreviewOverride(FrameId frame, LayerId layer, const CelRaster& raster)
{
    overrideFrame_ = frame;
    overrideLayer_ = layer;
    overrideRaster_ = raster;
    emit previewChanged();
}

void FrameRenderer::clearPreviewOverride()
{
    if (overrideLayer_ == kInvalidLayerId)
        return;
    overrideFrame_ = kInvalidFrameId;
    overrideLayer_ = kInvalidLayerId;
    overrideRaster_ = {};
    emit previewChanged();
}

void FrameRenderer::setDraftEffects(LayerId layer, const QList<LayerEffect>& effects)
{
    draftLayer_ = layer;
    draftEffects_ = effects;
    emit previewChanged();
}

QRect FrameRenderer::affectedRect(LayerId layer, const QRect& dirty) const
{
    if (dirty.isEmpty())
        return dirty;
    const Layer* l = engine_->document()->layerById(layer);
    if (!l)
        return dirty;
    int reach = 0;
    for (const LayerEffect& e : effectsAt(layer == draftLayer_ ? draftEffects_ : l->effects, engine_->document()->currentIndex()))
        if (e.enabled)
            reach += filters::reach(e) + 2;
    return dirty.adjusted(-reach, -reach, reach, reach);
}

void FrameRenderer::clearDraftEffects()
{
    if (draftLayer_ == kInvalidLayerId)
        return;
    draftLayer_ = kInvalidLayerId;
    draftEffects_.clear();
    emit previewChanged();
}

QList<LayerSurface> FrameRenderer::surfacesOf(FrameId frame, bool view)
{
    const AnimationDocument* doc = engine_->document();
    QList<Layer> layers = doc->scene().layers;
    if (view && draftLayer_ != kInvalidLayerId)
        for (Layer& l : layers)
            if (l.id == draftLayer_)
                l.effects = draftEffects_;
    const int frameIndex = doc->indexOfFrame(frame);
    for (Layer& l : layers) // Mega Update, Parte 2: efeitos no quadro (keyframes e animados)
        if (!l.effects.isEmpty())
            l.effects = effectsAt(l.effects, frameIndex);
    const auto rasterOf = [&](const Layer& layer) {
        if (view && frame == overrideFrame_ && layer.id == overrideLayer_)
            return overrideRaster_;
        return engine_->celRaster(frame, layer.id);
    };
    // a célula sendo pintada (só na vista e sem pré-visualização por cima): efeitos refeitos só onde o traço mexeu
    const auto liveDirtyOf = [&](const Layer& layer) -> std::optional<QRect> {
        if (!view || !engine_->isStroking() || frame != liveFrame_ || layer.id != liveLayer_ ||
            (frame == overrideFrame_ && layer.id == overrideLayer_))
            return std::nullopt;
        const QRect dirty = liveFull_ ? QRect() : liveDirty_;
        liveDirty_ = QRect();
        liveFull_ = false;
        return dirty;
    };
    return composeLayers(layers, rasterOf, 1.0, engine_->workspaceRect(), &effects_, liveDirtyOf);
}

QList<FrameRenderer::DrawItem> FrameRenderer::drawList(const CompositeOptions& o)
{
    const AnimationDocument* doc = engine_->document();
    const int index = doc->currentIndex();
    const FrameId frame = doc->currentFrameId();
    const int activeIndex = doc->currentLayerIndex();
    const Layer& active = doc->layerAt(activeIndex);
    QList<DrawItem> items;
    for (const LayerSurface& s : surfacesOf(frame, true))
        items.append(DrawItem{frame, s.layer, s.raster, s.opacity, s.mode, QColor()});
    const int before = o.onionSkin ? qBound(0, o.onionBefore, kMaxOnionFrames) : 0;
    const int after = o.onionSkin && o.onionNext ? qBound(0, o.onionAfter, kMaxOnionFrames) : 0;
    if (!active.visible || (before == 0 && after == 0))
        return items;
    // Fantasmas da camada ativa, logo abaixo do lugar dela: do mais distante para o mais próximo (o vizinho fica por
    // cima e mais forte). O desenho cru, em modo normal: são referência, não parte do desenho.
    QList<DrawItem> ghosts;
    const auto ghost = [&](int frameIndex, int distance, int count, qreal base, const QColor& color) {
        if (frameIndex < 0 || frameIndex >= doc->frameCount())
            return;
        const FrameId id = doc->frameAt(frameIndex).id();
        const CelRaster raster = engine_->celRaster(id, active.id);
        if (raster.isNull())
            return;
        const qreal fade = 1.0 - qreal(distance - 1) / qreal(count); // 1, ..., 1/count
        ghosts.append(DrawItem{id, active.id, raster, active.opacity * base * fade, QPainter::CompositionMode_SourceOver,
                               o.onionTint ? color : QColor()});
    };
    for (int d = before; d >= 1; --d)
        ghost(index - d, d, before, o.previousOpacity, o.onionPreviousColor);
    for (int d = after; d >= 1; --d)
        ghost(index + d, d, after, o.nextOpacity, o.onionNextColor);
    int at = int(items.size());
    for (int k = 0; k < items.size(); ++k)
        if (doc->indexOfLayer(items[k].layer) >= activeIndex) {
            at = k;
            break;
        }
    for (int k = 0; k < ghosts.size(); ++k)
        items.insert(at + k, ghosts[k]);
    return items;
}

void FrameRenderer::paintCanvas(QPainter& painter, const QRectF& target, const CompositeOptions& o)
{
    const QSize canvas = engine_->cache().canvasSize();
    QRectF clip = painter.clipBoundingRect();
    clip = clip.isEmpty() ? target : clip.intersected(target);
    if (clip.isEmpty())
        return;
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    if (o.paper)
        painter.fillRect(clip, paperColor());
    if (o.gridVisible && o.gridSpacing > 0)
        drawGrid(painter, target, canvas, o.gridSpacing, clip);
    for (const DrawItem& v : drawList(o)) {
        CelRaster raster = v.raster;
        if (v.tint.isValid())
            raster.image = tinted(raster.image, v.tint);
        painter.setOpacity(v.opacity);
        painter.setCompositionMode(v.mode);
        drawRasterRegion(painter, target, engine_->cache().canvasSize(), raster, clip);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }
    painter.restore();
}

void FrameRenderer::paintStage(QPainter& painter, const CompositeOptions& o, const QRectF& clip)
{
    if (clip.isEmpty())
        return;
    const QRectF stage(engine_->stageRect());
    const QTransform w = painter.worldTransform();
    const double scale = std::hypot(w.m11(), w.m12()); // zoom (a vista pode estar girada)
    painter.save();
    // Reduzido: suaviza. Ampliado: pixels nítidos (é o que o usuário vai exportar).
    painter.setRenderHint(QPainter::SmoothPixmapTransform, scale < 1.0 || w.m12() != 0.0); // girada: sempre suave
    if (o.paper)
        painter.fillRect(stage.intersected(clip), paperColor());
    if (o.gridVisible && o.gridSpacing > 0 && o.gridSpacing * scale >= 4) {
        painter.setRenderHint(QPainter::Antialiasing, false);
        QPen pen(gridColor(), 1);
        pen.setCosmetic(true); // 1 pixel de tela, qualquer que seja o zoom
        painter.setPen(pen);
        const QRectF area = stage.intersected(clip);
        for (int x = (int(std::ceil(area.left())) / o.gridSpacing) * o.gridSpacing; x <= area.right(); x += o.gridSpacing)
            if (x >= area.left())
                painter.drawLine(QLineF(x, area.top(), x, area.bottom()));
        for (int y = (int(std::ceil(area.top())) / o.gridSpacing) * o.gridSpacing; y <= area.bottom(); y += o.gridSpacing)
            if (y >= area.top())
                painter.drawLine(QLineF(area.left(), y, area.right(), y));
    }
    const FrameId currentFrame = engine_->document()->currentFrameId();
    for (const DrawItem& v : drawList(o)) {
        const CelRaster& raster = v.raster;
        const QPoint shift = (v.frame == currentFrame && v.layer == o.previewLayer) ? o.previewOffset : QPoint();
        const QRectF placed = QRectF(raster.rect().translated(shift));
        const QRectF visible = placed.intersected(clip);
        if (visible.isEmpty())
            continue;
        // só a parte visível da imagem, com 1 pixel de folga para o filtro de suavização não "sangrar" na borda do recorte
        const QRect source = visible.translated(-placed.topLeft())
                                 .toAlignedRect()
                                 .adjusted(-1, -1, 1, 1)
                                 .intersected(QRect(QPoint(0, 0), raster.image.size()));
        painter.setOpacity(v.opacity);
        painter.setCompositionMode(v.mode);
        painter.drawImage(placed.topLeft() + QPointF(source.topLeft()), v.tint.isValid() ? tinted(raster.image, v.tint) : raster.image,
                          source);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }
    painter.restore();
}

QImage FrameRenderer::composeFrame(FrameId frame, bool withPaper)
{
    const QSize size = engine_->cache().canvasSize();
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    out.fill(withPaper ? paperColor() : QColor(Qt::transparent));
    QPainter painter(&out);
    for (const LayerSurface& s : surfacesOf(frame, false)) { // sem pré-visualização: só o que está no documento
        painter.setOpacity(s.opacity);
        painter.setCompositionMode(s.mode);
        painter.drawImage(s.raster.origin, s.raster.image);
    }
    return out;
}

// ------------------------------------------------------------------------- miniaturas
static bool hasPaperPieces(const CelContent& content)
{
    const QList<Stroke>& strokes = content.strokes();
    return std::any_of(strokes.cbegin(), strokes.cend(), [](const Stroke& s) { return s.brush.usesMaterial(); });
}

bool FrameRenderer::isPreparingThumbnail(FrameId frameId, LayerId layerId, int width)
{
    const AnimationDocument* doc = engine_->document();
    const AnimationFrame* frame = doc->frameById(frameId);
    ContentRasterCache& cache = engine_->cache();
    if (!prefetch_ || !frame || !cache.hasRoom())
        return false; // sem folga na memória, a miniatura é feita na hora, sem guardar nada
    width = qBound(1, width, 1024);
    bool waiting = false;
    const auto check = [&](LayerId id) {
        const CelPtr cel = frame->cel(id);
        if (!cel || cel->isAnimated() || !hasPaperPieces(*cel) || celThumbs_.contains(thumbKey(*cel, width)) || cache.has(cel->id()))
            return;
        cache.prefetch(cel); // (de novo, se um salto na timeline esvaziou a fila; o que já está nela não entra duas vezes)
        waiting = true;
    };
    if (layerId != kInvalidLayerId) {
        check(layerId);
        return waiting;
    }
    const auto cached = frameThumbs_.constFind(frameId);
    if (cached != frameThumbs_.constEnd() && cached->frameRevision == frame->revision() &&
        cached->compositionRevision == doc->compositionRevision() && cached->width == width)
        return false;
    for (int i = 0; i < doc->layerCount(); ++i)
        if (doc->layerAt(i).visible)
            check(doc->layerAt(i).id);
    return waiting;
}

void FrameRenderer::shrinkCel(QImage& thumb, const CelContent& content, int frameIndex, double scale)
{
    // Pincéis de carimbo e de papel são feitos em tamanho real e reduzidos. Quando o raster já está pronto (é o caso ao
    // soltar a caneta), basta reduzi-lo: a imagem é a mesma, e um desenho de muitas peças não é refeito a cada traço. As
    // peças de papel custam mais para refazer: se houver folga na memória, o raster feito aqui fica para o quadro usar.
    const QList<Stroke>& strokes = content.strokes();
    ContentRasterCache& cache = engine_->cache();
    if (StrokeRenderer::scalesFromFullSize(strokes)) {
        const bool ready = frameIndex < 0 && cache.has(content.id());
        if (ready || (hasPaperPieces(content) && cache.hasRoom())) {
            StrokeRenderer::shrink(thumb, frameIndex < 0 ? cache.raster(content) : cache.raster(content, frameIndex), scale, content.bounds());
            return;
        }
    }
    StrokeRenderer::replayScaled(thumb, frameIndex < 0 ? strokes : boil::animate(strokes, frameIndex), scale, content.bounds());
}

QImage FrameRenderer::celThumbnail(const CelContent& content, int width, int frameIndex)
{
    const QSize cs = engine_->cache().canvasSize();
    const double scale = double(width) / cs.width();
    if (content.isAnimated() && frameIndex >= 0) { // Mega Update, Parte 2: a variação daquele quadro
        const quint64 key = ((quint64(content.id()) * 0x9e3779b97f4a7c15ull ^ boil::variantKey(content.animations(), frameIndex)) << 16 |
                             quint64(width & 0xFFFF)) | (1ull << 63);
        QImage cached;
        if (celThumbs_.lookup(key, &cached))
            return cached;
        const int height = qMax(1, int(qRound64(double(width) * cs.height() / cs.width())));
        QImage thumb(width, height, QImage::Format_ARGB32_Premultiplied);
        thumb.fill(Qt::transparent);
        shrinkCel(thumb, content, frameIndex, scale);
        celThumbs_.insert(key, thumb);
        return thumb;
    }
    const quint64 key = thumbKey(content, width);
    QImage cached;
    if (celThumbs_.lookup(key, &cached))
        return cached;

    QImage thumb;
    QImage parentThumb;
    if (content.hasLast() && StrokeRenderer::isClassicDirect(content.lastStroke()) &&
        celThumbs_.lookup((quint64(content.parentId()) << 16) | quint64(width & 0xFFFF), &parentThumb)) {
        thumb = parentThumb; // deriva da versão anterior: copia e desenha só o último traço
        QPainter painter(&thumb);
        painter.scale(scale, scale);
        StrokeRasterizer::drawStroke(painter, content.lastStroke());
    } else {
        const int height = qMax(1, int(qRound64(double(width) * cs.height() / cs.width())));
        thumb = QImage(width, height, QImage::Format_ARGB32_Premultiplied);
        thumb.fill(Qt::transparent);
        shrinkCel(thumb, content, -1, scale);
    }
    celThumbs_.insert(key, thumb);
    return thumb;
}

CelRaster FrameRenderer::mediaThumbnail(FrameId frame, LayerId layer, int width)
{
    const AnimationDocument* doc = engine_->document();
    const Layer* l = doc->layerById(layer);
    const int index = doc->indexOfFrame(frame);
    if (!l || !l->isMedia() || index < 0 || !l->media.visibleAt(index))
        return {};
    const MediaAsset* asset = doc->asset(l->media.assetId);
    const qint64 t = l->content == LayerContent::Video ? engine_->videoTimeAt(*l, index) : 0;
    if (!asset || t < 0)
        return {};
    const QSize cs = engine_->cache().canvasSize();
    return engine_->media().raster(*l, *asset, t, double(width) / std::max(1, cs.width()), QRect(QPoint(0, 0), cs));
}

QImage FrameRenderer::layerThumbnail(FrameId frame, LayerId layer, int width)
{
    width = qBound(1, width, 1024);
    const QSize cs = engine_->cache().canvasSize();
    const int height = qMax(1, int(qRound64(double(width) * cs.height() / cs.width())));
    QImage out(width, height, QImage::Format_ARGB32_Premultiplied);
    out.fill(paperColor());
    if (const CelRaster m = mediaThumbnail(frame, layer, width); !m.isNull()) { // camada de imagem ou vídeo
        QPainter painter(&out);
        painter.drawImage(m.origin, m.image);
        return out;
    }
    if (const CelPtr cel = engine_->document()->cel(frame, layer)) {
        CelRaster r{celThumbnail(*cel, width, engine_->document()->indexOfFrame(frame)), QPoint(0, 0)};
        if (const Layer* l = engine_->document()->layerById(layer))
            r = effects_.effects(r, effectsAt(l->effects, engine_->document()->indexOfFrame(frame)), double(width) / cs.width(),
                                 QRect(QPoint(0, 0), out.size()));
        QPainter painter(&out);
        painter.drawImage(r.origin, r.image);
    }
    return out;
}

QImage FrameRenderer::frameThumbnail(FrameId frameId, int width)
{
    width = qBound(1, width, 1024);
    const AnimationDocument* doc = engine_->document();
    const AnimationFrame* frame = doc->frameById(frameId);
    if (!frame)
        return {};

    const auto cached = frameThumbs_.constFind(frameId);
    if (cached != frameThumbs_.constEnd() && cached->frameRevision == frame->revision() &&
        cached->compositionRevision == doc->compositionRevision() && cached->width == width)
        return cached->image;

    const QSize cs = engine_->cache().canvasSize();
    const int height = qMax(1, int(qRound64(double(width) * cs.height() / cs.width())));
    QImage thumb(width, height, QImage::Format_ARGB32_Premultiplied);
    thumb.fill(paperColor());
    {
        const auto rasterOf = [&](const Layer& layer) {
            if (layer.isMedia())
                return mediaThumbnail(frameId, layer.id, width);
            const CelPtr cel = frame->cel(layer.id);
            return cel ? CelRaster{celThumbnail(*cel, width, doc->indexOfFrame(frameId)), QPoint(0, 0)} : CelRaster{};
        };
        QPainter painter(&thumb);
        QList<Layer> layers = doc->scene().layers;
        for (Layer& l : layers)
            if (!l.effects.isEmpty())
                l.effects = effectsAt(l.effects, doc->indexOfFrame(frameId));
        for (const LayerSurface& s : composeLayers(layers, rasterOf, double(width) / cs.width(), thumb.rect(), &effects_)) {
            painter.setOpacity(s.opacity);
            painter.setCompositionMode(s.mode);
            painter.drawImage(s.raster.origin, s.raster.image);
        }
    }
    if (frameThumbs_.size() >= kMaxFrameThumbs)
        frameThumbs_.clear(); // são reconstruíveis; evita crescer sem limite em projetos enormes
    frameThumbs_.insert(frameId, FrameThumb{thumb, frame->revision(), doc->compositionRevision(), width});
    return thumb;
}

qint64 FrameRenderer::thumbnailBytes() const
{
    qint64 bytes = celThumbs_.bytesUsed();
    for (auto it = frameThumbs_.constBegin(); it != frameThumbs_.constEnd(); ++it)
        bytes += it->image.sizeInBytes();
    return bytes;
}

QColor FrameRenderer::sampleColor(QPointF stagePoint, bool includePaper)
{
    // Conta-gotas: compõe só o pixel pedido, exatamente como a vista o pinta (camadas visíveis com a opacidade de cada
    // uma, papel dentro do Stage), mas sem o véu do Backstage, que é só da vista.
    QImage pixel(1, 1, QImage::Format_ARGB32_Premultiplied);
    pixel.fill(Qt::transparent);
    const QPoint p(int(std::floor(stagePoint.x())), int(std::floor(stagePoint.y())));
    {
        QPainter painter(&pixel);
        painter.translate(-p.x(), -p.y());
        CompositeOptions options;
        options.paper = includePaper;
        paintStage(painter, options, QRectF(p.x(), p.y(), 1, 1));
    }
    return QColor::fromRgba(qUnpremultiply(pixel.pixel(0, 0)));
}

} // namespace flippad
