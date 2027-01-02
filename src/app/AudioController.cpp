#include "app/AudioController.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QUrl>

#include "app/EditorController.h"
#include "app/OwnAudioDecoder.h"
#include "domain/Language.h"
#include "history/Commands.h"
#include "media/AudioCodec.h"

namespace flippad {

namespace {

QString localPath(const QString& pathOrUrl)
{
    const QUrl url(pathOrUrl);
    return url.isLocalFile() ? url.toLocalFile() : pathOrUrl;
}

QString labelOf(const QString& format)
{
    if (format == QLatin1String("aiff"))
        return QStringLiteral("AIFF");
    if (format == QLatin1String("m4a"))
        return QStringLiteral("M4A");
    return format.toUpper();
}

qint64 toUs(double seconds)
{
    return std::isfinite(seconds) ? qint64(std::llround(std::clamp(seconds, -1e6, 1e6) * 1e6)) : 0;
}

double toSec(qint64 us)
{
    return double(us) / 1e6;
}

// MP3 e MP2 decodificam no próprio FlipPad, numa thread de fundo (vários segundos num celular para um arquivo longo).
// WAV, AIFF e CAF com PCM são só cópia de amostras: ficam na hora.
bool backgroundFormat(const QString& format)
{
    return format == QLatin1String("mp3") || format == QLatin1String("mp2");
}

QString curveName(VolumeCurve c)
{
    return volumeCurveName(c);
}

// Envelope só dos keyframes (sem o ganho do clipe nem os fades) no instante t do clipe.
double keyGainAt(const AudioClip& c, qint64 t)
{
    if (c.keys.isEmpty())
        return 1.0;
    AudioClip k = c;
    k.gain = 1.f;
    k.fadeInUs = k.fadeOutUs = 0;
    return clipGainAt(k, std::clamp<qint64>(t, 0, std::max<qint64>(0, k.lengthUs() - 1)));
}

// O mesmo clipe com outro trecho do arquivo. Os keyframes acompanham o som (a mesma posição no arquivo); os que ficam
// de fora viram um keyframe na borda com o volume daquele ponto (o envelope não muda onde o som continua); os fades
// cabem no tamanho novo.
AudioClip retrimmed(const AudioClip& c, qint64 newStart, qint64 newEnd)
{
    AudioClip r = c;
    r.trimStartUs = newStart;
    r.trimEndUs = newEnd;
    const qint64 length = newEnd - newStart;
    const qint64 from = newStart - c.trimStartUs; // instante antigo que vira 0
    const qint64 to = from + length;              // instante antigo que vira o fim
    if (!c.keys.isEmpty()) {
        QList<VolumeKey> keys;
        const VolumeKey* before = nullptr;
        bool after = false;
        for (const VolumeKey& k : c.keys) {
            if (k.timeUs < from)
                before = &k;
            else if (k.timeUs > to)
                after = true;
            else
                keys.append(VolumeKey{k.timeUs - from, k.gain, k.curve});
        }
        if (before && keys.size() < AudioClip::kMaxKeys && (keys.isEmpty() || keys.first().timeUs > 0))
            keys.prepend(VolumeKey{0, float(keyGainAt(c, from)), before->curve});
        if (after && keys.size() < AudioClip::kMaxKeys && (keys.isEmpty() || keys.last().timeUs < length))
            keys.append(VolumeKey{length, float(keyGainAt(c, to)), VolumeCurve::Linear});
        r.keys = keys;
    }
    if (r.fadeInUs + r.fadeOutUs > length) {
        const double k = double(length) / double(r.fadeInUs + r.fadeOutUs);
        r.fadeInUs = qint64(double(r.fadeInUs) * k);
        r.fadeOutUs = std::min(length - r.fadeInUs, qint64(double(r.fadeOutUs) * k));
    }
    return r;
}

MediaAsset assetFromPcm(const media::PcmAudio& pcm, const QByteArray& data, const QString& format, const QString& name)
{
    MediaAsset a;
    a.id = mediaAssetId(data);
    a.kind = MediaKind::Audio;
    a.name = name.left(MediaAsset::kMaxNameLength);
    a.format = format;
    a.data = data;
    a.durationUs = pcm.durationUs();
    a.peaks = media::computePeaks(pcm, MediaAsset::kPeakIntervalUs);
    return a;
}

QVariantList keysToVariant(const AudioClip& c)
{
    QVariantList list;
    for (const VolumeKey& k : c.keys)
        list.append(QVariantMap{{QStringLiteral("time"), toSec(k.timeUs)},
                                {QStringLiteral("gain"), double(k.gain)},
                                {QStringLiteral("curve"), curveName(k.curve)}});
    return list;
}

} // namespace

// ================================================================================================ modelos
AudioLanesModel::AudioLanesModel(AudioController* owner)
    : QAbstractListModel(owner)
    , owner_(owner)
{
}

int AudioLanesModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : int(ids_.size());
}

QVariant AudioLanesModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= ids_.size())
        return {};
    const AudioLane* l = owner_->laneById(ids_[index.row()]);
    if (!l)
        return {};
    switch (role) {
    case IdRole: return qint64(l->id);
    case NameRole: return l->name;
    case VolumeRole: return double(l->volume);
    case MutedRole: return l->muted;
    case SoloRole: return l->solo;
    case LockedRole: return l->locked;
    case VisibleRole: return l->visible;
    case GroupRole: return l->group;
    case AudibleRole: return laneAudible(owner_->arrangement(), *l);
    case ClipCountRole:
        return int(std::count_if(owner_->arrangement().clips.cbegin(), owner_->arrangement().clips.cend(),
                                 [&](const AudioClip& c) { return c.laneId == l->id; }));
    default: return {};
    }
}

QHash<int, QByteArray> AudioLanesModel::roleNames() const
{
    return {{IdRole, "laneId"},     {NameRole, "name"},       {VolumeRole, "volume"}, {MutedRole, "muted"},
            {SoloRole, "solo"},     {LockedRole, "locked"},   {VisibleRole, "shown"}, {GroupRole, "group"},
            {AudibleRole, "audible"}, {ClipCountRole, "clipCount"}};
}

void AudioLanesModel::sync()
{
    QList<quint64> ids;
    for (const AudioLane& l : owner_->arrangement().lanes)
        ids.append(l.id);
    if (ids == ids_) {
        if (!ids_.isEmpty())
            emit dataChanged(index(0), index(int(ids_.size()) - 1));
        return;
    }
    beginResetModel();
    ids_ = ids;
    endResetModel();
    emit countChanged();
}

AudioClipsModel::AudioClipsModel(AudioController* owner)
    : QAbstractListModel(owner)
    , owner_(owner)
{
}

int AudioClipsModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : int(ids_.size());
}

QVariant AudioClipsModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= ids_.size())
        return {};
    const AudioClip* c = owner_->clipById(ids_[index.row()]);
    if (!c)
        return {};
    const MediaAsset* a = owner_->assetById(c->assetId);
    switch (role) {
    case IdRole: return qint64(c->id);
    case LaneIdRole: return qint64(c->laneId);
    case LaneRowRole: return owner_->laneIndex(c->laneId);
    case AssetIdRole: return c->assetId;
    case NameRole: return !c->name.isEmpty() ? c->name : (a ? a->name : QString());
    case FormatRole: return a ? labelOf(a->format) : QString();
    case StartRole: return toSec(owner_->clipStartUs(*c));
    case LengthRole: return toSec(c->lengthUs());
    case TrimStartRole: return toSec(c->trimStartUs);
    case TrimEndRole: return toSec(c->trimEndUs);
    case SourceDurationRole: return a ? toSec(a->durationUs) : 0.0;
    case StartFrameRole: return c->startFrame;
    case OffsetRole: return toSec(c->offsetUs);
    case GainRole: return double(c->gain);
    case FadeInRole: return toSec(c->fadeInUs);
    case FadeOutRole: return toSec(c->fadeOutUs);
    case KeysRole: return keysToVariant(*c);
    case GroupRole: return qint64(c->groupId);
    case SelectedRole: return owner_->isSelected(qint64(c->id));
    case DecodedRole: return bool(owner_->pcmFor(c->assetId));
    case PeaksRole: return a ? a->peaks : QByteArray();
    case LockedRole: {
        const AudioLane* l = owner_->laneById(c->laneId);
        return l && l->locked;
    }
    case LaneVisibleRole: {
        const AudioLane* l = owner_->laneById(c->laneId);
        return !l || l->visible;
    }
    case LaneAudibleRole: {
        const AudioLane* l = owner_->laneById(c->laneId);
        return l && laneAudible(owner_->arrangement(), *l);
    }
    default: return {};
    }
}

QHash<int, QByteArray> AudioClipsModel::roleNames() const
{
    return {{IdRole, "clipId"},          {LaneIdRole, "laneId"},         {LaneRowRole, "laneRow"},
            {AssetIdRole, "assetId"},    {NameRole, "name"},             {FormatRole, "format"},
            {StartRole, "start"},        {LengthRole, "length"},         {TrimStartRole, "trimStart"},
            {TrimEndRole, "trimEnd"},    {SourceDurationRole, "sourceDuration"}, {StartFrameRole, "startFrame"},
            {OffsetRole, "offset"},      {GainRole, "gain"},             {FadeInRole, "fadeIn"},
            {FadeOutRole, "fadeOut"},    {KeysRole, "keys"},             {GroupRole, "groupId"},
            {SelectedRole, "selected"},  {DecodedRole, "decoded"},       {PeaksRole, "peaks"},
            {LockedRole, "locked"},      {LaneVisibleRole, "laneVisible"}, {LaneAudibleRole, "laneAudible"}};
}

void AudioClipsModel::sync()
{
    QList<quint64> ids;
    for (const AudioClip& c : owner_->arrangement().clips)
        ids.append(c.id);
    if (ids == ids_) {
        if (!ids_.isEmpty())
            emit dataChanged(index(0), index(int(ids_.size()) - 1));
        return;
    }
    beginResetModel();
    ids_ = ids;
    endResetModel();
    emit countChanged();
}

void AudioClipsModel::refreshRoles(const QList<int>& roles)
{
    if (!ids_.isEmpty())
        emit dataChanged(index(0), index(int(ids_.size()) - 1), roles);
}

