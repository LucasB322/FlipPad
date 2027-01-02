#include <memory>
#include <optional>

#include "domain/AnimationDocument.h"

#include <QSet>

#include <algorithm>
#include <cmath>
#include <utility>

namespace flippad {
namespace {

Layer makeLayer(LayerId id, const QString& name, LayerKind kind)
{
    Layer l;
    l.id = id;
    l.name = name;
    l.kind = kind;
    return l;
}

QString sanitizedName(const QString& raw, const QString& fallback)
{
    QString name = raw.trimmed();
    name.truncate(Layer::kMaxNameLength);
    return name.isEmpty() ? fallback : name;
}

} // namespace

AnimationDocument::AnimationDocument(AnimationSettings settings, int initialFrameCount, LayerPreset preset,
                                     QObject* parent)
    : QObject(parent)
    , settings_(settings.sanitized())
{
    if (preset == LayerPreset::Standard) {
        scene_.layers.append(makeLayer(allocateLayerId(), tr("Fundo"), LayerKind::Background));
        scene_.layers.append(makeLayer(allocateLayerId(), tr("Cenário"), LayerKind::Scenery));
        scene_.layers.append(makeLayer(allocateLayerId(), tr("Personagem"), LayerKind::Character));
        scene_.layers.append(makeLayer(allocateLayerId(), tr("Efeitos"), LayerKind::Effects));
        currentLayerIndex_ = 2; // começa em "Personagem"
    } else {
        scene_.layers.append(makeLayer(allocateLayerId(), tr("Camada 1"), LayerKind::Character));
        currentLayerIndex_ = 0;
    }
    const int n = qMax(1, initialFrameCount);
    for (int i = 0; i < n; ++i)
        scene_.frames.append(AnimationFrame(allocateFrameId()));
}

AnimationDocument::AnimationDocument(AnimationSettings settings, Scene scene)
    : QObject(nullptr)
    , settings_(settings)
    , scene_(std::move(scene))
{
    // Os alocadores precisam ficar além de qualquer id já presente nos dados.
    for (const Layer& l : std::as_const(scene_.layers))
        nextLayerId_ = std::max(nextLayerId_, l.id + 1);
    for (const AnimationFrame& f : std::as_const(scene_.frames)) {
        nextFrameId_ = std::max(nextFrameId_, f.id() + 1);
        for (auto it = f.cels().constBegin(); it != f.cels().constEnd(); ++it) {
            nextContentId_ = std::max(nextContentId_, it.value()->id() + 1);
            for (const Stroke& s : it.value()->strokes())
                nextStrokeId_ = std::max(nextStrokeId_, s.id + 1);
        }
    }
    for (const AudioLane& l : std::as_const(scene_.audio.lanes))
        nextAudioId_ = std::max(nextAudioId_, l.id + 1);
    for (const AudioClip& c : std::as_const(scene_.audio.clips))
        nextAudioId_ = std::max<quint64>(nextAudioId_, std::max(c.id, c.groupId) + 1);
}

std::unique_ptr<AnimationDocument> AnimationDocument::fromScene(AnimationSettings settings, Scene scene,
                                                                LayerId currentLayer, int currentFrameIndex,
                                                                QString* error)
{
    if (!validateScene(scene, error))
        return nullptr;
    std::unique_ptr<AnimationDocument> doc(new AnimationDocument(settings.sanitized(), std::move(scene)));
    const int li = doc->indexOfLayer(currentLayer);
    doc->currentLayerIndex_ = li >= 0 ? li : doc->layerCount() - 1; // sem seleção válida: camada do topo
    doc->currentIndex_ = qBound(0, currentFrameIndex, doc->frameCount() - 1);
    return doc;
}

void AnimationDocument::setFramesPerSecond(int fps)
{
    const int clamped = qBound(AnimationSettings::kMinFps, fps, AnimationSettings::kMaxFps);
    if (clamped == settings_.framesPerSecond)
        return;
    settings_.framesPerSecond = clamped;
    emit framesPerSecondChanged(clamped);
}

QString AnimationDocument::addAsset(MediaAsset asset)
{
    if (asset.id.isEmpty())
        asset.id = mediaAssetId(asset.data);
    if (findAsset(scene_.assets, asset.id))
        return asset.id; // o mesmo conteúdo já está no projeto
    if (!validateAsset(asset, nullptr))
        return QString();
    const QString id = asset.id;
    scene_.assets.append(std::move(asset));
    emit assetsChanged();
    return id;
}

bool AnimationDocument::setAssetPeaks(const QString& id, const QByteArray& peaks)
{
    for (MediaAsset& a : scene_.assets) {
        if (a.id != id)
            continue;
        MediaAsset candidate = a;
        candidate.peaks = peaks;
        if (!validateAsset(candidate, nullptr))
            return false;
        if (a.peaks == peaks)
            return true;
        a.peaks = peaks;
        emit assetsChanged();
        return true;
    }
    return false;
}

bool AnimationDocument::setAudio(AudioArrangement audio)
{
    if (!validateArrangement(audio, scene_.assets, nullptr))
        return false;
    if (audio == scene_.audio)
        return true;
    for (const AudioLane& l : audio.lanes)
        nextAudioId_ = std::max(nextAudioId_, l.id + 1);
    for (const AudioClip& c : audio.clips)
        nextAudioId_ = std::max<quint64>(nextAudioId_, std::max(c.id, c.groupId) + 1);
    scene_.audio = std::move(audio);
    emit audioChanged();
    return true;
}

bool AnimationDocument::addBrushTip(const BrushTipData& tip)
{
    if (!tip.id.startsWith(QLatin1String("sha1-")) || tip.data.isEmpty() || tip.data.size() > BrushTipData::kMaxBytes)
        return false;
    for (const BrushTipData& t : scene_.brushTips)
        if (t.id == tip.id)
            return true;
    if (scene_.brushTips.size() >= BrushTipData::kMaxTips)
        return false;
    scene_.brushTips.append(tip);
    return true;
}

bool AnimationDocument::addFont(const EmbeddedFont& font)
{
    if (font.family.isEmpty() || font.data.isEmpty() || font.data.size() > EmbeddedFont::kMaxBytes)
        return false;
    for (EmbeddedFont& f : scene_.fonts) {
        if (f.family == font.family) {
            if (f == font)
                return true;
            f = font;
            emit fontsChanged();
            return true;
        }
    }
    if (scene_.fonts.size() >= EmbeddedFont::kMaxFonts)
        return false;
    scene_.fonts.append(font);
    emit fontsChanged();
    return true;
}

void AnimationDocument::setPlaybackMode(PlaybackMode mode)
{
    if (mode == settings_.playbackMode || int(mode) > int(PlaybackMode::PingPong))
        return;
    settings_.playbackMode = mode;
    emit playbackModeChanged();
}

void AnimationDocument::bumpComposition()
{
    ++compositionRevision_;
    emit compositionChanged();
}

// ------------------------------------------------------------------------- quadros
const AnimationFrame* AnimationDocument::frameById(FrameId id) const
{
    const int i = indexOfFrame(id);
    return i < 0 ? nullptr : &scene_.frames.at(i);
}

int AnimationDocument::indexOfFrame(FrameId id) const
{
    for (int i = 0; i < scene_.frames.size(); ++i) {
        if (scene_.frames.at(i).id() == id)
            return i;
    }
    return -1;
}

int AnimationDocument::totalHoldCount() const
{
    int total = 0;
    for (const AnimationFrame& f : scene_.frames)
        total += f.holdCount();
    return total;
}

bool AnimationDocument::setCurrentIndex(int index)
{
    if (index < 0 || index >= scene_.frames.size())
        return false;
    if (index != currentIndex_) {
        currentIndex_ = index;
        emit currentFrameChanged(scene_.frames.at(index).id(), index);
    }
    return true;
}

bool AnimationDocument::setCurrentFrameId(FrameId id)
{
    const int i = indexOfFrame(id);
    return i >= 0 && setCurrentIndex(i);
}

bool AnimationDocument::insertFrame(int index, AnimationFrame frame)
{
    if (index < 0 || index > scene_.frames.size())
        return false;
    if (frame.id() == kInvalidFrameId || indexOfFrame(frame.id()) >= 0)
        return false;

    // Defesa: células de camadas que não existem (mais) não podem entrar no documento.
    const QList<LayerId> keys = frame.cels().keys();
    for (LayerId layer : keys) {
        if (indexOfLayer(layer) < 0)
            frame.takeCel(layer);
    }

    nextFrameId_ = std::max(nextFrameId_, frame.id() + 1);
    emit frameAboutToBeInserted(index);
    scene_.frames.insert(index, std::move(frame));
    const int oldCurrent = currentIndex_;
    if (index <= currentIndex_)
        ++currentIndex_; // a seleção continua no mesmo quadro
    emit frameInserted(index);
    if (currentIndex_ != oldCurrent)
        emit currentFrameChanged(currentFrameId(), currentIndex_);
    return true;
}

std::optional<AnimationFrame> AnimationDocument::takeFrame(int index)
{
    if (index < 0 || index >= scene_.frames.size() || scene_.frames.size() == 1)
        return std::nullopt; // o documento nunca fica sem quadros

    const int oldCurrent = currentIndex_;
    const bool removedWasCurrent = (index == currentIndex_);
    emit frameAboutToBeRemoved(index);
    AnimationFrame removed = scene_.frames.takeAt(index);
    if (index < currentIndex_)
        --currentIndex_;
    else if (removedWasCurrent)
        currentIndex_ = qMin(currentIndex_, int(scene_.frames.size()) - 1); // vizinho seguinte (ou o último)
    emit frameRemoved(index, removed.id());
    if (removedWasCurrent || currentIndex_ != oldCurrent)
        emit currentFrameChanged(currentFrameId(), currentIndex_);
    return removed;
}

bool AnimationDocument::moveFrame(int from, int to)
{
    const int n = int(scene_.frames.size());
    if (from == to || from < 0 || to < 0 || from >= n || to >= n)
        return false;

    emit frameAboutToBeMoved(from, to);
    scene_.frames.move(from, to);
    const int oldCurrent = currentIndex_;
    if (currentIndex_ == from)
        currentIndex_ = to;
    else if (from < currentIndex_ && currentIndex_ <= to)
        --currentIndex_;
    else if (to <= currentIndex_ && currentIndex_ < from)
        ++currentIndex_;
    emit frameMoved(from, to);
    if (currentIndex_ != oldCurrent)
        emit currentFrameChanged(currentFrameId(), currentIndex_);
    return true;
}

bool AnimationDocument::setFrameHold(int index, int hold)
{
    if (index < 0 || index >= scene_.frames.size())
        return false;
    hold = qBound(1, hold, kMaxHold);
    if (scene_.frames[index].holdCount() == hold)
        return true;
    scene_.frames[index].setHoldCount(hold);
    emit frameHoldChanged(scene_.frames[index].id(), index);
    return true;
}

bool AnimationDocument::replaceFrames(const QList<AnimationFrame>& target, FrameId current)
{
    if (target.isEmpty())
        return false;
    QSet<FrameId> wanted;
    for (const AnimationFrame& f : target) {
        if (f.id() == kInvalidFrameId || wanted.contains(f.id()))
            return false;
        wanted.insert(f.id());
    }
    // 1) os novos entram perto da posição final (o documento nunca fica sem quadros no meio do caminho)
    for (int i = 0; i < target.size(); ++i)
        if (indexOfFrame(target[i].id()) < 0)
            insertFrame(qMin(i, frameCount()), target[i]);
    // 2) os que não estão na lista saem (de trás para frente)
    for (int i = frameCount() - 1; i >= 0; --i)
        if (!wanted.contains(scene_.frames.at(i).id()))
            takeFrame(i);
    // 3) ordem final
    for (int i = 0; i < target.size(); ++i) {
        const int j = indexOfFrame(target[i].id());
        if (j != i)
            moveFrame(j, i);
    }
    // 4) células e exposições dos quadros que já existiam
    for (int i = 0; i < target.size(); ++i) {
        const AnimationFrame& want = target[i];
        const AnimationFrame& have = scene_.frames.at(i);
        QSet<LayerId> layers;
        for (auto it = have.cels().constBegin(); it != have.cels().constEnd(); ++it)
            layers.insert(it.key());
        for (auto it = want.cels().constBegin(); it != want.cels().constEnd(); ++it)
            layers.insert(it.key());
        for (LayerId layer : std::as_const(layers)) {
            const CelPtr next = want.cel(layer);
            if (scene_.frames.at(i).cel(layer) != next && indexOfLayer(layer) >= 0)
                setCel(want.id(), layer, next);
        }
        setFrameHold(i, want.holdCount());
    }
    setCurrentFrameId(current);
    return true;
}

// ------------------------------------------------------------------------- camadas
const Layer* AnimationDocument::layerById(LayerId id) const
{
    const int i = indexOfLayer(id);
    return i < 0 ? nullptr : &scene_.layers.at(i);
}

int AnimationDocument::indexOfLayer(LayerId id) const
{
    for (int i = 0; i < scene_.layers.size(); ++i) {
        if (scene_.layers.at(i).id == id)
            return i;
    }
    return -1;
}

bool AnimationDocument::setCurrentLayerIndex(int index)
{
    if (index < 0 || index >= scene_.layers.size())
        return false;
    if (index != currentLayerIndex_) {
        currentLayerIndex_ = index;
        emit currentLayerChanged(scene_.layers.at(index).id, index);
    }
    return true;
}

bool AnimationDocument::setCurrentLayerId(LayerId id)
{
    const int i = indexOfLayer(id);
    return i >= 0 && setCurrentLayerIndex(i);
}

bool AnimationDocument::insertLayer(int index, Layer layer)
{
    if (index < 0 || index > scene_.layers.size())
        return false;
    if (layer.id == kInvalidLayerId || indexOfLayer(layer.id) >= 0)
        return false;
    if (!validateMediaLayer(layer, scene_.assets, nullptr)) // Mega Update: a mídia precisa estar no projeto
        return false;

    layer.name = sanitizedName(layer.name, tr("Camada"));
    layer.opacity = std::isfinite(layer.opacity) ? qBound(0.0, layer.opacity, 1.0) : 1.0;
    nextLayerId_ = std::max(nextLayerId_, layer.id + 1);

    emit layerAboutToBeInserted(index);
    scene_.layers.insert(index, std::move(layer));
    const int oldCurrent = currentLayerIndex_;
    if (index <= currentLayerIndex_)
        ++currentLayerIndex_; // a camada selecionada continua a mesma
    emit layerInserted(index);
    if (currentLayerIndex_ != oldCurrent)
        emit currentLayerChanged(currentLayerId(), currentLayerIndex_);
    bumpComposition();
    return true;
}

std::optional<AnimationDocument::RemovedLayer> AnimationDocument::takeLayer(int index)
{
    if (index < 0 || index >= scene_.layers.size() || scene_.layers.size() == 1)
        return std::nullopt; // o documento nunca fica sem camadas

    RemovedLayer removed;
    removed.index = index;
    removed.layer = scene_.layers.at(index);

    const int oldCurrent = currentLayerIndex_;
    const bool wasCurrent = (index == oldCurrent);
    emit layerAboutToBeRemoved(index);
    for (AnimationFrame& frame : scene_.frames) { // as células saem junto com a camada
        if (CelPtr cel = frame.takeCel(removed.layer.id))
            removed.cels.insert(frame.id(), std::move(cel));
    }
    scene_.layers.removeAt(index);
    if (index < currentLayerIndex_)
        --currentLayerIndex_;
    else if (wasCurrent)
        currentLayerIndex_ = qMax(0, index - 1); // a camada logo abaixo (ou a nova base)
    emit layerRemoved(index, removed.layer.id);
    if (wasCurrent || currentLayerIndex_ != oldCurrent)
        emit currentLayerChanged(currentLayerId(), currentLayerIndex_);
    bumpComposition();
    return removed;
}

bool AnimationDocument::restoreLayer(const RemovedLayer& removed)
{
    if (!insertLayer(removed.index, removed.layer))
        return false;
    for (auto it = removed.cels.constBegin(); it != removed.cels.constEnd(); ++it) {
        const int fi = indexOfFrame(it.key());
        if (fi < 0)
            continue; // o quadro não existe mais: a célula dele não volta
        scene_.frames[fi].setCel(removed.layer.id, it.value());
        emit celChanged(it.key(), removed.layer.id, fi);
    }
    return true;
}

bool AnimationDocument::moveLayer(int from, int to)
{
    const int n = int(scene_.layers.size());
    if (from == to || from < 0 || to < 0 || from >= n || to >= n)
        return false;

    emit layerAboutToBeMoved(from, to);
    scene_.layers.move(from, to);
    const int oldCurrent = currentLayerIndex_;
    if (currentLayerIndex_ == from)
        currentLayerIndex_ = to;
    else if (from < currentLayerIndex_ && currentLayerIndex_ <= to)
        --currentLayerIndex_;
    else if (to <= currentLayerIndex_ && currentLayerIndex_ < from)
        ++currentLayerIndex_;
    emit layerMoved(from, to);
    if (currentLayerIndex_ != oldCurrent)
        emit currentLayerChanged(currentLayerId(), currentLayerIndex_);
    bumpComposition();
    return true;
}

bool AnimationDocument::updateLayer(LayerId id, const Layer& props)
{
    const int i = indexOfLayer(id);
    if (i < 0)
        return false;
    Layer& layer = scene_.layers[i];

    Layer next = layer;
    next.name = sanitizedName(props.name, layer.name);
    next.kind = props.kind;
    next.visible = props.visible;
    next.opacity = std::isfinite(props.opacity) ? qBound(0.0, props.opacity, 1.0) : layer.opacity;
    next.locked = props.locked;
    next.blend = int(props.blend) <= int(LayerBlend::Add) ? props.blend : layer.blend;
    next.effects = props.effects.mid(0, LayerEffect::kMaxPerLayer);
    next.mask = int(props.mask) <= int(LayerMask::Luminance) ? props.mask : layer.mask;
    if (layer.isMedia() && props.content == layer.content) { // Mega Update: posição, escala, recorte, quadros da mídia
        Layer candidate = next;
        candidate.media = props.media;
        if (validateMediaLayer(candidate, scene_.assets, nullptr))
            next.media = props.media;
    }
    if (next == layer)
        return true;

    const bool affectsComposition = next.visible != layer.visible || next.opacity != layer.opacity || next.blend != layer.blend ||
                                    next.effects != layer.effects || next.mask != layer.mask || next.media != layer.media;
    layer = next;
    emit layerChanged(id, i);
    if (affectsComposition)
        bumpComposition();
    return true;
}

// -------------------------------------------------------------------------- células
CelPtr AnimationDocument::cel(FrameId frame, LayerId layer) const
{
    const AnimationFrame* f = frameById(frame);
    return f ? f->cel(layer) : nullptr;
}

bool AnimationDocument::setCel(FrameId frame, LayerId layer, CelPtr content)
{
    const int fi = indexOfFrame(frame);
    const int li = indexOfLayer(layer);
    if (fi < 0 || li < 0)
        return false;
    if (content && scene_.layers[li].isMedia()) // camada de imagem/vídeo não tem desenho
        return false;
    if (content)
        nextContentId_ = std::max(nextContentId_, content->id() + 1);
    scene_.frames[fi].setCel(layer, std::move(content));
    emit celChanged(frame, layer, fi);
    return true;
}

} // namespace flippad
