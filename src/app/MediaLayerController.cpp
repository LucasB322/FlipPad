#include "app/MediaLayerController.h"

#include <algorithm>
#include <cmath>

#include <QTransform>

#include "app/AudioController.h"
#include "app/EditorController.h"
#include "domain/Language.h"
#include "drawing/MediaRasterizer.h"
#include "history/Commands.h"

namespace flippad {

MediaLayerController::MediaLayerController(EditorController* editor, QObject* parent)
    : QObject(parent)
    , editor_(editor)
{
    onLanguageChange(this, &MediaLayerController::changed);
    onLanguageChange(this, [this] { setStatus(QString()); }); // um aviso antigo não fica no idioma de antes
    connect(editor_, &EditorController::sessionChanged, this, [this] {
        reconnect();
        emit changed();
    });
    reconnect();
}

void MediaLayerController::reconnect()
{
    for (const auto& c : connections_)
        disconnect(c);
    connections_.clear();
    AnimationDocument* d = doc();
    const auto notify = [this] { emit changed(); };
    connections_ << connect(d, &AnimationDocument::currentLayerChanged, this, notify);
    connections_ << connect(d, &AnimationDocument::layerChanged, this, notify);
    connections_ << connect(d, &AnimationDocument::layerInserted, this, notify);
    connections_ << connect(d, &AnimationDocument::layerRemoved, this, notify);
    connections_ << connect(d, &AnimationDocument::currentFrameChanged, this, notify);
}

AnimationDocument* MediaLayerController::doc() const
{
    return editor_->document();
}

const Layer* MediaLayerController::current() const
{
    const Layer* l = doc()->layerById(doc()->currentLayerId());
    return l && l->isMedia() ? l : nullptr;
}

const MediaAsset* MediaLayerController::asset() const
{
    const Layer* l = current();
    return l ? doc()->asset(l->media.assetId) : nullptr;
}

void MediaLayerController::setStatus(const QString& text)
{
    if (text == status_)
        return;
    status_ = text;
    emit statusChanged();
}

// ------------------------------------------------------------------------------------------------ leitura
QString MediaLayerController::kind() const
{
    const Layer* l = current();
    return l ? layerContentName(l->content) : QString();
}

QVariantMap MediaLayerController::info() const
{
    const Layer* l = current();
    const MediaAsset* a = asset();
    if (!l || !a)
        return {};
    return {{QStringLiteral("name"), a->name},
            {QStringLiteral("format"), a->format.toUpper()},
            {QStringLiteral("width"), a->width},
            {QStringLiteral("height"), a->height},
            {QStringLiteral("bytes"), qint64(a->data.size())},
            {QStringLiteral("duration"), double(a->durationUs) / 1e6},
            {QStringLiteral("frameRate"), a->frameRate},
            {QStringLiteral("hasAudio"), a->hasAudio},
            {QStringLiteral("layerName"), l->name}};
}

int MediaLayerController::startFrame() const
{
    const Layer* l = current();
    return l ? l->media.startFrame + 1 : 1;
}

int MediaLayerController::frameCount() const
{
    const Layer* l = current();
    return l ? l->media.frameCount : 0;
}

double MediaLayerController::positionX() const
{
    const Layer* l = current();
    return l ? l->media.x : 0.0;
}

double MediaLayerController::positionY() const
{
    const Layer* l = current();
    return l ? l->media.y : 0.0;
}

double MediaLayerController::widthPx() const
{
    const Layer* l = current();
    const MediaAsset* a = asset();
    return l && a ? a->width * l->media.crop.width() * l->media.scaleX : 0.0;
}

double MediaLayerController::heightPx() const
{
    const Layer* l = current();
    const MediaAsset* a = asset();
    return l && a ? a->height * l->media.crop.height() * l->media.scaleY : 0.0;
}

double MediaLayerController::rotation() const
{
    const Layer* l = current();
    return l ? l->media.rotation : 0.0;
}

bool MediaLayerController::flippedH() const
{
    const Layer* l = current();
    return l && l->media.flipH;
}

bool MediaLayerController::flippedV() const
{
    const Layer* l = current();
    return l && l->media.flipV;
}

double MediaLayerController::cropLeft() const
{
    const Layer* l = current();
    return l ? l->media.crop.left() : 0.0;
}

double MediaLayerController::cropTop() const
{
    const Layer* l = current();
    return l ? l->media.crop.top() : 0.0;
}

double MediaLayerController::cropRight() const
{
    const Layer* l = current();
    return l ? 1.0 - l->media.crop.right() : 0.0;
}

double MediaLayerController::cropBottom() const
{
    const Layer* l = current();
    return l ? 1.0 - l->media.crop.bottom() : 0.0;
}

double MediaLayerController::trimStart() const
{
    const Layer* l = current();
    return l ? double(l->media.trimStartUs) / 1e6 : 0.0;
}

double MediaLayerController::trimEnd() const
{
    const Layer* l = current();
    return l ? double(l->media.trimEndUs) / 1e6 : 0.0;
}

// ------------------------------------------------------------------------------------------------ edição
bool MediaLayerController::apply(const MediaPlacement& after, const QString& text, bool dragging)
{
    const Layer* l = current();
    if (!l)
        return false;
    if (l->locked) {
        setStatus(tr("A camada \"%1\" está bloqueada.").arg(l->name));
        return false;
    }
    if (after == l->media)
        return true;
    Layer next = *l;
    next.media = after;
    QString why;
    if (!validateMediaLayer(next, doc()->assets(), &why)) {
        setStatus(tr("Ajuste recusado: %1").arg(why));
        return false;
    }
    if (editor_->isBusy())
        return false;
    if (dragging && dragMergeId_ == 0)
        dragMergeId_ = ++dragCounter_;
    editor_->undoStack()->push(std::make_unique<UpdateLayerCommand>(doc(), l->id, *l, next, text, dragging ? dragMergeId_ : 0));
    setStatus(QString());
    return true;
}

bool MediaLayerController::panelVisible() const
{
    return active() && hiddenFor_ != doc()->currentLayerId();
}

void MediaLayerController::hidePanel()
{
    hiddenFor_ = doc()->currentLayerId();
    emit changed();
}

void MediaLayerController::endDrag()
{
    dragMergeId_ = 0;
}

bool MediaLayerController::setFrames(int startFrameNumber, int count)
{
    const Layer* l = current();
    if (!l)
        return false;
    MediaPlacement m = l->media;
    m.startFrame = std::clamp(startFrameNumber - 1, 0, std::max(0, doc()->frameCount() - 1));
    m.frameCount = std::clamp(count, 0, doc()->frameCount());
    return apply(m, later("Quadros da mídia"), false);
}

bool MediaLayerController::setPosition(double x, double y, bool dragging)
{
    const Layer* l = current();
    if (!l || !std::isfinite(x) || !std::isfinite(y))
        return false;
    MediaPlacement m = l->media;
    m.x = std::clamp(x, -1e6, 1e6);
    m.y = std::clamp(y, -1e6, 1e6);
    return apply(m, later("Posição da mídia"), dragging);
}

bool MediaLayerController::setSize(double width, double height, bool keepAspect, bool dragging)
{
    const Layer* l = current();
    const MediaAsset* a = asset();
    if (!l || !a || !std::isfinite(width) || width <= 0 || (!keepAspect && (!std::isfinite(height) || height <= 0)))
        return false;
    MediaPlacement m = l->media;
    const double baseW = a->width * m.crop.width(), baseH = a->height * m.crop.height();
    const double sx = std::clamp(width / baseW, MediaPlacement::kMinScale, MediaPlacement::kMaxScale);
    const double sy = keepAspect ? std::clamp(sx * m.scaleY / m.scaleX, MediaPlacement::kMinScale, MediaPlacement::kMaxScale)
                                 : std::clamp(height / baseH, MediaPlacement::kMinScale, MediaPlacement::kMaxScale);
    m.scaleX = sx;
    m.scaleY = sy;
    return apply(m, later("Tamanho da mídia"), dragging);
}

bool MediaLayerController::setRotation(double degrees, bool dragging)
{
    const Layer* l = current();
    if (!l || !std::isfinite(degrees))
        return false;
    MediaPlacement m = l->media;
    m.rotation = std::fmod(degrees, 360.0);
    return apply(m, later("Girar mídia"), dragging);
}

bool MediaLayerController::flipHorizontal()
{
    const Layer* l = current();
    if (!l)
        return false;
    MediaPlacement m = l->media;
    m.flipH = !m.flipH;
    return apply(m, later("Espelhar mídia"), false);
}

bool MediaLayerController::flipVertical()
{
    const Layer* l = current();
    if (!l)
        return false;
    MediaPlacement m = l->media;
    m.flipV = !m.flipV;
    return apply(m, later("Espelhar mídia"), false);
}

bool MediaLayerController::setCrop(double left, double top, double right, double bottom, bool dragging)
{
    const Layer* l = current();
    const MediaAsset* a = asset();
    if (!l || !a)
        return false;
    for (double v : {left, top, right, bottom})
        if (!std::isfinite(v))
            return false;
    left = std::clamp(left, 0.0, 0.99);
    top = std::clamp(top, 0.0, 0.99);
    right = std::clamp(right, 0.0, 0.99 - left);
    bottom = std::clamp(bottom, 0.0, 0.99 - top);
    MediaPlacement m = l->media;
    const QRectF next(left, top, 1.0 - left - right, 1.0 - top - bottom);
    // o que sobra fica no MESMO lugar na tela: o centro do recorte anda junto com o conteúdo (escala, espelho e rotação)
    const QPointF delta((next.center().x() - m.crop.center().x()) * a->width, (next.center().y() - m.crop.center().y()) * a->height);
    QTransform linear;
    linear.rotate(m.rotation);
    linear.scale((m.flipH ? -1.0 : 1.0) * m.scaleX, (m.flipV ? -1.0 : 1.0) * m.scaleY);
    const QPointF shift = linear.map(delta);
    m.crop = next;
    m.x += shift.x();
    m.y += shift.y();
    return apply(m, later("Recortar mídia"), dragging);
}

bool MediaLayerController::resetPlacement()
{
    const Layer* l = current();
    if (!l)
        return false;
    MediaPlacement m = l->media;
    m.x = editor_->canvasWidth() / 2.0;
    m.y = editor_->canvasHeight() / 2.0;
    m.scaleX = m.scaleY = 1.0;
    m.rotation = 0;
    m.flipH = m.flipV = false;
    m.crop = QRectF(0, 0, 1, 1);
    return apply(m, later("Mídia no tamanho original"), false);
}

bool MediaLayerController::fitToStage()
{
    const Layer* l = current();
    const MediaAsset* a = asset();
    if (!l || !a || a->width <= 0 || a->height <= 0)
        return false;
    MediaPlacement m = l->media;
    const double s = std::min(editor_->canvasWidth() / (a->width * m.crop.width()), editor_->canvasHeight() / (a->height * m.crop.height()));
    m.scaleX = m.scaleY = std::clamp(s, MediaPlacement::kMinScale, MediaPlacement::kMaxScale);
    m.rotation = 0;
    m.x = editor_->canvasWidth() / 2.0;
    m.y = editor_->canvasHeight() / 2.0;
    return apply(m, later("Mídia no tamanho do Stage"), false);
}

bool MediaLayerController::setTrim(double startSeconds, double endSeconds, bool dragging)
{
    const Layer* l = current();
    const MediaAsset* a = asset();
    if (!l || !a || l->content != LayerContent::Video || !std::isfinite(startSeconds) || !std::isfinite(endSeconds))
        return false;
    MediaPlacement m = l->media;
    constexpr qint64 kMin = 100'000; // 0,1 s
    qint64 s = std::clamp<qint64>(qint64(std::llround(startSeconds * 1e6)), 0, std::max<qint64>(0, a->durationUs - kMin));
    qint64 e = std::clamp<qint64>(qint64(std::llround(endSeconds * 1e6)), s + kMin, a->durationUs);
    m.trimStartUs = s;
    m.trimEndUs = e;
    return apply(m, later("Trecho do vídeo"), dragging);
}

bool MediaLayerController::videoSupported() const
{
    return MediaRasterizer::videoSupported();
}

QString MediaLayerController::videoTime() const
{
    const Layer* l = current();
    if (!l || l->content != LayerContent::Video || !audio_)
        return {};
    const qint64 t = editor_->engine()->videoTimeAt(*l, doc()->currentIndex());
    return t < 0 ? QString() : audio_->timeText(double(t) / 1e6);
}

bool MediaLayerController::separateAudio()
{
    const Layer* l = current();
    if (!l || !audio_)
        return false;
    if (!audio_->separateVideoAudio(*l)) {
        setStatus(audio_->status());
        return false;
    }
    setStatus(tr("O áudio do vídeo está na Área de Áudio, alinhado com a camada."));
    return true;
}

bool MediaLayerController::prepareRotoscope()
{
    const Layer* l = current();
    if (!l || editor_->isBusy() || !editor_->prepareForEdit())
        return false;
    AnimationDocument* d = doc();
    auto sequence = std::make_unique<SequenceCommand>(later("Preparar rotoscopia"));
    Layer dimmed = *l;
    dimmed.opacity = 0.5;
    dimmed.locked = true;
    if (!(dimmed == *l))
        sequence->append(std::make_unique<UpdateLayerCommand>(d, l->id, *l, dimmed, QString()));
    Layer drawing;
    drawing.id = d->allocateLayerId();
    drawing.name = tr("Rotoscopia");
    drawing.kind = LayerKind::Character;
    sequence->append(std::make_unique<AddLayerCommand>(d, drawing, d->indexOfLayer(l->id) + 1));
    editor_->undoStack()->push(std::move(sequence));
    if (!d->layerById(drawing.id))
        return false;
    editor_->selectLayer(drawing.id);
    setStatus(QString());
    return true;
}

bool MediaLayerController::copyLayer()
{
    const Layer* l = current();
    const MediaAsset* a = asset();
    if (!l || !a)
        return false;
    clipboard_ = Clip{*l, *a};
    emit clipboardChanged();
    setStatus(tr("Camada \"%1\" copiada.").arg(l->name));
    return true;
}

bool MediaLayerController::pasteLayer()
{
    if (!clipboard_ || editor_->isBusy() || !editor_->prepareForEdit())
        return false;
    AnimationDocument* d = doc();
    const QString id = d->addAsset(clipboard_->asset); // o mesmo arquivo = o mesmo ativo (nada duplicado)
    if (id.isEmpty())
        return false;
    Layer l = clipboard_->layer;
    l.id = d->allocateLayerId();
    l.locked = false;
    l.media.assetId = id;
    l.media.startFrame = d->currentIndex();
    if (l.media.frameCount > 0)
        l.media.frameCount = std::min(l.media.frameCount, d->frameCount() - l.media.startFrame);
    const int at = d->currentLayerIndex() + 1;
    auto command = std::make_unique<AddLayerCommand>(d, l, at);
    command->setText(later("Colar camada de mídia"));
    editor_->undoStack()->push(std::move(command));
    if (!d->layerById(l.id)) {
        setStatus(tr("A camada não pôde ser colada."));
        return false;
    }
    setStatus(QString());
    return true;
}

} // namespace flippad