// ================================================================================================ controlador
AudioController::AudioController(EditorController* editor, AudioBackend backend, QObject* parent)
    : QObject(parent)
    , editor_(editor)
    , backend_(std::move(backend))
    , ownDecoder_(std::make_unique<OwnAudioDecoder>())
    , lanesModel_(this)
    , clipsModel_(this)
{
    onLanguageChange(this, &AudioController::languageChanged);
    onLanguageChange(this, [this] { setStatus(QString()); }); // um aviso antigo não fica no idioma de antes
    recordTimer_.setInterval(50);
    connect(&recordTimer_, &QTimer::timeout, this, [this] {
        emit recordingChanged();
        if (recording_ && backend_.input && backend_.input->recordedUs() >= MediaAsset::kMaxDurationUs) {
            stopRecording();
            setStatus(tr("A gravação chegou ao limite de %1 minutos.").arg(MediaAsset::kMaxDurationUs / 60'000'000));
        }
    });
    previewTimer_.setInterval(50);
    connect(&previewTimer_, &QTimer::timeout, this, [this] {
        if (!previewing_ || !backend_.output || !backend_.output->running()
            || backend_.output->playedUs() >= previewLengthUs_ + backend_.output->latencyUs())
            stopPreview();
    });
    connect(editor_, &EditorController::sessionChanged, this, &AudioController::onSessionChanged);
    connect(editor_, &EditorController::playingChanged, this, [this] { onPlayingChanged(editor_->isPlaying()); });
    onSessionChanged();
}

AudioController::~AudioController()
{
    cancelJobs();
    if (backend_.input && backend_.input->running())
        backend_.input->stop();
    stopOutput();
}

AnimationDocument* AudioController::doc() const
{
    return editor_->document();
}

const AudioArrangement& AudioController::arrangement() const
{
    return doc()->audio();
}

const MediaAsset* AudioController::assetById(const QString& id) const
{
    return doc()->asset(id);
}

void AudioController::reindexClips()
{
    clipRow_.clear();
    const QList<AudioClip>& clips = arrangement().clips;
    clipRow_.reserve(clips.size());
    for (int i = 0; i < clips.size(); ++i)
        clipRow_.insert(clips[i].id, i);
}

void AudioController::setStatus(const QString& text)
{
    if (text == status_)
        return;
    status_ = text;
    emit statusChanged();
}

// ------------------------------------------------------------------------------------------------ consultas
const AudioClip* AudioController::clipById(quint64 id) const
{
    const QList<AudioClip>& clips = arrangement().clips;
    const auto it = clipRow_.constFind(id);
    if (it != clipRow_.cend() && it.value() < clips.size() && clips[it.value()].id == id)
        return &clips[it.value()];
    for (const AudioClip& c : clips) // índice desatualizado (outro receptor do sinal chegou antes): procura
        if (c.id == id)
            return &c;
    return nullptr;
}

const AudioLane* AudioController::laneById(quint64 id) const
{
    for (const AudioLane& l : arrangement().lanes)
        if (l.id == id)
            return &l;
    return nullptr;
}

int AudioController::laneIndex(quint64 laneId) const
{
    const QList<AudioLane>& lanes = arrangement().lanes;
    for (int i = 0; i < lanes.size(); ++i)
        if (lanes[i].id == laneId)
            return i;
    return -1;
}

const AudioClip* AudioController::current() const
{
    if (const AudioClip* c = clipById(currentClip_))
        return c;
    return arrangement().clips.isEmpty() ? nullptr : &arrangement().clips.first();
}

const MediaAsset* AudioController::assetOf(const AudioClip& clip) const
{
    return doc()->asset(clip.assetId);
}


qint64 AudioController::currentClipId() const
{
    const AudioClip* c = current();
    return c ? qint64(c->id) : 0;
}

qint64 AudioController::currentLaneId() const
{
    if (laneById(currentLane_))
        return qint64(currentLane_);
    if (const AudioClip* c = current())
        return qint64(c->laneId);
    return arrangement().lanes.isEmpty() ? 0 : qint64(arrangement().lanes.first().id);
}

void AudioController::setCurrentLane(qint64 id)
{
    if (!laneById(quint64(id)) || quint64(id) == currentLane_)
        return;
    currentLane_ = quint64(id);
    emit selectionChanged();
}

bool AudioController::hasAudio() const
{
    return !arrangement().clips.isEmpty();
}

QString AudioController::name() const
{
    const AudioClip* c = current();
    if (!c)
        return {};
    if (!c->name.isEmpty())
        return c->name;
    const MediaAsset* a = assetOf(*c);
    return a ? a->name : QString();
}

QString AudioController::formatLabel() const
{
    const AudioClip* c = current();
    const MediaAsset* a = c ? assetOf(*c) : nullptr;
    return a ? labelOf(a->format) : QString();
}

double AudioController::duration() const
{
    const AudioClip* c = current();
    const MediaAsset* a = c ? assetOf(*c) : nullptr;
    return a ? toSec(a->durationUs) : 0.0;
}

double AudioController::trimStart() const
{
    const AudioClip* c = current();
    return c ? toSec(c->trimStartUs) : 0.0;
}

double AudioController::trimEnd() const
{
    const AudioClip* c = current();
    return c ? toSec(c->trimEndUs) : 0.0;
}

int AudioController::startFrameNumber() const
{
    const AudioClip* c = current();
    return c ? c->startFrame + 1 : 1;
}

double AudioController::startTime() const
{
    return hasAudio() ? toSec(window().startUs) : 0.0;
}

double AudioController::volume() const
{
    const AudioClip* c = current();
    return c ? double(c->gain) : 1.0;
}

QByteArray AudioController::peaks() const
{
    const AudioClip* c = current();
    const MediaAsset* a = c ? assetOf(*c) : nullptr;
    return a ? a->peaks : QByteArray();
}

double AudioController::animationDuration() const
{
    return toSec(frameUs(doc()->frameCount()));
}

double AudioController::framesPerSecond() const
{
    return doc()->framesPerSecond();
}

double AudioController::contentDuration() const
{
    qint64 end = frameUs(doc()->frameCount());
    for (const AudioClip& c : arrangement().clips)
        end = std::max(end, clipStartUs(c) + c.lengthUs());
    return toSec(end);
}

bool AudioController::decoded() const
{
    const AudioClip* c = current();
    return c && pcms_.contains(c->assetId);
}

const media::PcmAudio* AudioController::pcm() const
{
    const AudioClip* c = current();
    return c ? pcms_.value(c->assetId).get() : nullptr;
}

double AudioController::playhead() const
{
    return toSec(frameUs(doc()->currentIndex()));
}

QString AudioController::playbackNote() const
{
    if (canPlay())
        return QString();
    return backend_.output ? backend_.output->unavailableReason() : tr("sem saída de som");
}

double AudioController::recordSeconds() const
{
    return backend_.input && recording_ ? toSec(backend_.input->recordedUs()) : 0.0;
}

double AudioController::recordLevel() const
{
    return backend_.input && recording_ ? double(backend_.input->level()) : 0.0;
}

QString AudioController::formatsLabel() const
{
    // MP3, MP2, WAV, AIFF e CAF (PCM) são do próprio FlipPad (toda plataforma); os outros só onde há decodificador
    // (FFmpeg no computador, o do sistema no celular)
    return backend_.decoder && backend_.decoder->available() ? QStringLiteral("MP3, MP2, WAV, AIFF, CAF, FLAC, AAC, M4A, AC3")
                                                             : QStringLiteral("MP3, MP2, WAV, AIFF, CAF");
}

QVariantMap AudioController::clipInfo(qint64 id) const
{
    const AudioClip* c = clipById(quint64(id));
    if (!c)
        return {};
    const MediaAsset* a = assetOf(*c);
    const AudioLane* l = laneById(c->laneId);
    const qint64 start = clipStartUs(*c);
    return {{QStringLiteral("id"), qint64(c->id)},
            {QStringLiteral("laneId"), qint64(c->laneId)},
            {QStringLiteral("laneName"), l ? l->name : QString()},
            {QStringLiteral("name"), c->name.isEmpty() && a ? a->name : c->name},
            {QStringLiteral("assetName"), a ? a->name : QString()},
            {QStringLiteral("format"), a ? labelOf(a->format) : QString()},
            {QStringLiteral("bytes"), a ? qint64(a->data.size()) : qint64(0)},
            {QStringLiteral("sourceDuration"), a ? toSec(a->durationUs) : 0.0},
            {QStringLiteral("peaks"), a ? a->peaks : QByteArray()},
            {QStringLiteral("start"), toSec(start)},
            {QStringLiteral("end"), toSec(start + c->lengthUs())},
            {QStringLiteral("length"), toSec(c->lengthUs())},
            {QStringLiteral("startFrame"), c->startFrame + 1},
            {QStringLiteral("offsetMs"), double(c->offsetUs) / 1000.0},
            {QStringLiteral("trimStart"), toSec(c->trimStartUs)},
            {QStringLiteral("trimEnd"), toSec(c->trimEndUs)},
            {QStringLiteral("gain"), double(c->gain)},
            {QStringLiteral("fadeIn"), toSec(c->fadeInUs)},
            {QStringLiteral("fadeOut"), toSec(c->fadeOutUs)},
            {QStringLiteral("keys"), keysToVariant(*c)},
            {QStringLiteral("groupId"), qint64(c->groupId)},
            {QStringLiteral("locked"), l && l->locked},
            {QStringLiteral("decoded"), pcms_.contains(c->assetId)},
            {QStringLiteral("sampleRate"), pcms_.contains(c->assetId) ? pcms_.value(c->assetId)->sampleRate : 0},
            {QStringLiteral("channels"), pcms_.contains(c->assetId) ? pcms_.value(c->assetId)->channels : 0}};
}

QVariantMap AudioController::laneInfo(qint64 id) const
{
    const AudioLane* l = laneById(quint64(id));
    if (!l)
        return {};
    int clips = 0;
    for (const AudioClip& c : arrangement().clips)
        clips += c.laneId == l->id;
    return {{QStringLiteral("id"), qint64(l->id)},       {QStringLiteral("name"), l->name},
            {QStringLiteral("volume"), double(l->volume)}, {QStringLiteral("muted"), l->muted},
            {QStringLiteral("solo"), l->solo},           {QStringLiteral("locked"), l->locked},
            {QStringLiteral("visible"), l->visible},     {QStringLiteral("group"), l->group},
            {QStringLiteral("audible"), laneAudible(arrangement(), *l)}, {QStringLiteral("clipCount"), clips},
            {QStringLiteral("index"), laneIndex(l->id)}};
}

// ------------------------------------------------------------------------------------------------ tempo
QList<int> AudioController::holds() const
{
    QList<int> h;
    const AnimationDocument* d = doc();
    h.reserve(d->frameCount());
    for (int i = 0; i < d->frameCount(); ++i)
        h.append(d->frameAt(i).holdCount());
    return h;
}

const std::vector<qint64>& AudioController::ticks() const
{
    const AnimationDocument* d = doc();
    if (!ticksValid_ || ticks_.size() != size_t(d->frameCount()) + 1) {
        ticks_.assign(size_t(d->frameCount()) + 1, 0);
        for (int i = 0; i < d->frameCount(); ++i)
            ticks_[size_t(i) + 1] = ticks_[size_t(i)] + d->frameAt(i).holdCount();
        ticksValid_ = true;
    }
    return ticks_;
}

