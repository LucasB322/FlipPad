// V.3 fase 7: colocar uma imagem importada com a caixa de transformação da fase 5 (parte do SelectionController).
#include "app/SelectionController.h"
#include <algorithm>

#include "app/EditorController.h"
#include "app/StageController.h"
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
    placement_ = Placement{true, newLayer, newLayer && allFrames, layerName, image.convertToFormat(QImage::Format_ARGB32_Premultiplied)};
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

bool SelectionController::confirmPlacement()
{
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
        editor_->undoStack()->push(std::make_unique<SetCelCommand>(d, frame, layer, before, after, tr("Importar imagem")));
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
        auto seq = std::make_unique<SequenceCommand>(p.allFrames ? tr("Importar imagem em todos os quadros") : tr("Importar imagem"));
        seq->append(std::make_unique<AddLayerCommand>(d, l, d->indexOfLayer(layer) + 1));
        seq->append(std::make_unique<FramesCommand>(d, QString(), before, frame, after, frame));
        editor_->undoStack()->push(std::move(seq));
    }
    applying_ = false;
    setStatus(QString());
    return true;
}

} // namespace flippad
