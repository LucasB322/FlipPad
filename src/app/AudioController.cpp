#include "app/AudioController.h"

#include <algorithm>
#include <cmath>

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QUrl>

#include "app/EditorController.h"
#include "history/Commands.h"

namespace flippad {

namespace {

constexpr size_t kStashSamples = 32u * 1024 * 1024; // até 64 MB de amostras guardadas para desfazer/refazer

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

} // namespace

AudioController::AudioController(EditorController* editor, AudioBackend backend, QObject* parent)
    : QObject(parent)
    , editor_(editor)
    , backend_(std::move(backend))
{
    recordTimer_.setInterval(50);
    connect(&recordTimer_, &QTimer::timeout, this, [this] {
        emit recordingChanged();
        if (recording_ && backend_.input && backend_.input->recordedUs() >= AudioTrack::kMaxDurationUs) {
            stopRecording();
            setStatus(tr("A gravação chegou ao limite de %1 minutos.").arg(AudioTrack::kMaxDurationUs / 60'000'000));
        }
    });
    connect(editor_, &EditorController::sessionChanged, this, &AudioController::onSessionChanged);
    connect(editor_, &EditorController::playingChanged, this, [this] { onPlayingChanged(editor_->isPlaying()); });
    onSessionChanged();
}

AudioController::~AudioController()
{
    if (backend_.decoder)
        backend_.decoder->cancel();
    if (backend_.input && backend_.input->running())
        backend_.input->stop();
    stopOutput();
}

AnimationDocument* AudioController::doc() const
{
    return editor_->document();
}

void AudioController::setStatus(const QString& text)
{
    if (text == status_)
        return;
    status_ = text;
    emit statusChanged();
}

// ------------------------------------------------------------------------------------------------ propriedades
bool AudioController::hasAudio() const
{
    return doc()->audio().has_value();
}

QString AudioController::name() const
{
    return hasAudio() ? doc()->audio()->name : QString();
}

QString AudioController::formatLabel() const
{
    return hasAudio() ? labelOf(doc()->audio()->format) : QString();
}

double AudioController::duration() const
{
    return hasAudio() ? double(doc()->audio()->durationUs) / 1e6 : 0.0;
}

double AudioController::trimStart() const
{
    return hasAudio() ? double(doc()->audio()->trimStartUs) / 1e6 : 0.0;
}

double AudioController::trimEnd() const
{
    return hasAudio() ? double(doc()->audio()->trimEndUs) / 1e6 : 0.0;
}

int AudioController::startFrameNumber() const
{
    return hasAudio() ? doc()->audio()->startFrame + 1 : 1;
}

double AudioController::startTime() const
{
    return hasAudio() ? double(window().startUs) / 1e6 : 0.0;
}

double AudioController::volume() const
{
    return hasAudio() ? double(doc()->audio()->volume) : 1.0;
}

QByteArray AudioController::peaks() const
{
    return hasAudio() ? doc()->audio()->peaks : QByteArray();
}

double AudioController::animationDuration() const
{
    return double(frameUs(doc()->frameCount())) / 1e6;
}

double AudioController::framesPerSecond() const
{
    return doc()->framesPerSecond();
}

QString AudioController::playbackNote() const
{
    if (canPlay())
        return QString();
    return backend_.output ? backend_.output->unavailableReason() : tr("sem saída de som");
}

double AudioController::recordSeconds() const
{
    return backend_.input && recording_ ? double(backend_.input->recordedUs()) / 1e6 : 0.0;
}

double AudioController::recordLevel() const
{
    return backend_.input && recording_ ? double(backend_.input->level()) : 0.0;
}

QString AudioController::formatsLabel() const
{
    return backend_.decoder && backend_.decoder->available() ? QStringLiteral("MP3, WAV, AIFF, FLAC, AAC, M4A")
                                                             : QStringLiteral("WAV, AIFF");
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

qint64 AudioController::frameUs(int index) const
{
    return media::frameStartUs(holds(), index, doc()->framesPerSecond());
}

media::AudioWindow AudioController::window() const
{
    const std::optional<AudioTrack>& t = doc()->audio();
    if (!t)
        return {};
    return media::AudioWindow{frameUs(std::min(t->startFrame, doc()->frameCount())), t->trimStartUs, t->lengthUs()};
}

qint64 AudioController::heardUs() const
{
    return startedAtUs_ + (playingAudio() ? backend_.output->playedUs() : 0);
}

// ------------------------------------------------------------------------------------------------ sessão e documento
void AudioController::onSessionChanged()
{
    stopOutput();
    for (const auto& c : sessionConnections_)
        disconnect(c);
    sessionConnections_.clear();
    AnimationDocument* d = doc();
    sessionConnections_ << connect(d, &AnimationDocument::audioChanged, this, &AudioController::onAudioChanged);
    sessionConnections_ << connect(d, &AnimationDocument::currentFrameChanged, this, &AudioController::onFrameChanged);
    const auto timing = [this] {
        mixer_.setWindow(window());
        emit timingChanged();
        emit audioChanged(); // startTime depende das exposições e do FPS
    };
    sessionConnections_ << connect(d, &AnimationDocument::frameInserted, this, timing);
    sessionConnections_ << connect(d, &AnimationDocument::frameRemoved, this, timing);
    sessionConnections_ << connect(d, &AnimationDocument::frameMoved, this, timing);
    sessionConnections_ << connect(d, &AnimationDocument::frameHoldChanged, this, timing);
    sessionConnections_ << connect(d, &AnimationDocument::framesPerSecondChanged, this, timing);
    decodedData_.clear();
    setPcm(nullptr);
    onAudioChanged();
    emit timingChanged();
}

void AudioController::onAudioChanged()
{
    const std::optional<AudioTrack>& t = doc()->audio();
    mixer_.setWindow(window());
    mixer_.setVolume(t ? t->volume : 1.f);
    if (!t) {
        if (backend_.decoder)
            backend_.decoder->cancel();
        decoding_ = false;
        if (pcm_ && pcm_->samples.size() < kStashSamples) { // guarda a última decodificação: refazer/desfazer não decodifica de novo
            stashData_ = decodedData_;
            stashPcm_ = pcm_;
        }
        decodedData_.clear();
        setPcm(nullptr);
    } else if (t->data.constData() != decodedData_.constData() || t->data.size() != decodedData_.size()) {
        if (t->data == decodedData_) {
            decodedData_ = t->data; // mesmo conteúdo, outra cópia: nada a decodificar
        } else if (stashPcm_ && t->data == stashData_) {
            if (pcm_) {
                std::swap(stashData_, decodedData_);
                std::swap(stashPcm_, pcm_);
                decodedData_ = t->data;
                setPcm(pcm_);
            } else {
                decodedData_ = t->data;
                setPcm(stashPcm_);
            }
        } else {
            if (pcm_ && pcm_->samples.size() < kStashSamples) {
                stashData_ = decodedData_;
                stashPcm_ = pcm_;
            }
            decodeCurrent();
        }
    }
    emit audioChanged();
}

void AudioController::setPcm(std::shared_ptr<const media::PcmAudio> pcm)
{
    pcm_ = std::move(pcm);
    mixer_.setSource(pcm_);
    emit decodedChanged();
}

void AudioController::decodeCurrent()
{
    const std::optional<AudioTrack>& t = doc()->audio();
    if (!t)
        return;
    const QByteArray data = t->data;
    const QString format = t->format;
    decodedData_ = data;
    if (format == QLatin1String("wav") || format == QLatin1String("aiff")) {
        QString error;
        auto pcm = media::decodeOwn(format, data, AudioTrack::kMaxDurationUs, &error);
        if (!pcm) {
            setPcm(nullptr);
            setStatus(tr("O áudio do projeto não pôde ser lido: %1").arg(error));
            return;
        }
        setPcm(std::make_shared<const media::PcmAudio>(std::move(*pcm)));
        return;
    }
    setPcm(nullptr);
    if (!backend_.decoder || !backend_.decoder->available()) {
        setStatus(tr("%1 não pode ser decodificado neste aparelho: o áudio continua guardado no projeto, mas não toca aqui.").arg(labelOf(format)));
        return;
    }
    decoding_ = true;
    emit decodedChanged();
    backend_.decoder->decode(data, format, AudioTrack::kMaxDurationUs, [this, data](std::optional<media::PcmAudio> pcm, QString error) {
        decoding_ = false;
        const std::optional<AudioTrack>& now = doc()->audio();
        if (!now || now->data.constData() != data.constData()) { // a faixa mudou enquanto decodificava
            emit decodedChanged();
            return;
        }
        if (!pcm) {
            setStatus(tr("O áudio não pôde ser decodificado: %1").arg(error));
            emit decodedChanged();
            return;
        }
        setPcm(std::make_shared<const media::PcmAudio>(std::move(*pcm)));
        if (editor_->isPlaying())
            onPlayingChanged(true);
    });
}

bool AudioController::waitDecoded(int timeoutMs)
{
    QElapsedTimer t;
    t.start();
    while (decoding_ && t.elapsed() < timeoutMs)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return !decoding_;
}

// ------------------------------------------------------------------------------------------------ editar
void AudioController::push(std::optional<AudioTrack> after, const QString& text, int mergeId)
{
    if (editor_->isBusy())
        return;
    if (after)
        *after = after->sanitized();
    if (after == doc()->audio())
        return;
    editor_->undoStack()->push(std::make_unique<SetAudioCommand>(doc(), doc()->audio(), after, text, mergeId));
}

std::optional<AudioTrack> AudioController::trackFromPcm(const media::PcmAudio& pcm, const QByteArray& data, const QString& format,
                                                         const QString& name) const
{
    AudioTrack t;
    t.name = name.left(AudioTrack::kMaxNameLength);
    t.format = format;
    t.data = data;
    t.durationUs = pcm.durationUs();
    t.trimStartUs = 0;
    t.trimEndUs = t.durationUs;
    t.startFrame = 0;
    t.volume = 1.f;
    t.peaks = media::computePeaks(pcm, AudioTrack::kPeakIntervalUs);
    if (!t.isValid())
        return std::nullopt;
    return t;
}

bool AudioController::importAudio(const QString& pathOrUrl)
{
    if (recording_ || decoding_) {
        setStatus(tr("Espere a gravação ou a leitura do áudio terminar."));
        return false;
    }
    const QString path = localPath(pathOrUrl);
    const QString fileName = QFileInfo(path).fileName();
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        setStatus(tr("Não foi possível abrir \"%1\": %2").arg(fileName, f.errorString()));
        return false;
    }
    if (f.size() > AudioTrack::kMaxDataBytes) {
        setStatus(tr("\"%1\" é grande demais (o máximo é %2 MB).").arg(fileName).arg(AudioTrack::kMaxDataBytes / (1024 * 1024)));
        return false;
    }
    const QByteArray data = f.readAll();
    const media::AudioFormatInfo info = media::identifyAudio(data.left(64));
    if (info.format.isEmpty()) {
        setStatus(tr("\"%1\" não foi importado: %2").arg(fileName, info.error.isEmpty() ? tr("não é um arquivo de áudio suportado (MP3, WAV, AIFF, FLAC, AAC, M4A)")
                                                                                           : info.error));
        return false;
    }
    const QString text = hasAudio() ? tr("Substituir áudio") : tr("Importar áudio");
    const QString baseName = QFileInfo(path).completeBaseName();
    if (info.ownDecoder) {
        QString error;
        auto pcm = media::decodeOwn(info.format, data, AudioTrack::kMaxDurationUs, &error);
        if (!pcm) {
            setStatus(tr("\"%1\" não foi importado: %2").arg(fileName, error));
            return false;
        }
        const auto track = trackFromPcm(*pcm, data, info.format, baseName);
        if (!track) {
            setStatus(tr("\"%1\" é curto demais ou inválido.").arg(fileName));
            return false;
        }
        if (!editor_->prepareForEdit())
            return false;
        decodedData_ = track->data; // já decodificado: não decodifica de novo
        setPcm(std::make_shared<const media::PcmAudio>(std::move(*pcm)));
        push(track, text);
        setStatus(tr("Áudio \"%1\" importado (%2 s).").arg(baseName).arg(double(track->durationUs) / 1e6, 0, 'f', 1));
        return true;
    }
    if (!backend_.decoder || !backend_.decoder->available()) {
        setStatus(tr("%1 não pode ser decodificado neste aparelho. Use WAV ou AIFF.").arg(info.label));
        return false;
    }
    decoding_ = true;
    emit decodedChanged();
    setStatus(tr("Lendo \"%1\"…").arg(fileName));
    backend_.decoder->decode(data, info.format, AudioTrack::kMaxDurationUs,
                             [this, data, format = info.format, baseName, fileName, text](std::optional<media::PcmAudio> pcm, QString error) {
        decoding_ = false;
        if (!pcm) {
            emit decodedChanged();
            setStatus(tr("\"%1\" não foi importado: %2").arg(fileName, error));
            return;
        }
        const auto track = trackFromPcm(*pcm, data, format, baseName);
        if (!track || !editor_->prepareForEdit()) {
            emit decodedChanged();
            setStatus(tr("\"%1\" é curto demais ou inválido.").arg(fileName));
            return;
        }
        decodedData_ = track->data;
        setPcm(std::make_shared<const media::PcmAudio>(std::move(*pcm)));
        push(track, text);
        setStatus(tr("Áudio \"%1\" importado (%2 s).").arg(baseName).arg(double(track->durationUs) / 1e6, 0, 'f', 1));
    });
    return true;
}

bool AudioController::removeAudio()
{
    if (!hasAudio() || recording_ || !editor_->prepareForEdit())
        return false;
    push(std::nullopt, tr("Remover áudio"));
    setStatus(QString());
    return true;
}

void AudioController::setTrim(double startSeconds, double endSeconds, bool dragging)
{
    if (!hasAudio() || !std::isfinite(startSeconds) || !std::isfinite(endSeconds))
        return;
    AudioTrack t = *doc()->audio();
    t.trimStartUs = qint64(std::llround(std::max(0.0, startSeconds) * 1e6));
    t.trimEndUs = qint64(std::llround(std::max(0.0, endSeconds) * 1e6));
    if (t.trimEndUs <= t.trimStartUs + AudioTrack::kMinLengthUs) { // mantém o trecho mínimo, sem inverter
        if (std::abs(startSeconds - trimStart()) > 1e-9)
            t.trimStartUs = std::max<qint64>(0, t.trimEndUs - AudioTrack::kMinLengthUs);
        else
            t.trimEndUs = t.trimStartUs + AudioTrack::kMinLengthUs;
    }
    if (dragging && dragMergeId_ == 0)
        dragMergeId_ = ++dragCounter_;
    push(t, tr("Início/fim do áudio"), dragging ? dragMergeId_ : 0);
}

void AudioController::setStartFrame(int frameNumber)
{
    if (!hasAudio())
        return;
    AudioTrack t = *doc()->audio();
    t.startFrame = std::clamp(frameNumber - 1, 0, std::max(0, doc()->frameCount() - 1));
    push(t, tr("Quadro inicial do áudio"));
}

void AudioController::setVolume(double volume, bool dragging)
{
    if (!hasAudio() || !std::isfinite(volume))
        return;
    AudioTrack t = *doc()->audio();
    t.volume = float(std::clamp(volume, 0.0, double(AudioTrack::kMaxVolume)));
    if (dragging && dragMergeId_ == 0)
        dragMergeId_ = ++dragCounter_;
    push(t, tr("Volume do áudio"), dragging ? dragMergeId_ : 0);
}

void AudioController::endDrag()
{
    dragMergeId_ = 0;
}

// ------------------------------------------------------------------------------------------------ reprodução sincronizada
void AudioController::startOutput(qint64 animationUs)
{
    if (!canPlay() || !pcm_ || !hasAudio() || recording_)
        return;
    const bool was = playingAudio();
    if (was)
        backend_.output->stop();
    mixer_.setWindow(window());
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
    if (!canRecord()) {
        setStatus(backend_.input ? backend_.input->unavailableReason() : tr("Gravação indisponível neste aparelho."));
        return false;
    }
    if (decoding_ || !editor_->prepareForEdit())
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
        editor_->play(); // grava narrando a animação (a faixa atual fica muda durante a gravação)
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
    if (pcm.durationUs() < AudioTrack::kMinLengthUs) {
        setStatus(tr("A gravação ficou curta demais e foi descartada."));
        return false;
    }
    const QByteArray data = media::encodeWav(pcm);
    auto track = trackFromPcm(pcm, data, QStringLiteral("wav"), tr("Gravação %1").arg(QDateTime::currentDateTime().toString(QStringLiteral("dd-MM HH:mm"))));
    if (!track) {
        setStatus(tr("A gravação não pôde ser usada."));
        return false;
    }
    track->startFrame = recordStartFrame_;
    decodedData_ = track->data;
    setPcm(std::make_shared<const media::PcmAudio>(std::move(pcm)));
    push(track, hasAudio() ? tr("Substituir áudio pela gravação") : tr("Gravar áudio"));
    setStatus(tr("Gravação de %1 s guardada a partir do quadro %2.").arg(double(track->durationUs) / 1e6, 0, 'f', 1).arg(recordStartFrame_ + 1));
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