qint64 AudioController::frameUs(int index) const
{
    // o mesmo cálculo de media::frameStartUs (soma das exposições / FPS), sem refazer a soma a cada consulta
    const std::vector<qint64>& t = ticks();
    const int n = int(t.size()) - 1;
    const qint64 tick = index <= 0 ? 0 : index <= n ? t[size_t(index)] : t[size_t(n)] + (index - n);
    return tick * 1'000'000 / std::max(1, doc()->framesPerSecond());
}

qint64 AudioController::clipStartUs(const AudioClip& clip) const
{
    return frameUs(std::min(clip.startFrame, doc()->frameCount())) + clip.offsetUs;
}

int AudioController::frameAtUs(qint64 us) const
{
    // o último quadro que começa até `us`, pelo MESMO cálculo do início dos quadros (frameUs): ida e volta exatas
    // (o início do quadro 1 a 12 fps é 83333 µs, e 83333 µs cai no quadro 1, não no 0)
    int lo = 0, hi = std::max(0, doc()->frameCount() - 1);
    while (lo < hi) {
        const int mid = (lo + hi + 1) / 2;
        if (frameUs(mid) <= us)
            lo = mid;
        else
            hi = mid - 1;
    }
    return lo;
}

int AudioController::frameAtTime(double seconds) const
{
    return frameAtUs(std::max<qint64>(0, toUs(seconds)));
}

double AudioController::timeOfFrame(int index) const
{
    return toSec(frameUs(std::clamp(index, 0, doc()->frameCount())));
}

void AudioController::seekToTime(double seconds)
{
    editor_->selectFrame(frameAtTime(seconds));
}

media::AudioWindow AudioController::window() const
{
    const AudioClip* c = current();
    if (!c)
        return {};
    return media::AudioWindow{clipStartUs(*c), c->trimStartUs, c->lengthUs()};
}

qint64 AudioController::heardUs() const
{
    return startedAtUs_ + (playingAudio() ? backend_.output->playedUs() : 0);
}

void AudioController::placeAt(AudioClip& clip, qint64 startUs) const
{
    startUs = std::max<qint64>(0, startUs);
    const int frame = frameAtUs(startUs);
    clip.startFrame = frame;
    clip.offsetUs = std::min(AudioClip::kMaxOffsetUs, startUs - frameUs(frame));
}

// ------------------------------------------------------------------------------------------------ sessão e documento
void AudioController::onSessionChanged()
{
    stopOutput();
    cancelJobs();
    ticksValid_ = false;
    for (const auto& c : sessionConnections_)
        disconnect(c);
    sessionConnections_.clear();
    AnimationDocument* d = doc();
    sessionConnections_ << connect(d, &AnimationDocument::audioChanged, this, &AudioController::onAudioChanged);
    sessionConnections_ << connect(d, &AnimationDocument::assetsChanged, this, [this] {
        clipsModel_.refreshRoles({AudioClipsModel::PeaksRole}); // a forma de onda do áudio de um vídeo chegou
        emit audioChanged();
    });
    sessionConnections_ << connect(d, &AnimationDocument::currentFrameChanged, this, [this] {
        onFrameChanged();
        emit playheadChanged();
    });
    sessionConnections_ << connect(d, &AnimationDocument::frameInserted, this, &AudioController::onTimingChanged);
    sessionConnections_ << connect(d, &AnimationDocument::frameRemoved, this, &AudioController::onTimingChanged);
    sessionConnections_ << connect(d, &AnimationDocument::frameMoved, this, &AudioController::onTimingChanged);
    sessionConnections_ << connect(d, &AnimationDocument::frameHoldChanged, this, &AudioController::onTimingChanged);
    sessionConnections_ << connect(d, &AnimationDocument::framesPerSecondChanged, this, &AudioController::onTimingChanged);
    // Outro projeto: as decodificações continuam valendo (o id é o conteúdo), mas a seleção e os avisos não.
    undecodable_.clear();
    selection_.clear();
    currentClip_ = 0;
    currentLane_ = 0;
    emit selectionChanged();
    onAudioChanged();
    emit timingChanged();
    emit playheadChanged();
}

QString AudioController::timeText(double seconds) const
{
    const double s = std::isfinite(seconds) ? std::max(0.0, seconds) : 0.0;
    const int minutes = int(s / 60.0);
    const double rest = s - 60.0 * minutes;
    return QStringLiteral("%1:%2").arg(minutes).arg(rest, 5, 'f', 2, QLatin1Char('0'));
}

void AudioController::onAudioChanged()
{
    ++revision_;
    reindexClips();
    pruneSelection();
    requestDecodes();
    rebuildVoices();
    syncModels();
    emit audioChanged();
    emit decodedChanged();
}

void AudioController::onTimingChanged()
{
    ++revision_;
    ticksValid_ = false;
    rebuildVoices(); // o início de cada clipe depende das exposições e do FPS
    clipsModel_.refreshRoles({AudioClipsModel::StartRole});
    emit timingChanged();
    emit audioChanged();
    emit playheadChanged();
}

void AudioController::syncModels()
{
    lanesModel_.sync();
    clipsModel_.sync();
}

void AudioController::rebuildVoices()
{
    mixer_.setVoices(media::voicesFor(arrangement(), holds(), doc()->framesPerSecond(),
                                      [this](const QString& id) { return pcms_.value(id); }));
}

// ------------------------------------------------------------------------------------------------ decodificação
AudioDecoder* AudioController::decoderFor(bool background) const
{
    if (background)
        return ownDecoder_.get();
    return backend_.decoder && backend_.decoder->available() ? backend_.decoder.get() : nullptr;
}

qint64 AudioController::decodedSamplesInUse() const
{
    qint64 total = 0;
    for (auto it = pcms_.cbegin(); it != pcms_.cend(); ++it)
        if (!spare_.contains(it.key()))
            total += qint64(it.value()->samples.size());
    return total;
}

void AudioController::keepPcm(const QString& assetId, std::shared_ptr<const media::PcmAudio> pcm)
{
    pcms_.insert(assetId, std::move(pcm));
    spare_.removeAll(assetId);
}

void AudioController::trimSpare()
{
    qint64 spare = 0;
    for (const QString& id : spare_)
        spare += qint64(pcms_.value(id) ? pcms_.value(id)->samples.size() : 0);
    while (!spare_.isEmpty() && spare > kSpareSamples) { // o mais antigo sai primeiro
        const QString id = spare_.takeFirst();
        spare -= qint64(pcms_.value(id) ? pcms_.value(id)->samples.size() : 0);
        pcms_.remove(id);
    }
}

void AudioController::requestDecodes()
{
    QSet<QString> used;
    for (const AudioClip& c : arrangement().clips)
        used.insert(c.assetId);
    for (auto it = pcms_.cbegin(); it != pcms_.cend(); ++it)
        if (!used.contains(it.key()) && !spare_.contains(it.key()))
            spare_.append(it.key()); // saiu do projeto: fica de reserva (desfazer não decodifica de novo)
    for (const QString& id : used)
        spare_.removeAll(id);
    trimSpare();
    // pedidos de ativos que saíram do projeto: descartados (as importações ficam)
    jobs_.erase(std::remove_if(jobs_.begin(), jobs_.end(),
                               [&](const DecodeJob& j) { return !j.assetId.isEmpty() && !used.contains(j.assetId); }),
                jobs_.end());
    for (const QString& id : used) {
        if (pcms_.contains(id) || undecodable_.contains(id) || id == inFlight_
            || std::any_of(jobs_.cbegin(), jobs_.cend(), [&](const DecodeJob& j) { return j.assetId == id; }))
            continue;
        const MediaAsset* a = doc()->asset(id);
        if (!a)
            continue;
        const media::AudioFormatInfo info = media::identifyAudioData(a->data);
        if (info.ownDecoder && !backgroundFormat(info.format)) { // WAV, AIFF, CAF: na hora
            QString error;
            auto pcm = media::decodeOwn(info.format, a->data, MediaAsset::kMaxDurationUs, &error);
            if (!pcm) {
                undecodable_.insert(id);
                setStatus(tr("O áudio \"%1\" do projeto não pôde ser lido: %2").arg(a->name, error));
                continue;
            }
            keepPcm(id, std::make_shared<const media::PcmAudio>(std::move(*pcm)));
            continue;
        }
        const bool background = info.ownDecoder;
        if (!decoderFor(background)) {
            undecodable_.insert(id);
            setStatus(tr("%1 não pode ser decodificado neste aparelho: o áudio continua guardado no projeto, mas não toca aqui.")
                          .arg(labelOf(a->format)));
            continue;
        }
        DecodeJob job;
        job.assetId = id;
        job.data = a->data;
        job.format = info.format.isEmpty() ? a->format : info.format;
        job.background = background;
        jobs_.append(job);
    }
    pump();
}

void AudioController::pump()
{
    if (busy_ || jobs_.isEmpty()) {
        emit decodedChanged();
        return;
    }
    const DecodeJob job = jobs_.takeFirst();
    AudioDecoder* decoder = decoderFor(job.background);
    if (!decoder) {
        finishJob(job, std::nullopt, tr("sem decodificador para %1").arg(labelOf(job.format)));
        pump();
        return;
    }
    busy_ = true;
    inFlight_ = job.assetId;
    const quint64 generation = ++jobGeneration_;
    emit decodedChanged();
    // `done` pode ser chamado já aqui dentro (decodificador indisponível): nada depois desta chamada usa o estado.
    decoder->decode(job.data, job.format, MediaAsset::kMaxDurationUs,
                    [this, generation, job](std::optional<media::PcmAudio> pcm, QString error) {
                        if (generation != jobGeneration_)
                            return; // cancelado (outro projeto)
                        busy_ = false;
                        inFlight_.clear();
                        finishJob(job, std::move(pcm), error);
                        pump();
                    });
}

