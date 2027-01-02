#include <cmath>
#include <utility>

#include "drawing/DrawingEngine.h"

#include <QPainter>

#include "drawing/StrokeRasterizer.h"
#include "drawing/StrokeRenderer.h"

namespace flippad {
namespace {
constexpr float kMinDistanceSq = 0.04f; // amostras a menos de 0,2 px são ignoradas
}

DrawingEngine::DrawingEngine(AnimationDocument* document, QObject* parent)
    : QObject(parent)
    , doc_(document)
    , cache_(QSize(document->settings().canvasWidth, document->settings().canvasHeight))
    , workspace_(QPoint(0, 0), QSize(document->settings().canvasWidth, document->settings().canvasHeight))
{
    qRegisterMetaType<flippad::CelPtr>();
    const QByteArray cacheMb = qgetenv("FLIPPAD_CACHE_MB"); // orçamento do cache de rasters (MiB)
    if (!cacheMb.isEmpty() && cacheMb.toLongLong() > 0)
        cache_.setBudgetBytes(cacheMb.toLongLong() * 1024 * 1024);

    connect(doc_, &AnimationDocument::frameRemoved, this, [this](int, quint64 id) {
        if (stroking_ && liveFrame_ == id)
            cancelStroke();
    });
    connect(doc_, &AnimationDocument::layerRemoved, this, [this](int, quint64 id) {
        if (stroking_ && liveLayer_ == id)
            cancelStroke();
    });
    // Trocar de quadro ou de camada no meio de um traço finaliza o traço na célula de origem.
    connect(doc_, &AnimationDocument::currentFrameChanged, this, [this](quint64 id, int) {
        if (stroking_ && id != liveFrame_)
            endStroke();
    });
    connect(doc_, &AnimationDocument::currentLayerChanged, this, [this](quint64 id, int) {
        if (stroking_ && id != liveLayer_)
            endStroke();
    });
    // Bloquear ou ocultar a camada no meio de um traço também o encerra.
    connect(doc_, &AnimationDocument::layerChanged, this, [this](quint64 id, int) {
        if (!stroking_ || id != liveLayer_)
            return;
        const Layer* layer = doc_->layerById(id);
        if (layer && (layer->locked || !layer->visible))
            endStroke();
    });
}

void DrawingEngine::setBrush(const BrushSettings& brush)
{
    if (brush == brush_)
        return;
    brush_ = brush;
    emit brushChanged();
}

void DrawingEngine::setTool(ToolType tool)
{
    BrushSettings b = brush_;
    b.tool = tool;
    setBrush(b);
}

void DrawingEngine::setColor(const QColor& color)
{
    // Normaliza para RGB de 8 bits: a cor do traço é a mesma que o arquivo guarda (#aarrggbb),
    // então comparar/salvar/abrir nunca muda a cor (QColor distingue HSV de RGB e 16 de 8 bits).
    BrushSettings b = brush_;
    b.color = QColor::fromRgba(color.rgba());
    setBrush(b);
}

void DrawingEngine::setWidth(float width)
{
    BrushSettings b = brush_;
    b.width = qBound(1.f, width, BrushSettings::kMaxUiWidth);
    setBrush(b);
}

void DrawingEngine::setPressureSensitive(bool enabled)
{
    BrushSettings b = brush_;
    b.pressureSensitive = enabled;
    setBrush(b);
}

void DrawingEngine::setInputEnabled(bool enabled)
{
    if (enabled == inputEnabled_)
        return;
    if (!enabled)
        endStroke(); // nada de traço "pendurado" quando a entrada é bloqueada
    inputEnabled_ = enabled;
    emit inputEnabledChanged(enabled);
}

DrawingEngine::BlockReason DrawingEngine::blockReason() const
{
    if (!inputEnabled_)
        return BlockReason::InputDisabled;
    const Layer& layer = doc_->layerAt(doc_->currentLayerIndex());
    if (layer.locked)
        return BlockReason::LayerLocked;
    if (!layer.visible)
        return BlockReason::LayerHidden;
    if (layer.isMedia())
        return BlockReason::MediaLayer;
    return BlockReason::None;
}

void DrawingEngine::setWorkspaceRect(const QRect& workspace)
{
    const QRect next = workspace.united(cache_.stageRect());
    if (next == workspace_)
        return;
    if (stroking_)
        endStroke(); // o traço termina com a área antiga; depois o cache passa a recortar pela nova
    workspace_ = next;
    cache_.setWorkspaceRect(next);
    emit workspaceChanged(next);
    emit celImageChanged(doc_->currentFrameId(), doc_->currentLayerId(), QRect()); // tudo precisa ser repintado
}

StrokePoint DrawingEngine::toPoint(const InputSample& s) const
{
    StrokePoint p;
    // A entrada fica dentro da área de trabalho: passar da borda "gruda" nela em vez de criar pontos que nunca
    // poderiam ser vistos nem editados (e que cresceriam a memória dos rasters sem limite).
    p.x = float(qBound(double(workspace_.left()), s.position.x(), double(workspace_.right() + 1)));
    p.y = float(qBound(double(workspace_.top()), s.position.y(), double(workspace_.bottom() + 1)));
    p.pressure = s.hasPressure ? qBound(0.f, s.pressure, 1.f) : 1.f; // sem pressão: valor padrão
    p.tiltX = s.tiltX;
    p.tiltY = s.tiltY;
    return p;
}

void DrawingEngine::resetLive()
{
    live_ = Stroke{};
    liveFrame_ = kInvalidFrameId;
    liveLayer_ = kInvalidLayerId;
    startCel_.reset();
    liveRaster_ = CelRaster{};
    liveMask_ = QImage();
    liveBase_ = CelRaster{};
    walker_.reset();
    smudger_.reset();
    material_.reset();
    materialPending_ = QRect();
    classicTiles_.clear();
    fedPoints_ = 0;
    smudgeArea_ = QRect();
    drawnPieces_ = 0;
    stroking_ = false;
}

bool DrawingEngine::beginStroke(const InputSample& sample)
{
    if (blockReason() != BlockReason::None || brush_.tool == ToolType::Fill)
        return false;
    if (stroking_)
        endStroke();
    liveFrame_ = doc_->currentFrameId();
    liveLayer_ = doc_->currentLayerId();
    startCel_ = doc_->cel(liveFrame_, liveLayer_);

    live_ = Stroke{};
    live_.id = doc_->allocateStrokeId();
    live_.brush = brush_;
    if (sample.device == InputDevice::StylusEraser)
        live_.brush.tool = ToolType::Eraser; // a ponta "borracha" da caneta apaga
    if (live_.brush.tool == ToolType::Smudge)
        live_.brush.engine = BrushEngine::Dab; // a mistura é sempre por carimbos
    live_.points.append(toPoint(sample));
    stabilizer_.reset(stabilization_, live_.points.constFirst());
    // Clássico e carimbos: máscara + composição (o caminho "direto" antigo pintava na imagem ao vivo, cujo tamanho
    // varia, e o QPainter arredonda bordas de forma diferente conforme a imagem: ver StrokeRenderer::classicCoverage).
    liveMode_ = live_.brush.tool == ToolType::Smudge ? LiveMode::Smudge : LiveMode::Mask;
    if (MaterialStroke::usable(live_.brush)) { // coleção Papercraft: a textura é escolhida agora e fica com o traço
        liveMode_ = LiveMode::Material;
        live_.brush.material.seed = MaterialStroke::seedFor(liveLayer_, startCel_ ? startCel_->strokes() : QList<Stroke>());
    }
    liveMin_ = liveMax_ = QPointF(live_.points.constFirst().x, live_.points.constFirst().y);
    drawnPieces_ = 0;
    stroking_ = true;
    // Imagem de trabalho ESPARSA: começa com uma CÓPIA do raster esparso do conteúdo anterior (o raster em cache dessa
    // versão nunca é alterado) e só cobre a área do desenho + o ponto inicial. "Caneta no papel" custa O(desenho
    // existente), não O(área de trabalho): um Backstage grande não deixa o início do traço mais lento.
    // (com linha viva, a base é o desenho como aparece NESTE quadro: nada "pula" ao começar o traço)
    const CelRaster base = startCel_ ? cache_.raster(*startCel_, doc_->indexOfFrame(liveFrame_)) : CelRaster{};
    QRect rect = neededLiveRect();
    if (!base.isNull())
        rect = rect.united(base.rect());
    if (rect.isEmpty())
        rect = QRect(QPoint(int(liveMin_.x()), int(liveMin_.y())), QSize(1, 1));
    liveRaster_.origin = rect.topLeft();
    liveRaster_.image = QImage(rect.size(), QImage::Format_ARGB32_Premultiplied);
    liveRaster_.image.fill(Qt::transparent);
    if (!base.isNull()) {
        QPainter blit(&liveRaster_.image);
        blit.setCompositionMode(QPainter::CompositionMode_Source);
        blit.drawImage(base.origin - rect.topLeft(), base.image);
    }
    QRect dirty;
    liveBase_ = base;
    if (liveMode_ == LiveMode::Mask) { // máscara A8 do traço, na mesma área da imagem ao vivo
        liveMask_ = QImage(rect.size(), QImage::Format_Alpha8);
        liveMask_.fill(0);
    }
    if (liveMode_ == LiveMode::Material) {
        material_ = std::make_unique<MaterialStroke>(live_.brush, live_.points.constFirst());
        dirty = feedLivePoints();
    } else if (live_.brush.engine == BrushEngine::Dab) {
        walker_ = std::make_unique<DabWalker>(live_.brush);
        if (liveMode_ == LiveMode::Smudge)
            smudger_ = std::make_unique<Smudger>(live_.brush);
        dirty = feedLivePoints();
    } else {
        dirty = paintClassicMask(-1, 0); // o ponto inicial
    }
    emit strokingChanged(true);
    emit celImageChanged(liveFrame_, liveLayer_, dirty.intersected(workspace_));
    return true;
}

QRect DrawingEngine::neededLiveRect() const
{
    // raio máximo do pincel + folga para as bordas suavizadas (a MESMA margem de CelContent::strokeBounds)
    const double margin = live_.brush.boundsMargin();
    return QRectF(QPointF(liveMin_.x() - margin, liveMin_.y() - margin), QPointF(liveMax_.x() + margin, liveMax_.y() + margin))
        .toAlignedRect()
        .intersected(workspace_);
}

void DrawingEngine::ensureLiveCovers(const QRect& needed)
{
    const QRect current = liveRaster_.rect();
    if (needed.isEmpty() || current.contains(needed))
        return;
    constexpr int kSlack = 96; // cresce com folga: poucas realocações durante um traço longo
    const QRect grown = current.united(needed.adjusted(-kSlack, -kSlack, kSlack, kSlack).intersected(workspace_));
    QImage bigger(grown.size(), QImage::Format_ARGB32_Premultiplied);
    bigger.fill(Qt::transparent);
    QPainter p(&bigger);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.drawImage(liveRaster_.origin - grown.topLeft(), liveRaster_.image);
    p.end();
    liveRaster_.image = bigger;
    if (!liveMask_.isNull()) { // a máscara acompanha a imagem ao vivo
        QImage mask(grown.size(), liveMask_.format());
        mask.fill(0);
        const QPoint at = liveRaster_.origin - grown.topLeft();
        const int bpp = liveMask_.depth() / 8;
        for (int y = 0; y < liveMask_.height(); ++y)
            memcpy(mask.scanLine(y + at.y()) + at.x() * bpp, liveMask_.constScanLine(y), size_t(liveMask_.width()) * bpp);
        liveMask_ = mask;
    }
    liveRaster_.origin = grown.topLeft();
}

QRect DrawingEngine::feedLivePoints()
{
    ensureLiveCovers(neededLiveRect());
    QRect dirty;
    if (material_) { // a peça de papel: só a área que mudou é recomposta (a borda e a sombra já estão nela)
        for (; fedPoints_ < live_.points.size(); ++fedPoints_)
            dirty |= material_->add(live_.points.at(fedPoints_));
        dirty = dirty.intersected(liveRaster_.rect());
        materialPending_ |= dirty;
        return dirty;
    }
    const QRect clip = workspace_.intersected(liveRaster_.rect());
    for (; fedPoints_ < live_.points.size(); ++fedPoints_) {
        walker_->add(live_.points.at(fedPoints_), [&](const Dab& dab) {
            if (liveMode_ == LiveMode::Smudge) {
                const QRect touched = smudger_->apply(liveRaster_.image, liveRaster_.origin, clip, dab);
                smudgeArea_ |= touched;
                dirty |= touched;
            } else {
                dirty |= dabs::stamp(liveMask_, liveRaster_.origin, live_.brush, dab);
            }
        });
    }
    if (liveMode_ == LiveMode::Mask && !dirty.isEmpty()) // só a área nova é recomposta (nunca o canvas inteiro)
        dabs::composite(liveRaster_.image, liveRaster_.origin, liveBase_.image, liveBase_.origin, liveMask_, liveRaster_.origin,
                        dirty, live_.brush);
    return dirty;
}

void DrawingEngine::paintPendingMaterial()
{
    if (!material_ || materialPending_.isEmpty())
        return;
    material_->compose(liveRaster_.image, liveRaster_.origin, liveBase_.image, liveBase_.origin, materialPending_);
    materialPending_ = QRect();
}

QRect DrawingEngine::paintClassicMask(int first, int last)
{
    ensureLiveCovers(neededLiveRect());
    const QRect area = first < 0 ? StrokeRenderer::classicCoverage(liveMask_, liveRaster_.origin, live_, 0, 0, true, classicTiles_)
                                 : StrokeRenderer::classicCoverage(liveMask_, liveRaster_.origin, live_, first, last, false, classicTiles_);
    if (!area.isEmpty())
        dabs::composite(liveRaster_.image, liveRaster_.origin, liveBase_.image, liveBase_.origin, liveMask_, liveRaster_.origin,
                        area, live_.brush);
    return area;
}

bool DrawingEngine::addSample(const InputSample& sample)
{
    if (!stroking_)
        return false;
    const StrokePoint np = stabilizer_.next(toPoint(sample));
    const StrokePoint& last = live_.points.constLast();
    const float dx = np.x - last.x;
    const float dy = np.y - last.y;
    if (dx * dx + dy * dy < kMinDistanceSq)
        return true;
    live_.points.append(np);
    liveMin_ = QPointF(qMin(liveMin_.x(), double(np.x)), qMin(liveMin_.y(), double(np.y)));
    liveMax_ = QPointF(qMax(liveMax_.x(), double(np.x)), qMax(liveMax_.y(), double(np.y)));
    return drawLivePieces(false);
}

bool DrawingEngine::drawLivePieces(bool finished)
{
    if (!doc_->frameById(liveFrame_) || !doc_->layerById(liveLayer_)) {
        cancelStroke();
        return false;
    }
    if (walker_ || material_) { // carimbos: cada ponto novo vira carimbos na hora (sem atraso)
        const QRect dirty = feedLivePoints();
        if (!dirty.isEmpty())
            emit celImageChanged(liveFrame_, liveLayer_, dirty.intersected(workspace_));
        return true;
    }
    const int available = StrokeRasterizer::availablePieces(int(live_.points.size()), finished);
    if (available <= drawnPieces_)
        return true;
    const QRect dirty = paintClassicMask(drawnPieces_, available);
    drawnPieces_ = available;
    emit celImageChanged(liveFrame_, liveLayer_, dirty.intersected(workspace_));
    return true;
}

bool DrawingEngine::endStroke()
{
    if (!stroking_)
        return false;
    for (const StrokePoint& p : stabilizer_.catchUp()) { // a linha estabilizada alcança onde a caneta parou
        live_.points.append(p);
        liveMin_ = QPointF(qMin(liveMin_.x(), double(p.x)), qMin(liveMin_.y(), double(p.y)));
        liveMax_ = QPointF(qMax(liveMax_.x(), double(p.x)), qMax(liveMax_.y(), double(p.y)));
    }
    if (!drawLivePieces(true) || !stroking_)
        return false;
    const FrameId frameId = liveFrame_;
    const LayerId layerId = liveLayer_;
    if (liveMode_ == LiveMode::Smudge) {
        const QRect area = smudgeArea_.intersected(workspace_);
        if (area.isEmpty()) { // a mistura não mudou nenhum pixel: nada vai para o histórico
            cancelStroke();
            return false;
        }
        live_.patch = StrokeRenderer::makePatch(liveRaster_.image, liveRaster_.origin, area); // o resultado exato
    }
    paintPendingMaterial();
    Stroke finished = std::move(live_);

    const CelPtr before = doc_->cel(frameId, layerId); // estado real do documento agora
    const bool sameBase = before.get() == startCel_.get();
    const ContentId newId = doc_->allocateContentId();
    CelPtr after = before ? before->withStroke(newId, finished) : CelContent::create(newId, {finished});
    // O raster ao vivo já é o do conteúdo novo — menos quando o traço só fica pronto no fim (afinar o fim, Blob): aí o
    // raster do conteúdo novo é derivado do anterior com o traço inteiro, sob demanda.
    // (com linha viva o raster depende do quadro: também é refeito sob demanda)
    if (sameBase && !finished.brush.needsFinishPass() && !after->isAnimated()) { // guarda só a área usada (caixa ∩ área de trabalho)
        const QRect rect = after->bounds().intersected(workspace_);
        if (!rect.isEmpty()) {
            if (liveRaster_.rect() == rect) {
                cache_.insert(newId, liveRaster_);
            } else if (liveRaster_.rect().contains(rect)) {
                cache_.insert(newId, CelRaster{liveRaster_.image.copy(rect.translated(-liveRaster_.origin)), rect.topLeft()});
            } else { // a imagem ao vivo cobre menos que a caixa (ex.: parte do desenho antigo fora da área): completa
                QImage out(rect.size(), QImage::Format_ARGB32_Premultiplied);
                out.fill(Qt::transparent);
                QPainter p(&out);
                p.setCompositionMode(QPainter::CompositionMode_Source);
                p.drawImage(liveRaster_.origin - rect.topLeft(), liveRaster_.image);
                p.end();
                cache_.insert(newId, CelRaster{out, rect.topLeft()});
            }
        }
        if (before)
            cache_.demote(before->id()); // versão superada: primeira a sair se faltar memória
    }
    // (se a célula mudou durante o traço, o raster do conteúdo novo é refeito sob demanda)

    resetLive();
    emit strokingChanged(false);
    emit strokeFinished(frameId, layerId, before, after);
    return true;
}

void DrawingEngine::cancelStroke()
{
    if (!stroking_)
        return;
    const FrameId frameId = liveFrame_;
    const LayerId layerId = liveLayer_;
    resetLive(); // descarta a imagem de trabalho; o documento e o cache não foram tocados
    emit strokingChanged(false);
    emit celImageChanged(frameId, layerId, QRect());
}

qint64 DrawingEngine::videoTimeAt(const Layer& layer, int frameIndex) const
{
    if (layer.content != LayerContent::Video || !layer.media.visibleAt(frameIndex))
        return -1;
    qint64 ticks = 0, startTicks = 0;
    for (int i = 0; i < frameIndex && i < doc_->frameCount(); ++i) {
        if (i == layer.media.startFrame)
            startTicks = ticks;
        ticks += doc_->frameAt(i).holdCount();
    }
    if (layer.media.startFrame >= frameIndex)
        startTicks = ticks;
    const qint64 t = layer.media.trimStartUs + (ticks - startTicks) * 1'000'000 / std::max(1, doc_->framesPerSecond());
    return t < layer.media.trimEndUs ? t : -1;
}

CelRaster DrawingEngine::celRaster(FrameId frame, LayerId layer)
{
    if (stroking_ && frame == liveFrame_ && layer == liveLayer_) {
        paintPendingMaterial();
        return liveRaster_;
    }
    if (const Layer* l = doc_->layerById(layer); l && l->isMedia()) { // Mega Update: imagem ou vídeo
        const int index = doc_->indexOfFrame(frame);
        const MediaAsset* asset = doc_->asset(l->media.assetId);
        if (!asset || index < 0 || !l->media.visibleAt(index))
            return {};
        const qint64 t = l->content == LayerContent::Video ? videoTimeAt(*l, index) : 0;
        if (t < 0)
            return {};
        return media_.raster(*l, *asset, t, 1.0, workspace_);
    }
    const CelPtr cel = doc_->cel(frame, layer);
    return cel ? cache_.raster(*cel, doc_->indexOfFrame(frame)) : CelRaster{};
}

QImage DrawingEngine::celImage(FrameId frame, LayerId layer)
{
    const CelRaster r = celRaster(frame, layer);
    return r.isNull() ? QImage() : cache_.fullImage(r);
}

void DrawingEngine::setStabilization(float amount)
{
    stabilization_ = qBound(0.f, amount, 1.f);
}

bool DrawingEngine::fillAt(QPointF stagePoint, const QColor& color, int tolerance)
{
    return fillAt(stagePoint, color, tolerance, FillMode::Region, 0);
}

bool DrawingEngine::fillAt(QPointF stagePoint, const QColor& color, int tolerance, FillMode mode, int gap)
{
    if (blockReason() != BlockReason::None || !color.isValid())
        return false;
    endStroke();
    const QPoint seed(int(std::floor(stagePoint.x())), int(std::floor(stagePoint.y())));
    if (!workspace_.contains(seed))
        return false;
    const QRect domain = cache_.stageRect().contains(seed) ? cache_.stageRect() : workspace_;
    const FrameId frameId = doc_->currentFrameId();
    const LayerId layerId = doc_->currentLayerId();
    const CelPtr before = doc_->cel(frameId, layerId);
    const int frameIndex = doc_->indexOfFrame(frameId);
    const CelRaster raster = before ? cache_.raster(*before, frameIndex) : CelRaster{};
    const QColor normalized = QColor::fromRgba(color.rgba());
    FillOptions options;
    options.tolerance = tolerance;
    options.gap = mode == FillMode::CloseGaps ? std::max(1, gap) : 0;
    CelRaster reference;
    if (mode == FillMode::AllLayers) { // as bordas vêm do desenho de todas as camadas visíveis (sem papel)
        QImage all(domain.size(), QImage::Format_ARGB32_Premultiplied);
        all.fill(Qt::transparent);
        QPainter p(&all);
        for (int i = 0; i < doc_->layerCount(); ++i) {
            const Layer& l = doc_->layerAt(i);
            if (!l.visible)
                continue;
            const CelRaster r = celRaster(frameId, l.id);
            if (!r.isNull()) {
                p.setOpacity(l.opacity);
                p.drawImage(r.origin - domain.topLeft(), r.image);
            }
        }
        p.end();
        reference = CelRaster{all, domain.topLeft()};
        options.reference = &reference;
    }
    std::optional<RasterPatch> patch = floodFill(raster, domain, seed, normalized, options);
    if (!patch)
        return false;
    Stroke s;
    s.id = doc_->allocateStrokeId();
    s.brush = brush_;
    s.brush.tool = ToolType::Fill;
    s.brush.color = normalized;
    s.points = {StrokePoint{float(stagePoint.x()), float(stagePoint.y()), 1.f, 0.f, 0.f}};
    s.patch = std::move(*patch);
    const ContentId newId = doc_->allocateContentId();
    const CelPtr after = before ? before->withStroke(newId, s) : CelContent::create(newId, {s});
    emit strokeFinished(frameId, layerId, before, after);
    return true;
}

} // namespace flippad
