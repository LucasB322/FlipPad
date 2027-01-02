// V.3 fase 7: colocar uma imagem importada com a caixa de transformação da fase 5 (parte do SelectionController).
#include "app/SelectionController.h"

#include <algorithm>
#include <cmath>

#include "drawing/MediaRasterizer.h"

#include "app/EditorController.h"
#include "app/StageController.h"
#include "domain/Language.h"
#include "history/BatchCommands.h"
#include "history/Commands.h"

namespace flippad {

bool SelectionController::beginPlacement(const QImage& image, const QRectF& target, bool newLayer, bool allFrames, const QString& layerName)
{
    if (image.isNull() || target.isEmpty())
        return false;
    cancelTransform();
    cancelFilter();
    if (!editor_->prepareForEdit())
        return false;
    AnimationDocument* d = doc();
    DrawingEngine* engine = editor_->engine();
    if (!newLayer && !engine->canDraw()) {
        setStatus(tr("A camada atual está bloqueada ou oculta: escolha outra camada ou importe numa camada nova."));
        return false;
    }
    frame_ = d->currentFrameId();
    layer_ = d->currentLayerId();
    raster_ = newLayer ? CelRaster() : engine->celRaster(frame_, layer_);
    floating_ = FloatingSelection::placing(raster_, image, workspace());
    wholeLayer_ = true; // sem contorno de seleção: só a caixa
    transformMask_ = SelectionMask(workspace());
    placement_ = Placement();
    placement_.active = true;
    placement_.newLayer = newLayer;
    placement_.allFrames = newLayer && allFrames;
    placement_.name = layerName;
    placement_.image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    // a caixa começa em `target`: escala uniforme em torno do centro da imagem e centro no centro do alvo
    TransformState s = TransformState::forSource(QRectF(QPointF(0, 0), QSizeF(image.size())));
    const double scale = std::min(target.width() / image.width(), target.height() / image.height());
    s.scaleX = s.scaleY = std::clamp(scale, TransformState::kMinScale, TransformState::kMaxScale);
    s.translate = target.center() - s.anchor;
    state_ = s;
    handle_ = TransformHandle::None;
    transforming_ = true;
    setStatus(QString());
    emit transformChanged();
    if (stage_->tool() != QLatin1String("transform"))
        stage_->selectTool(QStringLiteral("transform"));
    refreshOverlay();
    schedulePreview();
    return true;
}

bool SelectionController::beginMediaPlacement(const MediaAsset& asset, const QImage& decoded, const QRectF& target,
                                              const QString& layerName)
{
    if (decoded.isNull() || target.isEmpty())
        return false;
    cancelTransform();
    cancelFilter();
    if (!editor_->prepareForEdit())
        return false;
    AnimationDocument* d = doc();
    frame_ = d->currentFrameId();
    layer_ = d->currentLayerId();
    raster_ = CelRaster();
    const QImage image = decoded.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    floating_ = FloatingSelection::placing(CelRaster(), image, workspace());
    wholeLayer_ = true;
    transformMask_ = SelectionMask(workspace());
    placement_ = Placement();
    placement_.active = true;
    placement_.newLayer = true;
    placement_.allFrames = false;
    placement_.name = layerName;
    placement_.image = image;
    placement_.media = true;
    placement_.asset = asset;
    placement_.original = QSize(asset.width, asset.height);
    placement_.decoded = image.size();
    placement_.base.assetId = asset.id;
    placement_.base.startFrame = d->currentIndex(); // na agulha, até o fim (o painel da camada muda)
    placement_.base.frameCount = 0;
    TransformState s = TransformState::forSource(QRectF(QPointF(0, 0), QSizeF(image.size())));
    const double scale = std::min(target.width() / image.width(), target.height() / image.height());
    s.scaleX = s.scaleY = std::clamp(scale, TransformState::kMinScale, TransformState::kMaxScale);
    s.translate = target.center() - s.anchor;
    state_ = s;
    handle_ = TransformHandle::None;
    transforming_ = true;
    setStatus(QString());
    emit transformChanged();
    if (stage_->tool() != QLatin1String("transform"))
        stage_->selectTool(QStringLiteral("transform"));
    refreshOverlay();
    schedulePreview();
    return true;
}

bool SelectionController::beginMediaTransform()
{
    if (transforming_)
        return true;
    AnimationDocument* d = doc();
    const Layer* l = d->layerById(d->currentLayerId());
    if (!l || !l->isMedia())
        return false;
    if (l->locked || !l->visible) {
        setStatus(tr("A camada atual está bloqueada ou oculta."));
        return false;
    }
    const int index = d->currentIndex();
    if (!l->media.visibleAt(index)) {
        setStatus(tr("A mídia desta camada não aparece neste quadro (começa no quadro %1).").arg(l->media.startFrame + 1));
        return false;
    }
    if (!editor_->prepareForEdit())
        return false;
    cancelFilter();
    DrawingEngine* engine = editor_->engine();
    const MediaAsset* asset = d->asset(l->media.assetId);
    const qint64 t = l->content == LayerContent::Video ? engine->videoTimeAt(*l, index) : 0;
    const QImage decoded = !asset ? QImage()
                           : l->content == LayerContent::Video ? engine->media().videoFrame(*asset, t)
                                                               : engine->media().image(*asset);
    if (decoded.isNull()) {
        setStatus(tr("A mídia desta camada não pode ser mostrada neste aparelho."));
        return false;
    }
    const QRect crop = MediaRasterizer::cropRect(l->media, decoded.size()).toAlignedRect().intersected(decoded.rect());
    const QImage cropped = decoded.copy(crop).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    frame_ = d->currentFrameId();
    layer_ = l->id;
    raster_ = CelRaster();
    floating_ = FloatingSelection::placing(CelRaster(), cropped, workspace());
    wholeLayer_ = true;
    transformMask_ = SelectionMask(workspace());
    placement_ = Placement();
    placement_.active = true;
    placement_.newLayer = false;
    placement_.allFrames = false;
    placement_.name = l->name;
    placement_.image = cropped;
    placement_.media = true;
    placement_.mediaLayer = l->id;
    placement_.base = l->media;
    placement_.original = QSize(asset->width, asset->height);
    placement_.decoded = decoded.size();
    // a colocação vira o estado da caixa (a escala da caixa é em pixels da imagem decodificada)
    const MediaPlacement& m = l->media;
    TransformState s = TransformState::forSource(QRectF(QPointF(0, 0), QSizeF(cropped.size())));
    s.scaleX = std::clamp(m.scaleX * asset->width / std::max(1, decoded.width()), TransformState::kMinScale, TransformState::kMaxScale);
    s.scaleY = std::clamp(m.scaleY * asset->height / std::max(1, decoded.height()), TransformState::kMinScale, TransformState::kMaxScale);
    s.rotation = m.rotation;
    s.flipH = m.flipH;
    s.flipV = m.flipV;
    s.translate = QPointF(m.x, m.y) - s.anchor;
    state_ = s;
    handle_ = TransformHandle::None;
    transforming_ = true;
    setStatus(QString());
    emit transformChanged();
    if (stage_->tool() != QLatin1String("transform"))
        stage_->selectTool(QStringLiteral("transform"));
    refreshOverlay();
    schedulePreview();
    return true;
}

bool SelectionController::confirmMediaPlacement()
{
    if (!editor_->prepareForEdit())
        return false;
    AnimationDocument* d = doc();
    const Placement p = placement_;
    const TransformState s = state_;
    const LayerId anchorLayer = layer_;
    endTransformSession();
    MediaPlacement m = p.base;
    const QPointF center = s.matrix().map(s.source.center());
    m.x = std::clamp(center.x(), -1e6, 1e6);
    m.y = std::clamp(center.y(), -1e6, 1e6);
    m.rotation = std::fmod(s.rotation, 360.0);
    m.flipH = s.flipH;
    m.flipV = s.flipV;
    m.scaleX = std::clamp(s.scaleX * p.decoded.width() / std::max(1, p.original.width()), MediaPlacement::kMinScale, MediaPlacement::kMaxScale);
    m.scaleY = std::clamp(s.scaleY * p.decoded.height() / std::max(1, p.original.height()), MediaPlacement::kMinScale, MediaPlacement::kMaxScale);
    applying_ = true;
    bool ok = false;
    if (p.mediaLayer != kInvalidLayerId) {
        const Layer* l = d->layerById(p.mediaLayer);
        if (l && l->media != m) {
            Layer after = *l;
            after.media = m;
            editor_->undoStack()->push(std::make_unique<UpdateLayerCommand>(
                d, l->id, *l, after, l->content == LayerContent::Video ? later("Transformar vídeo") : later("Transformar imagem")));
            ok = true;
        }
    } else {
        const QString id = d->addAsset(p.asset); // o arquivo vai para o projeto (fora do histórico: sem uso, não é salvo)
        if (id.isEmpty()) {
            applying_ = false;
            setStatus(tr("A imagem não pôde ser guardada no projeto."));
            return false;
        }
        Layer l;
        l.id = d->allocateLayerId();
        l.name = p.name.left(Layer::kMaxNameLength);
        l.kind = LayerKind::Character;
        l.content = LayerContent::Image;
        l.media = m;
        l.media.assetId = id;
        auto command = std::make_unique<AddLayerCommand>(d, l, d->indexOfLayer(anchorLayer) + 1);
        command->setText(later("Importar imagem"));
        editor_->undoStack()->push(std::move(command));
        ok = d->layerById(l.id) != nullptr;
        if (!ok)
            setStatus(tr("A camada de imagem não pôde ser criada."));
    }
    applying_ = false;
    if (ok)
        setStatus(QString());
    return ok;
}

bool SelectionController::confirmPlacement()
{
    if (placement_.media)
        return confirmMediaPlacement();
    if (!editor_->prepareForEdit())
        return false;
    AnimationDocument* d = doc();
    const EditIds edit = ids();
    const CelRaster composed = floating_.compose(state_.matrix()); // desenho (se houver) + imagem, só na área que muda
    const Placement p = placement_;
    const FrameId frame = frame_;
    const LayerId layer = layer_;
    endTransformSession();
    if (composed.isNull()) {
        setStatus(tr("A imagem ficou toda fora da área de trabalho: nada foi importado."));
        return false;
    }
    applying_ = true;
    if (!p.newLayer) {
        const CelPtr before = d->cel(frame, layer);
        const CelPtr after = withPixels(before, composed, edit);
        editor_->undoStack()->push(std::make_unique<SetCelCommand>(d, frame, layer, before, after, later("Importar imagem")));
    } else {
        Layer l;
        l.id = d->allocateLayerId();
        l.name = p.name.left(Layer::kMaxNameLength);
        l.kind = LayerKind::Character;
        const CelPtr content = withPixels(CelPtr(), composed, edit); // UM conteúdo, compartilhado por todos os quadros
        const QList<AnimationFrame> before = d->scene().frames;
        QList<AnimationFrame> after = before;
        for (AnimationFrame& f : after)
            if (p.allFrames || f.id() == frame)
                f.setCel(l.id, content);
        auto seq = std::make_unique<SequenceCommand>(p.allFrames ? later("Importar imagem em todos os quadros") : later("Importar imagem"));
        seq->append(std::make_unique<AddLayerCommand>(d, l, d->indexOfLayer(layer) + 1));
        seq->append(std::make_unique<FramesCommand>(d, QString(), before, frame, after, frame));
        editor_->undoStack()->push(std::move(seq));
    }
    applying_ = false;
    setStatus(QString());
    return true;
}

} // namespace flippad