void AudioController::finishJob(const DecodeJob& job, std::optional<media::PcmAudio> pcm, const QString& error)
{
    if (!job.assetId.isEmpty()) { // um áudio do projeto
        const MediaAsset* a = doc()->asset(job.assetId);
        const QString name = a ? a->name : job.assetId;
        if (!pcm || pcm->isEmpty()) {
            undecodable_.insert(job.assetId);
            setStatus(tr("O áudio \"%1\" não pôde ser decodificado: %2").arg(name, error));
        } else if (decodedSamplesInUse() + qint64(pcm->samples.size()) > kMaxDecodedSamples) {
            undecodable_.insert(job.assetId);
            setStatus(tr("Áudio demais para tocar junto neste aparelho: \"%1\" fica no projeto, mas em silêncio.").arg(name));
        } else {
            if (const MediaAsset* asset = doc()->asset(job.assetId); asset && asset->peaks.isEmpty())
                doc()->setAssetPeaks(job.assetId, media::computePeaks(*pcm, MediaAsset::kPeakIntervalUs)); // áudio de vídeo
            keepPcm(job.assetId, std::make_shared<const media::PcmAudio>(std::move(*pcm)));
            rebuildVoices();
            clipsModel_.refreshRoles({AudioClipsModel::DecodedRole});
            if (editor_->isPlaying() && !playingAudio())
                onPlayingChanged(true);
        }
        emit decodedChanged();
        return;
    }
    // uma importação
    if (!pcm || pcm->isEmpty()) {
        setStatus(tr("\"%1\" não foi importado: %2").arg(job.name, error.isEmpty() ? tr("nenhuma amostra") : error));
        emit decodedChanged();
        return;
    }
    const MediaAsset asset = assetFromPcm(*pcm, job.data, job.format, job.name);
    QString why;
    if (!validateAsset(asset, &why) || !editor_->prepareForEdit()) {
        setStatus(tr("\"%1\" não foi importado: %2").arg(job.name, why.isEmpty() ? tr("o editor está ocupado") : why));
        emit decodedChanged();
        return;
    }
    const QString id = doc()->addAsset(asset);
    keepPcm(id, std::make_shared<const media::PcmAudio>(std::move(*pcm)));
    const int frame = std::clamp(job.frame, 0, std::max(0, doc()->frameCount() - 1));
    if (placeNewClip(*doc()->asset(id), frame, job.offsetUs, job.laneId, job.text))
        setStatus(tr("Áudio \"%1\" importado (%2 s).").arg(job.name).arg(localNumber(toSec(asset.durationUs), 1)));
    emit decodedChanged();
}

void AudioController::cancelJobs()
{
    const bool importing = std::any_of(jobs_.cbegin(), jobs_.cend(), [](const DecodeJob& j) { return j.assetId.isEmpty(); })
                           || (busy_ && inFlight_.isEmpty());
    ++jobGeneration_; // um resultado que ainda chegue é descartado
    busy_ = false;
    inFlight_.clear();
    jobs_.clear();
    ownDecoder_->cancel();
    if (backend_.decoder)
        backend_.decoder->cancel();
    if (importing)
        setStatus(QString());
    emit decodedChanged();
}

bool AudioController::waitDecoded(int timeoutMs)
{
    QElapsedTimer t;
    t.start();
    while (decoding() && t.elapsed() < timeoutMs)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return !decoding();
}

// ------------------------------------------------------------------------------------------------ seleção
void AudioController::setSelection(QList<quint64> ids, quint64 primary)
{
    // um clipe agrupado leva o grupo junto
    QSet<quint64> groups;
    for (quint64 id : ids)
        if (const AudioClip* c = clipById(id); c && c->groupId)
            groups.insert(c->groupId);
    for (const AudioClip& c : arrangement().clips)
        if (c.groupId && groups.contains(c.groupId) && !ids.contains(c.id))
            ids.append(c.id);
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    const quint64 lane = clipById(primary) ? clipById(primary)->laneId : currentLane_;
    if (ids == selection_ && primary == currentClip_ && lane == currentLane_)
        return;
    selection_ = ids;
    currentClip_ = primary;
    currentLane_ = lane;
    clipsModel_.refreshRoles({AudioClipsModel::SelectedRole});
    emit selectionChanged();
    emit audioChanged(); // o "clipe atual" mudou
}

void AudioController::pruneSelection()
{
    const qsizetype before = selection_.size();
    selection_.erase(std::remove_if(selection_.begin(), selection_.end(), [this](quint64 id) { return !clipById(id); }),
                     selection_.end());
    bool changed = selection_.size() != before;
    if (currentClip_ && !clipById(currentClip_)) {
        currentClip_ = selection_.isEmpty() ? 0 : selection_.last();
        changed = true;
    }
    if (currentLane_ && !laneById(currentLane_)) {
        currentLane_ = 0;
        changed = true;
    }
    if (changed)
        emit selectionChanged();
}

void AudioController::selectClip(qint64 id, bool additive)
{
    const AudioClip* c = clipById(quint64(id));
    if (!c)
        return;
    if (!additive) {
        setSelection({c->id}, c->id);
        return;
    }
    QList<quint64> ids = selection_;
    if (ids.contains(c->id)) {
        const quint64 group = c->groupId;
        ids.erase(std::remove_if(ids.begin(), ids.end(),
                                 [&](quint64 other) {
                                     const AudioClip* o = clipById(other);
                                     return other == c->id || (group && o && o->groupId == group);
                                 }),
                  ids.end());
        selection_ = ids;
        currentClip_ = ids.isEmpty() ? 0 : ids.last();
        clipsModel_.refreshRoles({AudioClipsModel::SelectedRole});
        emit selectionChanged();
        emit audioChanged();
        return;
    }
    ids.append(c->id);
    setSelection(ids, c->id);
}

void AudioController::selectAllClips()
{
    QList<quint64> ids;
    for (const AudioClip& c : arrangement().clips)
        ids.append(c.id);
    setSelection(ids, currentClip_ && clipById(currentClip_) ? currentClip_ : (ids.isEmpty() ? 0 : ids.first()));
}

void AudioController::clearSelection()
{
    if (selection_.isEmpty())
        return;
    selection_.clear();
    clipsModel_.refreshRoles({AudioClipsModel::SelectedRole});
    emit selectionChanged();
}

QList<quint64> AudioController::targetClips() const
{
    if (!selection_.isEmpty())
        return selection_;
    if (const AudioClip* c = current())
        return {c->id};
    return {};
}

bool AudioController::laneLocked(quint64 laneId) const
{
    const AudioLane* l = laneById(laneId);
    return l && l->locked;
}

bool AudioController::refuseLocked(const QList<quint64>& clips)
{
    for (quint64 id : clips) {
        const AudioClip* c = clipById(id);
        if (c && laneLocked(c->laneId)) {
            setStatus(tr("A faixa \"%1\" está bloqueada.").arg(laneById(c->laneId)->name));
            return true;
        }
    }
    return false;
}

// ------------------------------------------------------------------------------------------------ editar (base)
bool AudioController::push(AudioArrangement after, const QString& text, int mergeId)
{
    if (editor_->isBusy() || recording_)
        return false;
    if (after == arrangement())
        return true;
    QString why;
    if (!validateArrangement(after, doc()->assets(), &why)) {
        setStatus(tr("Edição de áudio recusada: %1").arg(why));
        return false;
    }
    editor_->undoStack()->push(std::make_unique<SetAudioCommand>(doc(), arrangement(), std::move(after), text, mergeId));
    return true;
}

int AudioController::dragMerge(bool dragging)
{
    if (!dragging)
        return 0;
    if (dragMergeId_ == 0)
        dragMergeId_ = ++dragCounter_;
    return dragMergeId_;
}

void AudioController::endDrag()
{
    dragMergeId_ = 0;
}

quint64 AudioController::freeLaneFor(AudioArrangement& arr, qint64 startUs, qint64 lengthUs, quint64 preferred, bool* created)
{
    *created = false;
    const auto freeIn = [&](quint64 laneId) {
        for (const AudioClip& c : arr.clips) {
            if (c.laneId != laneId)
                continue;
            const qint64 s = clipStartUs(c), e = s + c.lengthUs();
            if (s < startUs + lengthUs && startUs < e)
                return false;
        }
        return true;
    };
    const auto lane = [&](quint64 id) -> const AudioLane* {
        for (const AudioLane& l : arr.lanes)
            if (l.id == id)
                return &l;
        return nullptr;
    };
    if (const AudioLane* p = lane(preferred); p && !p->locked && freeIn(p->id))
        return p->id;
    for (const AudioLane& l : arr.lanes)
        if (!l.locked && freeIn(l.id))
            return l.id;
    if (arr.lanes.size() < AudioLane::kMaxLanes) {
        AudioLane l;
        l.id = doc()->allocateAudioId();
        int n = int(arr.lanes.size()) + 1;
        const auto taken = [&](const QString& name) {
            return std::any_of(arr.lanes.cbegin(), arr.lanes.cend(), [&](const AudioLane& o) { return o.name == name; });
        };
        while (taken(tr("Áudio %1").arg(n)))
            ++n;
        l.name = tr("Áudio %1").arg(n);
        arr.lanes.append(l);
        *created = true;
        return l.id;
    }
    if (const AudioLane* p = lane(preferred); p && !p->locked)
        return p->id; // todas ocupadas: sobrepõe (as duas tocam juntas)
    for (const AudioLane& l : arr.lanes)
        if (!l.locked)
            return l.id;
    return 0; // todas bloqueadas
}

bool AudioController::placeNewClip(const MediaAsset& asset, int frame, qint64 offsetUs, quint64 laneHint, const QString& text,
                                   const QString& clipName)
{
    AudioArrangement arr = arrangement();
    frame = std::clamp(frame, 0, std::max(0, doc()->frameCount() - 1));
    const qint64 start = frameUs(frame) + offsetUs;
    bool created = false;
    const quint64 lane = freeLaneFor(arr, start, asset.durationUs, laneHint ? laneHint : quint64(currentLaneId()), &created);
    if (!lane) {
        setStatus(tr("Todas as faixas de áudio estão bloqueadas."));
        return false;
    }
    AudioClip c;
    c.id = doc()->allocateAudioId();
    c.laneId = lane;
    c.assetId = asset.id;
    c.name = clipName.left(AudioClip::kMaxNameLength);
    c.startFrame = frame;
    c.offsetUs = std::clamp(offsetUs, -AudioClip::kMaxOffsetUs, AudioClip::kMaxOffsetUs);
    c.trimStartUs = 0;
    c.trimEndUs = asset.durationUs;
    arr.clips.append(c);
    if (!push(arr, text))
        return false;
    setSelection({c.id}, c.id);
    return true;
}

// ------------------------------------------------------------------------------------------------ importar
bool AudioController::importAudio(const QString& pathOrUrl)
{
    return importFile(pathOrUrl, doc()->currentIndex(), 0, -1);
}

bool AudioController::importAudioAt(const QString& pathOrUrl, qint64 laneId, double seconds)
{
    const qint64 us = std::max<qint64>(0, toUs(seconds));
    const int frame = frameAtUs(us);
    return importFile(pathOrUrl, frame, us - frameUs(frame), laneId);
}

bool AudioController::importFile(const QString& pathOrUrl, int frame, qint64 offsetUs, qint64 laneId)
{
    if (recording_) {
        setStatus(tr("Espere a gravação terminar."));
        return false;
    }
    const QString path = localPath(pathOrUrl);
    const QString fileName = QFileInfo(path).fileName();
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        setStatus(tr("Não foi possível abrir \"%1\": %2").arg(fileName, f.errorString()));
        return false;
    }
    if (f.size() > MediaAsset::kMaxAudioBytes) {
        setStatus(tr("\"%1\" é grande demais (o máximo é %2 MB).").arg(fileName).arg(MediaAsset::kMaxAudioBytes / (1024 * 1024)));
        return false;
    }
    const QByteArray data = f.readAll();
    const media::AudioFormatInfo info = media::identifyAudioData(data);
    if (info.format.isEmpty()) {
        setStatus(tr("\"%1\" não foi importado: %2")
                      .arg(fileName, info.error.isEmpty() ? tr("não é um arquivo de áudio suportado (%1)").arg(formatsLabel()) : info.error));
        return false;
    }
    return importAudioData(data, QFileInfo(path).completeBaseName(), frame, laneId, offsetUs);
}

bool AudioController::importAudioData(const QByteArray& data, const QString& name, int frame, qint64 laneId, qint64 offsetUs)
{
    if (recording_) {
        setStatus(tr("Espere a gravação terminar."));
        return false;
    }
    if (data.isEmpty() || data.size() > MediaAsset::kMaxAudioBytes) {
        setStatus(tr("\"%1\" não foi importado: tamanho fora do limite.").arg(name));
        return false;
    }
    const media::AudioFormatInfo info = media::identifyAudioData(data);
    if (info.format.isEmpty()) {
        setStatus(tr("\"%1\" não foi importado: %2").arg(name, info.error.isEmpty() ? tr("não é áudio") : info.error));
        return false;
    }
    if (frame < 0)
        frame = doc()->currentIndex();
    const quint64 lane = laneId < 0 ? quint64(currentLaneId()) : quint64(laneId);
    const QString text = later("Importar áudio");
    // o mesmo arquivo já está no projeto: entra na hora (mesma decodificação, nada duplicado no arquivo)
    if (const MediaAsset* existing = doc()->asset(mediaAssetId(data))) {
        if (!editor_->prepareForEdit())
            return false;
        if (!placeNewClip(*existing, frame, offsetUs, lane, text))
            return false;
        setStatus(tr("Áudio \"%1\" importado (%2 s).").arg(existing->name).arg(localNumber(toSec(existing->durationUs), 1)));
        return true;
    }
    if (info.ownDecoder && !backgroundFormat(info.format)) { // WAV, AIFF, CAF: na hora
        QString error;
        auto pcm = media::decodeOwn(info.format, data, MediaAsset::kMaxDurationUs, &error);
        if (!pcm || pcm->isEmpty()) {
            setStatus(tr("\"%1\" não foi importado: %2").arg(name, error));
            return false;
        }
        const MediaAsset asset = assetFromPcm(*pcm, data, info.format, name);
        QString why;
        if (!validateAsset(asset, &why)) {
            setStatus(tr("\"%1\" não foi importado: %2").arg(name, why));
            return false;
        }
        if (!editor_->prepareForEdit())
            return false;
        const QString id = doc()->addAsset(asset);
        keepPcm(id, std::make_shared<const media::PcmAudio>(std::move(*pcm)));
        if (!placeNewClip(*doc()->asset(id), frame, offsetUs, lane, text))
            return false;
        setStatus(tr("Áudio \"%1\" importado (%2 s).").arg(name).arg(localNumber(toSec(asset.durationUs), 1)));
        return true;
    }
    const bool background = info.ownDecoder; // MP3/MP2: próprio, em segundo plano; os outros: o da plataforma
    if (!decoderFor(background)) {
        setStatus(tr("%1 não pode ser decodificado neste aparelho. Use MP3, WAV, AIFF ou CAF.").arg(info.label));
        return false;
    }
    DecodeJob job;
    job.data = data;
    job.format = info.format;
    job.background = background;
    job.name = name;
    job.frame = frame;
    job.offsetUs = offsetUs;
    job.laneId = lane;
    job.text = text;
    jobs_.append(job);
    setStatus(tr("Lendo \"%1\"…").arg(name));
    pump();
    return true;
}

// ------------------------------------------------------------------------------------------------ clipe atual (painel simples)
bool AudioController::removeAudio()
{
    if (!hasAudio() || recording_ || !editor_->prepareForEdit())
        return false;
    const bool ok = deleteSelection();
    if (ok)
        setStatus(QString());
    return ok;
}

void AudioController::setTrim(double startSeconds, double endSeconds, bool dragging)
{
    const AudioClip* c = current();
    const MediaAsset* a = c ? assetOf(*c) : nullptr;
    if (!a || !std::isfinite(startSeconds) || !std::isfinite(endSeconds) || refuseLocked({c->id}))
        return;
    qint64 s = std::clamp<qint64>(toUs(startSeconds), 0, a->durationUs);
    qint64 e = std::clamp<qint64>(toUs(endSeconds), 0, a->durationUs);
    const qint64 minimum = std::min(AudioClip::kMinLengthUs, a->durationUs);
    if (e <= s + minimum) { // mantém o trecho mínimo, sem inverter
        if (std::abs(startSeconds - trimStart()) > 1e-9)
            s = std::max<qint64>(0, e - minimum);
        else
            e = std::min(a->durationUs, s + minimum);
    }
    AudioArrangement arr = arrangement();
    for (AudioClip& clip : arr.clips)
        if (clip.id == c->id)
            clip = retrimmed(clip, s, e);
    push(arr, later("Início/fim do áudio"), dragMerge(dragging));
}

void AudioController::setStartFrame(int frameNumber)
{
    const AudioClip* c = current();
    if (!c || refuseLocked({c->id}))
        return;
    AudioArrangement arr = arrangement();
    for (AudioClip& clip : arr.clips) {
        if (clip.id == c->id) {
            clip.startFrame = std::clamp(frameNumber - 1, 0, std::max(0, doc()->frameCount() - 1));
            clip.offsetUs = 0;
        }
    }
    push(arr, later("Quadro inicial do áudio"));
}

void AudioController::setVolume(double volume, bool dragging)
{
    const AudioClip* c = current();
    if (c)
        setClipGain(qint64(c->id), volume, dragging);
}

// ------------------------------------------------------------------------------------------------ clipes
bool AudioController::moveSelection(double deltaSeconds, int laneDelta, bool snap)
{
    QList<quint64> ids = targetClips();
    if (ids.isEmpty() || !std::isfinite(deltaSeconds))
        return false;
    QSet<quint64> groups; // o grupo inteiro anda junto
    for (quint64 id : ids)
        if (const AudioClip* c = clipById(id); c && c->groupId)
            groups.insert(c->groupId);
    for (const AudioClip& c : arrangement().clips)
        if (c.groupId && groups.contains(c.groupId) && !ids.contains(c.id))
            ids.append(c.id);
    if (refuseLocked(ids))
        return false;
    qint64 delta = toUs(deltaSeconds);
    qint64 earliest = std::numeric_limits<qint64>::max();
    for (quint64 id : ids)
        earliest = std::min(earliest, clipStartUs(*clipById(id)));
    if (snap) { // o clipe atual (ou o primeiro) cai no início de um quadro
        const AudioClip* anchor = clipById(currentClip_) && ids.contains(currentClip_) ? clipById(currentClip_) : clipById(ids.first());
        const qint64 target = std::max<qint64>(0, clipStartUs(*anchor) + delta);
        const int frame = frameAtUs(target);
        const qint64 a = frameUs(frame), b = frameUs(std::min(frame + 1, doc()->frameCount()));
        const qint64 snapped = (target - a <= b - target || b <= a) ? a : b;
        delta = snapped - clipStartUs(*anchor);
    }
    delta = std::max(delta, -earliest); // nada começa antes da animação
    const int laneCount = int(arrangement().lanes.size());
    for (quint64 id : ids) {
        const int row = laneIndex(clipById(id)->laneId) + laneDelta;
        if (row < 0 || row >= laneCount) {
            laneDelta = 0; // fora das faixas: só move no tempo
            break;
        }
        if (arrangement().lanes[row].locked) {
            setStatus(tr("A faixa \"%1\" está bloqueada.").arg(arrangement().lanes[row].name));
            return false;
        }
    }
    if (delta == 0 && laneDelta == 0)
        return true;
    AudioArrangement arr = arrangement();
    for (AudioClip& c : arr.clips) {
        if (!ids.contains(c.id))
            continue;
        const qint64 start = clipStartUs(c) + delta;
        placeAt(c, start);
        if (laneDelta)
            c.laneId = arr.lanes[laneIndex(c.laneId) + laneDelta].id;
    }
    return push(arr, ids.size() == 1 ? later("Mover clipe de áudio") : later("Mover clipes de áudio"));
}

bool AudioController::setClipStart(qint64 id, double seconds)
{
    const AudioClip* c = clipById(quint64(id));
    if (!c || !std::isfinite(seconds) || refuseLocked({c->id}))
        return false;
    AudioArrangement arr = arrangement();
    for (AudioClip& clip : arr.clips)
        if (clip.id == c->id)
            placeAt(clip, toUs(seconds));
    return push(arr, later("Posição do clipe de áudio"));
}

bool AudioController::trimClip(qint64 id, bool leftEdge, double seconds, bool dragging)
{
    const AudioClip* c = clipById(quint64(id));
    const MediaAsset* a = c ? assetOf(*c) : nullptr;
    if (!a || !std::isfinite(seconds) || refuseLocked({c->id}))
        return false;
    const qint64 start = clipStartUs(*c);
    const qint64 at = toUs(seconds);
    const qint64 minimum = std::min(AudioClip::kMinLengthUs, a->durationUs);
    AudioArrangement arr = arrangement();
    for (AudioClip& clip : arr.clips) {
        if (clip.id != c->id)
            continue;
        if (leftEdge) {
            // o som fica no lugar: mover a borda d para a direita apara d do começo do arquivo
            qint64 d = at - start;
            d = std::max(d, -clip.trimStartUs);                    // não antes do começo do arquivo
            d = std::max(d, -start);                               // nem antes da animação
            d = std::min(d, clip.lengthUs() - minimum);            // mantém o trecho mínimo
            clip = retrimmed(clip, clip.trimStartUs + d, clip.trimEndUs);
            placeAt(clip, start + d);
        } else {
            const qint64 end = std::clamp(clip.trimStartUs + (at - start), clip.trimStartUs + minimum, a->durationUs);
            clip = retrimmed(clip, clip.trimStartUs, end);
        }
    }
    return push(arr, later("Aparar clipe de áudio"), dragMerge(dragging));
}

bool AudioController::splitClipAt(qint64 id, double seconds)
{
    const AudioClip* c = clipById(quint64(id));
    if (!c || refuseLocked({c->id}))
        return false;
    const qint64 start = clipStartUs(*c);
    const qint64 cut = toUs(seconds) - start;
    if (cut < AudioClip::kMinLengthUs || c->lengthUs() - cut < AudioClip::kMinLengthUs) {
        setStatus(tr("A divisão precisa deixar pelo menos %1 ms de cada lado.").arg(AudioClip::kMinLengthUs / 1000));
        return false;
    }
    AudioArrangement arr = arrangement();
    const qsizetype at = std::find_if(arr.clips.begin(), arr.clips.end(), [&](const AudioClip& o) { return o.id == c->id; })
                         - arr.clips.begin();
    AudioClip left = retrimmed(arr.clips[at], c->trimStartUs, c->trimStartUs + cut);
    left.fadeOutUs = 0;
    AudioClip right = retrimmed(arr.clips[at], c->trimStartUs + cut, c->trimEndUs);
    right.fadeInUs = 0;
    right.id = doc()->allocateAudioId();
    placeAt(right, start + cut);
    arr.clips[at] = left;
    arr.clips.insert(at + 1, right);
    if (!push(arr, later("Dividir clipe de áudio")))
        return false;
    setSelection({right.id}, right.id);
    return true;
}

bool AudioController::splitAtPlayhead()
{
    const qint64 at = frameUs(doc()->currentIndex());
    QList<quint64> candidates = selection_;
    if (candidates.isEmpty()) // sem seleção: todos sob a agulha, nas faixas desbloqueadas
        for (const AudioClip& c : arrangement().clips)
            if (!laneLocked(c.laneId))
                candidates.append(c.id);
    AudioArrangement arr = arrangement();
    QList<quint64> created;
    for (quint64 id : candidates) {
        const AudioClip* c = clipById(id);
        if (!c || laneLocked(c->laneId))
            continue;
        const qint64 start = clipStartUs(*c);
        const qint64 cut = at - start;
        if (cut < AudioClip::kMinLengthUs || c->lengthUs() - cut < AudioClip::kMinLengthUs)
            continue;
        const qsizetype i = std::find_if(arr.clips.begin(), arr.clips.end(), [&](const AudioClip& o) { return o.id == id; })
                            - arr.clips.begin();
        const AudioClip original = arr.clips[i];
        AudioClip left = retrimmed(original, original.trimStartUs, original.trimStartUs + cut);
        left.fadeOutUs = 0;
        AudioClip right = retrimmed(original, original.trimStartUs + cut, original.trimEndUs);
        right.fadeInUs = 0;
        right.id = doc()->allocateAudioId();
        placeAt(right, at);
        arr.clips[i] = left;
        arr.clips.insert(i + 1, right);
        created.append(right.id);
    }
    if (created.isEmpty()) {
        setStatus(tr("Nenhum clipe de áudio sob a agulha para dividir."));
        return false;
    }
    if (!push(arr, created.size() == 1 ? later("Dividir clipe de áudio") : later("Dividir clipes de áudio")))
        return false;
    setSelection(created, created.last());
    return true;
}

bool AudioController::duplicateSelection()
{
    const QList<quint64> ids = targetClips();
    if (ids.isEmpty() || refuseLocked(ids))
        return false;
    qint64 first = std::numeric_limits<qint64>::max(), last = 0;
    for (quint64 id : ids) {
        const AudioClip* c = clipById(id);
        first = std::min(first, clipStartUs(*c));
        last = std::max(last, clipStartUs(*c) + c->lengthUs());
    }
    AudioArrangement arr = arrangement();
    QHash<quint64, quint64> groupMap; // as cópias formam o próprio grupo
    QList<quint64> created;
    for (const AudioClip& original : arrangement().clips) {
        if (!ids.contains(original.id))
            continue;
        if (arr.clips.size() >= AudioArrangement::kMaxClips)
            break;
        AudioClip copy = original;
        copy.id = doc()->allocateAudioId();
        if (copy.groupId) {
            if (!groupMap.contains(copy.groupId))
                groupMap.insert(copy.groupId, doc()->allocateAudioId());
            copy.groupId = groupMap.value(copy.groupId);
        }
        placeAt(copy, last + (clipStartUs(original) - first));
        arr.clips.append(copy);
        created.append(copy.id);
    }
    if (!push(arr, created.size() == 1 ? later("Duplicar clipe de áudio") : later("Duplicar clipes de áudio")))
        return false;
    setSelection(created, created.last());
    return true;
}

bool AudioController::copySelection()
{
    const QList<quint64> ids = targetClips();
    if (ids.isEmpty())
        return false;
    int topRow = std::numeric_limits<int>::max();
    for (quint64 id : ids)
        topRow = std::min(topRow, laneIndex(clipById(id)->laneId));
    clipboard_.clear();
    clipboardAssets_.clear();
    clipboardLaneOffsets_.clear();
    qint64 first = std::numeric_limits<qint64>::max();
    for (quint64 id : ids)
        first = std::min(first, clipStartUs(*clipById(id)));
    for (const AudioClip& c : arrangement().clips) {
        if (!ids.contains(c.id))
            continue;
        AudioClip copy = c;
        copy.offsetUs = clipStartUs(c) - first; // na área de transferência: posição relativa ao primeiro
        copy.startFrame = 0;
        clipboard_.append(copy);
        clipboardLaneOffsets_.append(laneIndex(c.laneId) - topRow);
        if (const MediaAsset* a = assetOf(c);
            a && std::none_of(clipboardAssets_.cbegin(), clipboardAssets_.cend(), [&](const MediaAsset& o) { return o.id == a->id; }))
            clipboardAssets_.append(*a); // a cópia leva o arquivo: dá para colar em outro projeto
    }
    emit clipboardChanged();
    setStatus(ids.size() == 1 ? tr("Clipe de áudio copiado.") : tr("%1 clipes de áudio copiados.").arg(ids.size()));
    return true;
}

bool AudioController::cutSelection()
{
    if (!copySelection())
        return false;
    return deleteSelection();
}

bool AudioController::paste()
{
    if (clipboard_.isEmpty())
        return false;
    for (const MediaAsset& a : clipboardAssets_)
        doc()->addAsset(a); // mesmo conteúdo = o mesmo ativo (nada duplicado)
    AudioArrangement arr = arrangement();
    int baseRow = laneIndex(quint64(currentLaneId()));
    if (baseRow < 0)
        baseRow = 0;
    const qint64 at = frameUs(doc()->currentIndex());
    QHash<quint64, quint64> groupMap;
    QList<quint64> created;
    for (int i = 0; i < clipboard_.size(); ++i) {
        int row = baseRow + clipboardLaneOffsets_.value(i);
        while (row >= arr.lanes.size() && arr.lanes.size() < AudioLane::kMaxLanes) { // faltam faixas: cria
            AudioLane l;
            l.id = doc()->allocateAudioId();
            l.name = tr("Áudio %1").arg(arr.lanes.size() + 1);
            arr.lanes.append(l);
        }
        row = std::min(row, int(arr.lanes.size()) - 1);
        if (row < 0 || arr.lanes[row].locked) {
            setStatus(row < 0 ? tr("Não há faixa para colar.") : tr("A faixa \"%1\" está bloqueada.").arg(arr.lanes[row].name));
            return false;
        }
        AudioClip c = clipboard_[i];
        c.id = doc()->allocateAudioId();
        c.laneId = arr.lanes[row].id;
        if (c.groupId) {
            if (!groupMap.contains(c.groupId))
                groupMap.insert(c.groupId, doc()->allocateAudioId());
            c.groupId = groupMap.value(c.groupId);
        }
        const qint64 relative = c.offsetUs;
        placeAt(c, at + relative);
        arr.clips.append(c);
        created.append(c.id);
    }
    if (!push(arr, created.size() == 1 ? later("Colar clipe de áudio") : later("Colar clipes de áudio")))
        return false;
    setSelection(created, created.last());
    return true;
}

bool AudioController::deleteSelection()
{
    const QList<quint64> ids = targetClips();
    if (ids.isEmpty() || refuseLocked(ids))
        return false;
    AudioArrangement arr = arrangement();
    arr.clips.erase(std::remove_if(arr.clips.begin(), arr.clips.end(), [&](const AudioClip& c) { return ids.contains(c.id); }),
                    arr.clips.end());
    if (!push(arr, ids.size() == 1 ? later("Remover áudio") : later("Remover clipes de áudio")))
        return false;
    selection_.clear();
    currentClip_ = 0;
    clipsModel_.refreshRoles({AudioClipsModel::SelectedRole});
    emit selectionChanged();
    emit audioChanged();
    return true;
}

bool AudioController::deleteRange(double fromSeconds, double toSeconds, bool allLanes)
{
    qint64 from = std::max<qint64>(0, toUs(std::min(fromSeconds, toSeconds)));
    qint64 to = toUs(std::max(fromSeconds, toSeconds));
    if (to - from < 1000)
        return false;
    QSet<quint64> lanes;
    if (allLanes) {
        for (const AudioLane& l : arrangement().lanes)
            if (!l.locked)
                lanes.insert(l.id);
    } else if (!selection_.isEmpty()) {
        for (quint64 id : selection_)
            lanes.insert(clipById(id)->laneId);
    } else if (currentLaneId()) {
        lanes.insert(quint64(currentLaneId()));
    }
    for (quint64 l : lanes)
        if (laneLocked(l)) {
            setStatus(tr("A faixa \"%1\" está bloqueada.").arg(laneById(l)->name));
            return false;
        }
    AudioArrangement arr;
    arr.lanes = arrangement().lanes;
    bool changed = false;
    for (const AudioClip& c : arrangement().clips) {
        const qint64 s = clipStartUs(c), e = s + c.lengthUs();
        if (!lanes.contains(c.laneId) || e <= from || s >= to) {
            arr.clips.append(c);
            continue;
        }
        changed = true;
        const qint64 keepLeft = from - s;  // quanto sobra antes do trecho
        const qint64 keepRight = e - to;   // quanto sobra depois
        if (keepLeft >= AudioClip::kMinLengthUs) {
            AudioClip left = retrimmed(c, c.trimStartUs, c.trimStartUs + keepLeft);
            left.fadeOutUs = 0;
            arr.clips.append(left);
        }
        if (keepRight >= AudioClip::kMinLengthUs) {
            AudioClip right = retrimmed(c, c.trimEndUs - keepRight, c.trimEndUs);
            right.fadeInUs = 0;
            if (keepLeft >= AudioClip::kMinLengthUs)
                right.id = doc()->allocateAudioId();
            placeAt(right, to);
            arr.clips.append(right);
        }
    }
    if (!changed) {
        setStatus(tr("Nenhum áudio nesse trecho."));
        return false;
    }
    return push(arr, later("Apagar trecho do áudio"));
}

bool AudioController::groupSelection()
{
    const QList<quint64> ids = targetClips();
    if (ids.size() < 2)
        return false;
    const quint64 group = doc()->allocateAudioId();
    AudioArrangement arr = arrangement();
    for (AudioClip& c : arr.clips)
        if (ids.contains(c.id))
            c.groupId = group;
    return push(arr, later("Agrupar clipes de áudio"));
}

bool AudioController::ungroupSelection()
{
    QSet<quint64> groups;
    for (quint64 id : targetClips())
        if (const AudioClip* c = clipById(id); c && c->groupId)
            groups.insert(c->groupId);
    if (groups.isEmpty())
        return false;
    AudioArrangement arr = arrangement();
    for (AudioClip& c : arr.clips)
        if (groups.contains(c.groupId))
            c.groupId = 0;
    return push(arr, later("Desagrupar clipes de áudio"));
}

bool AudioController::setClipGain(qint64 id, double gain, bool dragging)
{
    const AudioClip* c = clipById(quint64(id));
    if (!c || !std::isfinite(gain) || refuseLocked({c->id}))
        return false;
    AudioArrangement arr = arrangement();
    for (AudioClip& clip : arr.clips)
        if (clip.id == c->id)
            clip.gain = float(std::clamp(gain, 0.0, double(AudioClip::kMaxGain)));
    return push(arr, later("Volume do áudio"), dragMerge(dragging));
}

bool AudioController::setClipFades(qint64 id, double fadeInSeconds, double fadeOutSeconds, bool dragging)
{
    const AudioClip* c = clipById(quint64(id));
    if (!c || !std::isfinite(fadeInSeconds) || !std::isfinite(fadeOutSeconds) || refuseLocked({c->id}))
        return false;
    const qint64 length = c->lengthUs();
    qint64 in = std::clamp<qint64>(toUs(fadeInSeconds), 0, length);
    qint64 out = std::clamp<qint64>(toUs(fadeOutSeconds), 0, length);
    if (in + out > length) { // o que mudou cede o espaço
        if (in != c->fadeInUs)
            in = length - out;
        else
            out = length - in;
    }
    AudioArrangement arr = arrangement();
    for (AudioClip& clip : arr.clips) {
        if (clip.id == c->id) {
            clip.fadeInUs = in;
            clip.fadeOutUs = out;
        }
    }
    return push(arr, later("Fade do áudio"), dragMerge(dragging));
}

bool AudioController::renameClip(qint64 id, const QString& name)
{
    const AudioClip* c = clipById(quint64(id));
    if (!c)
        return false;
    AudioArrangement arr = arrangement();
    for (AudioClip& clip : arr.clips)
        if (clip.id == c->id)
            clip.name = name.trimmed().left(AudioClip::kMaxNameLength);
    return push(arr, later("Renomear clipe de áudio"));
}

int AudioController::addVolumeKey(qint64 id, double timeSeconds, double gain)
{
    const AudioClip* c = clipById(quint64(id));
    if (!c || !std::isfinite(timeSeconds) || !std::isfinite(gain) || refuseLocked({c->id}))
        return -1;
    if (c->keys.size() >= AudioClip::kMaxKeys) {
        setStatus(tr("Este clipe já tem o máximo de %1 keyframes de volume.").arg(AudioClip::kMaxKeys));
        return -1;
    }
    const qint64 t = std::clamp<qint64>(toUs(timeSeconds), 0, c->lengthUs());
    AudioArrangement arr = arrangement();
    int index = -1;
    for (AudioClip& clip : arr.clips) {
        if (clip.id != c->id)
            continue;
        const auto at = std::upper_bound(clip.keys.begin(), clip.keys.end(), t,
                                         [](qint64 v, const VolumeKey& k) { return v < k.timeUs; });
        index = int(at - clip.keys.begin());
        clip.keys.insert(at, VolumeKey{t, float(std::clamp(gain, 0.0, 1.0)), VolumeCurve::Linear});
    }
    return push(arr, later("Keyframe de volume")) ? index : -1;
}

int AudioController::moveVolumeKey(qint64 id, int index, double timeSeconds, double gain, bool dragging)
{
    const AudioClip* c = clipById(quint64(id));
    if (!c || index < 0 || index >= c->keys.size() || !std::isfinite(timeSeconds) || !std::isfinite(gain)
        || refuseLocked({c->id}))
        return -1;
    AudioArrangement arr = arrangement();
    int moved = index;
    for (AudioClip& clip : arr.clips) {
        if (clip.id != c->id)
            continue;
        VolumeKey k = clip.keys.takeAt(index);
        k.timeUs = std::clamp<qint64>(toUs(timeSeconds), 0, clip.lengthUs());
        k.gain = float(std::clamp(gain, 0.0, 1.0));
        const auto at = std::upper_bound(clip.keys.begin(), clip.keys.end(), k.timeUs,
                                         [](qint64 v, const VolumeKey& o) { return v < o.timeUs; });
        moved = int(at - clip.keys.begin());
        clip.keys.insert(at, k);
    }
    return push(arr, later("Keyframe de volume"), dragMerge(dragging)) ? moved : -1;
}

bool AudioController::removeVolumeKey(qint64 id, int index)
{
    const AudioClip* c = clipById(quint64(id));
    if (!c || index < 0 || index >= c->keys.size() || refuseLocked({c->id}))
        return false;
    AudioArrangement arr = arrangement();
    for (AudioClip& clip : arr.clips)
        if (clip.id == c->id)
            clip.keys.removeAt(index);
    return push(arr, later("Remover keyframe de volume"));
}

bool AudioController::setVolumeKeyCurve(qint64 id, int index, const QString& curve)
{
    const AudioClip* c = clipById(quint64(id));
    const auto kind = volumeCurveFromName(curve);
    if (!c || !kind || index < 0 || index >= c->keys.size() || refuseLocked({c->id}))
        return false;
    AudioArrangement arr = arrangement();
    for (AudioClip& clip : arr.clips)
        if (clip.id == c->id)
            clip.keys[index].curve = *kind;
    return push(arr, later("Curva do volume"));
}

bool AudioController::clearVolumeKeys(qint64 id)
{
    const AudioClip* c = clipById(quint64(id));
    if (!c || c->keys.isEmpty() || refuseLocked({c->id}))
        return false;
    AudioArrangement arr = arrangement();
    for (AudioClip& clip : arr.clips)
        if (clip.id == c->id)
            clip.keys.clear();
    return push(arr, later("Limpar keyframes de volume"));
}

// ------------------------------------------------------------------------------------------------ faixas
qint64 AudioController::addLane(const QString& name)
{
    AudioArrangement arr = arrangement();
    if (arr.lanes.size() >= AudioLane::kMaxLanes) {
        setStatus(tr("O limite é de %1 faixas de áudio.").arg(AudioLane::kMaxLanes));
        return 0;
    }
    AudioLane l;
    l.id = doc()->allocateAudioId();
    l.name = name.trimmed().isEmpty() ? tr("Áudio %1").arg(arr.lanes.size() + 1) : name.trimmed().left(AudioLane::kMaxNameLength);
    arr.lanes.append(l);
    if (!push(arr, later("Nova faixa de áudio")))
        return 0;
    currentLane_ = l.id;
    emit selectionChanged();
    return qint64(l.id);
}

bool AudioController::removeLane(qint64 id)
{
    const AudioLane* l = laneById(quint64(id));
    if (!l)
        return false;
    if (l->locked) {
        setStatus(tr("A faixa \"%1\" está bloqueada.").arg(l->name));
        return false;
    }
    AudioArrangement arr = arrangement();
    arr.clips.erase(std::remove_if(arr.clips.begin(), arr.clips.end(), [&](const AudioClip& c) { return c.laneId == quint64(id); }),
                    arr.clips.end());
    arr.lanes.erase(std::remove_if(arr.lanes.begin(), arr.lanes.end(), [&](const AudioLane& o) { return o.id == quint64(id); }),
                    arr.lanes.end());
    return push(arr, later("Remover faixa de áudio"));
}

namespace {
template <typename F>
bool editLane(AudioArrangement& arr, qint64 id, F&& f)
{
    for (AudioLane& l : arr.lanes)
        if (l.id == quint64(id)) {
            f(l);
            return true;
        }
    return false;
}
} // namespace

bool AudioController::renameLane(qint64 id, const QString& name)
{
    AudioArrangement arr = arrangement();
    const QString clean = name.trimmed().left(AudioLane::kMaxNameLength);
    if (clean.isEmpty() || !editLane(arr, id, [&](AudioLane& l) { l.name = clean; }))
        return false;
    return push(arr, later("Renomear faixa de áudio"));
}

bool AudioController::setLaneVolume(qint64 id, double volume, bool dragging)
{
    AudioArrangement arr = arrangement();
    if (!std::isfinite(volume)
        || !editLane(arr, id, [&](AudioLane& l) { l.volume = float(std::clamp(volume, 0.0, double(AudioLane::kMaxVolume))); }))
        return false;
    return push(arr, later("Volume da faixa"), dragMerge(dragging));
}

bool AudioController::setLaneMuted(qint64 id, bool muted)
{
    AudioArrangement arr = arrangement();
    if (!editLane(arr, id, [&](AudioLane& l) { l.muted = muted; }))
        return false;
    return push(arr, muted ? later("Silenciar faixa") : later("Ligar som da faixa"));
}

bool AudioController::setLaneSolo(qint64 id, bool solo)
{
    AudioArrangement arr = arrangement();
    if (!editLane(arr, id, [&](AudioLane& l) { l.solo = solo; }))
        return false;
    return push(arr, solo ? later("Faixa em solo") : later("Tirar faixa do solo"));
}

bool AudioController::setLaneLocked(qint64 id, bool locked)
{
    AudioArrangement arr = arrangement();
    if (!editLane(arr, id, [&](AudioLane& l) { l.locked = locked; }))
        return false;
    return push(arr, locked ? later("Bloquear faixa") : later("Desbloquear faixa"));
}

bool AudioController::setLaneVisible(qint64 id, bool visible)
{
    AudioArrangement arr = arrangement();
    if (!editLane(arr, id, [&](AudioLane& l) { l.visible = visible; }))
        return false;
    return push(arr, visible ? later("Mostrar faixa") : later("Ocultar faixa"));
}

bool AudioController::moveLane(qint64 id, int toIndex)
{
    const int from = laneIndex(quint64(id));
    AudioArrangement arr = arrangement();
    if (from < 0)
        return false;
    toIndex = std::clamp(toIndex, 0, int(arr.lanes.size()) - 1);
    if (toIndex == from)
        return true;
    arr.lanes.move(from, toIndex);
    return push(arr, later("Reordenar faixas de áudio"));
}

bool AudioController::setLaneGroup(qint64 id, const QString& group)
{
    AudioArrangement arr = arrangement();
    const QString clean = group.trimmed().left(AudioLane::kMaxNameLength);
    if (!editLane(arr, id, [&](AudioLane& l) { l.group = clean; }))
        return false;
    return push(arr, clean.isEmpty() ? later("Tirar faixa do grupo") : later("Agrupar faixa"));
}

qint64 AudioController::duplicateLane(qint64 id)
{
    const AudioLane* l = laneById(quint64(id));
    if (!l)
        return 0;
    AudioArrangement arr = arrangement();
    if (arr.lanes.size() >= AudioLane::kMaxLanes) {
        setStatus(tr("O limite é de %1 faixas de áudio.").arg(AudioLane::kMaxLanes));
        return 0;
    }
    AudioLane copy = *l;
    copy.id = doc()->allocateAudioId();
    copy.name = tr("%1 (cópia)").arg(l->name).left(AudioLane::kMaxNameLength);
    copy.solo = false;
    copy.locked = false;
    arr.lanes.insert(laneIndex(l->id) + 1, copy);
    QHash<quint64, quint64> groupMap;
    for (const AudioClip& c : arrangement().clips) {
        if (c.laneId != l->id || arr.clips.size() >= AudioArrangement::kMaxClips)
            continue;
        AudioClip dup = c;
        dup.id = doc()->allocateAudioId();
        dup.laneId = copy.id;
        if (dup.groupId) {
            if (!groupMap.contains(dup.groupId))
                groupMap.insert(dup.groupId, doc()->allocateAudioId());
            dup.groupId = groupMap.value(dup.groupId);
        }
        arr.clips.append(dup);
    }
    if (!push(arr, later("Duplicar faixa de áudio")))
        return 0;
    currentLane_ = copy.id;
    emit selectionChanged();
    return qint64(copy.id);
}

// ------------------------------------------------------------------------------------------------ reprodução sincronizada
std::optional<AudioArrangement> AudioController::withVideoAudio(const Layer& videoLayer, QString* why)
{
    const MediaAsset* asset = doc()->asset(videoLayer.media.assetId);
    if (videoLayer.content != LayerContent::Video || !asset) {
        if (why)
            *why = tr("A camada não é de vídeo.");
        return std::nullopt;
    }
    if (!asset->hasAudio) {
        if (why)
            *why = tr("Este vídeo não tem áudio.");
        return std::nullopt;
    }
    const MediaPlacement& m = videoLayer.media;
    qint64 end = std::min(m.trimEndUs, asset->durationUs);
    if (m.frameCount > 0) { // a camada mostra só alguns quadros: o som acompanha
        const qint64 shown = frameUs(std::min(m.startFrame + m.frameCount, doc()->frameCount())) - frameUs(m.startFrame);
        end = std::min(end, m.trimStartUs + shown);
    }
    if (end - m.trimStartUs < 1000) {
        if (why)
            *why = tr("O trecho do vídeo é curto demais.");
        return std::nullopt;
    }
    AudioArrangement arr = arrangement();
    // separar duas vezes tocaria o som em dobro: se o áudio deste trecho já está lá, alinhado, não repete
    for (const AudioClip& other : arr.clips)
        if (other.assetId == asset->id && other.startFrame == m.startFrame && other.offsetUs == 0
            && other.trimStartUs == m.trimStartUs) {
            if (why)
                *why = tr("O áudio deste vídeo já está na Área de Áudio, alinhado com a camada.");
            return std::nullopt;
        }
    AudioClip c;
    c.id = doc()->allocateAudioId();
    c.assetId = asset->id;
    c.name = tr("Áudio de %1").arg(videoLayer.name).left(AudioClip::kMaxNameLength);
    c.startFrame = m.startFrame;
    c.offsetUs = 0;
    c.trimStartUs = m.trimStartUs;
    c.trimEndUs = end;
    bool created = false;
    c.laneId = freeLaneFor(arr, clipStartUs(c), c.lengthUs(), 0, &created);
    if (!c.laneId) {
        if (why)
            *why = tr("Todas as faixas de áudio estão bloqueadas.");
        return std::nullopt;
    }
    arr.clips.append(c);
    return arr;
}

bool AudioController::separateVideoAudio(const Layer& videoLayer)
{
    QString why;
    const auto arr = withVideoAudio(videoLayer, &why);
    if (!arr) {
        setStatus(why);
        return false;
    }
    if (!push(*arr, later("Separar áudio do vídeo")))
        return false;
    setSelection({arr->clips.last().id}, arr->clips.last().id);
    return true;
}

bool AudioController::previewSound(std::shared_ptr<const media::PcmAudio> pcm)
{
    if (!canPlay() || recording_ || !pcm || pcm->isEmpty())
        return false;
    if (editor_->isPlaying())
        editor_->pause();
    if (previewing_)
        stopPreview();
    stopOutput();
    media::MixVoice voice;
    voice.pcm = pcm;
    voice.window = media::AudioWindow{0, 0, pcm->durationUs()};
    previewMixer_.setVoices({voice});
    previewMixer_.seek(0);
    previewLengthUs_ = pcm->durationUs();
    previewing_ = true;
    backend_.output->start(&previewMixer_);
    previewTimer_.start();
    emit playingAudioChanged();
    return true;
}

void AudioController::stopPreview()
{
    if (!previewing_)
        return;
    previewing_ = false;
    previewTimer_.stop();
    if (backend_.output && backend_.output->running())
        backend_.output->stop();
    emit playingAudioChanged();
    emit previewFinished();
}

void AudioController::startOutput(qint64 animationUs)
{
    if (previewing_)
        stopPreview(); // a animação tem prioridade sobre a amostra
    if (!canPlay() || !hasAudio() || recording_)
        return;
    const bool was = playingAudio();
    if (was)
        backend_.output->stop();
    rebuildVoices();
    startedAtUs_ = animationUs;
    baselineValid_ = false;
    // o que sai agora só soa depois do buffer do dispositivo: o mixer começa esse tanto adiante, para o som chegar junto
    // com o quadro
    mixer_.seek(animationUs + backend_.output->latencyUs());
    backend_.output->start(&mixer_);
    if (!was)
        emit playingAudioChanged();
}

void AudioController::stopOutput()
{
    if (previewing_)
        return; // a amostra da biblioteca termina sozinha (ou por stopPreview)
    if (!backend_.output || !backend_.output->running())
        return;
    backend_.output->stop();
    emit playingAudioChanged();
}

void AudioController::onPlayingChanged(bool playing)
{
    lastFrame_ = doc()->currentIndex();
    if (playing) { // cada reprodução começa confiando no relógio do dispositivo
        correction_ = true;
        recentResyncs_.clear();
    }
    if (playing && !recording_)
        startOutput(frameUs(lastFrame_));
    else
        stopOutput();
}

void AudioController::onFrameChanged()
{
    const int index = doc()->currentIndex();
    if (!editor_->isPlaying() || recording_ || !hasAudio()) {
        lastFrame_ = index;
        return;
    }
    const qint64 expected = frameUs(index);
    if (index < lastFrame_ && doc()->playbackMode() == PlaybackMode::PingPong) {
        stopOutput(); // na volta do vai-e-volta o áudio fica em silêncio (não toca de trás para frente)
    } else if (index < lastFrame_ || !playingAudio()) {
        startOutput(expected); // recomeço do laço, ou retomada depois da volta
    } else if (backend_.output->playedUs() >= kSettleUs) {
        // O atraso FIXO do dispositivo (medido uma vez, depois que ele assentou) não é escorregamento: só a variação conta.
        const qint64 distance = expected - heardUs();
        if (!baselineValid_) {
            baseline_ = distance;
            baselineValid_ = true;
        } else if (correction_ && std::abs(distance - baseline_) > kResyncUs) {
            ++resyncs_; // escorregou (a interface travou, o dispositivo atrasou): reposiciona
            if (!clock_.isValid())
                clock_.start();
            recentResyncs_.append(clock_.elapsed());
            while (!recentResyncs_.isEmpty() && clock_.elapsed() - recentResyncs_.first() > 3000)
                recentResyncs_.removeFirst();
            // 3 reposicionamentos em 3 s = o relógio do dispositivo não é confiável: recomeçar sem parar seria pior (estalos)
            if (recentResyncs_.size() >= 3)
                correction_ = false;
            startOutput(expected);
        }
    }
    lastFrame_ = index;
}

// ------------------------------------------------------------------------------------------------ gravação
bool AudioController::startRecording(bool withAnimation)
{
    if (recording_)
        return false;
    stopPreview();
    if (!canRecord()) {
        setStatus(backend_.input ? backend_.input->unavailableReason() : tr("Gravação indisponível neste aparelho."));
        return false;
    }
    if (decoding() || !editor_->prepareForEdit())
        return false;
    QString why;
    if (!backend_.input->start(&why)) {
        setStatus(why.isEmpty() ? tr("O microfone não pôde ser aberto.") : why);
        return false;
    }
    stopOutput();
    recording_ = true;
    recordWithAnimation_ = withAnimation;
    recordStartFrame_ = doc()->currentIndex();
    recordTimer_.start();
    setStatus(QString());
    emit recordingChanged();
    if (withAnimation)
        editor_->play(); // grava narrando a animação (o áudio do projeto fica mudo durante a gravação)
    return true;
}

bool AudioController::stopRecording()
{
    if (!recording_)
        return false;
    backend_.input->stop();
    media::PcmAudio pcm = backend_.input->take();
    recording_ = false;
    recordTimer_.stop();
    if (recordWithAnimation_)
        editor_->pause();
    emit recordingChanged();
    if (pcm.durationUs() < AudioClip::kMinLengthUs) {
        setStatus(tr("A gravação ficou curta demais e foi descartada."));
        return false;
    }
    const QByteArray data = media::encodeWav(pcm);
    const QString name = tr("Gravação %1").arg(QDateTime::currentDateTime().toString(QStringLiteral("dd-MM HH:mm")));
    const MediaAsset asset = assetFromPcm(pcm, data, QStringLiteral("wav"), name);
    QString why;
    if (!validateAsset(asset, &why)) {
        setStatus(tr("A gravação não pôde ser usada: %1").arg(why));
        return false;
    }
    const QString id = doc()->addAsset(asset);
    keepPcm(id, std::make_shared<const media::PcmAudio>(std::move(pcm)));
    if (!placeNewClip(*doc()->asset(id), recordStartFrame_, 0, quint64(currentLaneId()), later("Gravar áudio")))
        return false;
    emit recordingSaved(data, name);
    setStatus(tr("Gravação de %1 s guardada a partir do quadro %2.").arg(localNumber(toSec(asset.durationUs), 1)).arg(recordStartFrame_ + 1));
    return true;
}

void AudioController::cancelRecording()
{
    if (!recording_)
        return;
    backend_.input->stop();
    backend_.input->take();
    recording_ = false;
    recordTimer_.stop();
    if (recordWithAnimation_)
        editor_->pause();
    emit recordingChanged();
    setStatus(tr("Gravação descartada."));
}

} // namespace flippad
