// Peças de áudio da plataforma (V.3 fase 7). Com Qt Multimedia: QAudioSink (saída), QAudioSource (microfone) e
// QAudioDecoder (FLAC/AAC/M4A; o MP3 é do próprio FlipPad desde a V.3.1). Sem ele (compilação sem o módulo), peças
// "indisponíveis" que dizem o motivo. Antes de qualquer uso, o backend do Qt Multimedia é conferido (MediaBackendChoice).
#include "app/AudioBackend.h"
#include "app/OwnAudioDecoder.h"
#ifdef FLIPPAD_HAS_FFMPEG
#include "ffmpeg/FfmpegBackend.h"
#endif

#include <QCoreApplication>

#ifdef FLIPPAD_HAS_MULTIMEDIA
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include <QAudioBuffer>
#include <QAudioDecoder>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLibrary>
#include <QLoggingCategory>
#include <QPluginLoader>
#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QAudioSource>
#include <QIODevice>
#include <QMediaDevices>
#include <QPointer>
#include <QTemporaryFile>
#include <QTimer>
#include <QUrl>

#include "app/MediaBackendChoice.h"
// QPermissions só existe a partir do Qt 6.5 e só onde o recurso "permissions" foi ligado na compilação do Qt
// (Android, iOS, macOS; no Qt 6.5 para Windows e Linux o cabeçalho nem é instalado).
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
#if QT_CONFIG(permissions)
#define FLIPPAD_HAS_PERMISSIONS 1
#include <QPermissions>
#endif
#endif
#endif

namespace flippad {

bool platformHasMultimedia()
{
#ifdef FLIPPAD_HAS_MULTIMEDIA
    return true;
#else
    return false;
#endif
}

namespace {

#ifndef FLIPPAD_HAS_MULTIMEDIA
QString noMultimedia()
{
    return QCoreApplication::translate("flippad::AudioBackend", "esta versão do FlipPad foi compilada sem Qt Multimedia");
}

class NullOutput : public AudioOutput {
public:
    bool available() const override { return false; }
    QString unavailableReason() const override { return noMultimedia(); }
    bool start(media::AudioMixer*) override { return false; }
    void stop() override {}
    bool running() const override { return false; }
    qint64 playedUs() const override { return 0; }
    int sampleRate() const override { return 44100; }
    int channels() const override { return 2; }
};
class NullInput : public AudioInput {
public:
    bool available() const override { return false; }
    QString unavailableReason() const override { return noMultimedia(); }
    bool start(QString* why) override { if (why) *why = noMultimedia(); return false; }
    void stop() override {}
    bool running() const override { return false; }
    media::PcmAudio take() override { return {}; }
    qint64 recordedUs() const override { return 0; }
    float level() const override { return 0; }
};
class NullDecoder : public AudioDecoder {
public:
    bool available() const override { return false; }
    void decode(const QByteArray&, const QString&, qint64, Done done) override { done(std::nullopt, noMultimedia()); }
    void cancel() override {}
};
#else
// ------------------------------------------------------------------------------------------------ Qt Multimedia
Q_LOGGING_CATEGORY(lcAudioBackend, "flippad.audio", QtWarningMsg) // detalhes: QT_LOGGING_RULES="flippad.audio.info=true"

// Os plugins de áudio do Qt que estão em disco (pastas "multimedia" das bibliotecas), lidos pelos metadados, sem carregar.
QList<MediaPlugin> mediaPluginsOnDisk()
{
    QList<MediaPlugin> out;
    for (const QString& base : QCoreApplication::libraryPaths()) {
        const QDir dir(base + QStringLiteral("/multimedia"));
        const QFileInfoList files = dir.entryInfoList(QDir::Files, QDir::Name);
        for (const QFileInfo& fi : files) {
            if (!QLibrary::isLibrary(fi.absoluteFilePath()))
                continue;
            const QJsonObject meta = QPluginLoader(fi.absoluteFilePath()).metaData();
            if (meta.value(QLatin1String("IID")).toString() != QLatin1String("org.qt-project.Qt.QPlatformMediaPlugin"))
                continue;
            const QJsonArray keys = meta.value(QLatin1String("MetaData")).toObject().value(QLatin1String("Keys")).toArray();
            const QString key = keys.isEmpty() ? QString() : keys.first().toString();
            if (key.isEmpty() || std::any_of(out.cbegin(), out.cend(), [&](const MediaPlugin& p) { return p.key == key; }))
                continue;
            out.append({key, fi.absoluteFilePath()});
        }
    }
    return out;
}

// Decidido uma vez, antes do primeiro uso do Qt Multimedia (createPlatformAudioBackend chama primeiro).
const MediaBackendChoice& mediaBackend()
{
    static const MediaBackendChoice choice = [] {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0) && (defined(Q_OS_WIN) || defined(Q_OS_LINUX) || defined(Q_OS_DARWIN))
        const bool ffmpegFirst = true; // regra do Qt 6.5 nesses sistemas (o Android também define Q_OS_LINUX)
#else
        const bool ffmpegFirst = false;
#endif
        MediaBackendChoice c = chooseMediaBackend(mediaPluginsOnDisk(), qEnvironmentVariable("QT_MEDIA_BACKEND"), ffmpegFirst,
                                                  [](const MediaPlugin& p, QString* error) {
            QPluginLoader loader(p.file);
            const bool ok = loader.load(); // fica carregado: o Qt reaproveita a mesma biblioteca depois
            if (!ok && error)
                *error = loader.errorString();
            return ok;
        });
        if (!c.request.isEmpty())
            qputenv("QT_MEDIA_BACKEND", c.request.toUtf8());
        if (c.usable)
            qCInfo(lcAudioBackend).noquote() << "áudio do Qt:" << c.note;
        else
            qCWarning(lcAudioBackend).noquote() << "áudio do Qt indisponível:" << c.note;
        return c;
    }();
    return choice;
}

QString backendUnavailable()
{
    return QCoreApplication::translate("flippad::AudioBackend", "o sistema de som do Qt não carregou neste aparelho");
}

class QtOutput : public AudioOutput {
public:
    static constexpr qint64 kBufferUs = 80'000;
    explicit QtOutput(qint64 bufferUs = kBufferUs) : bufferUs_(bufferUs) {}
    bool available() const override { return mediaBackend().usable && !QMediaDevices::defaultAudioOutput().isNull(); }
    QString unavailableReason() const override
    {
        if (!mediaBackend().usable)
            return backendUnavailable();
        return available() ? QString() : QCoreApplication::translate("flippad::AudioBackend", "nenhuma saída de som encontrada");
    }
    // Modo "empurrar": um temporizador de 10 ms escreve no dispositivo o espaço livre, com as amostras do mixer. (O modo
    // "puxar" do QAudioSink parou depois do primeiro buffer no PulseAudio do Qt 6.4 em nossos testes; empurrar funciona
    // nas versões de 6.2 a 6.5 usadas pelos pacotes.)
    bool start(media::AudioMixer* mixer) override
    {
        stop();
        if (!mediaBackend().usable)
            return false;
        const QAudioDevice device = QMediaDevices::defaultAudioOutput();
        if (device.isNull())
            return false;
        const QAudioFormat preferred = device.preferredFormat();
        QAudioFormat fmt;
        fmt.setSampleRate(preferred.sampleRate() > 0 ? preferred.sampleRate() : 48000);
        fmt.setChannelCount(std::clamp(preferred.channelCount(), 1, 2));
        fmt.setSampleFormat(QAudioFormat::Int16);
        if (!device.isFormatSupported(fmt)) {
            fmt.setSampleFormat(QAudioFormat::Float);
            if (!device.isFormatSupported(fmt))
                fmt = preferred;
        }
        if (fmt.sampleFormat() != QAudioFormat::Int16 && fmt.sampleFormat() != QAudioFormat::Float)
            return false;
        rate_ = fmt.sampleRate();
        channels_ = fmt.channelCount();
        float_ = fmt.sampleFormat() == QAudioFormat::Float;
        mixer_ = mixer;
        mixer->setOutputFormat(rate_, channels_);
        sink_ = std::make_unique<QAudioSink>(device, fmt);
        sink_->setBufferSize(fmt.bytesForDuration(bufferUs_)); // de fábrica ~80 ms: atraso pequeno e sem falhas
        io_ = sink_->start();
        if (!io_ || sink_->error() != QAudio::NoError) {
            stop();
            return false;
        }
        feed();
        timer_ = std::make_unique<QTimer>();
        timer_->setTimerType(Qt::PreciseTimer);
        QObject::connect(timer_.get(), &QTimer::timeout, timer_.get(), [this] { feed(); });
        timer_->start(10);
        return true;
    }
    void stop() override
    {
        timer_.reset();
        if (sink_) {
            sink_->stop();
            sink_.reset();
        }
        io_ = nullptr;
        mixer_ = nullptr;
    }
    bool running() const override { return sink_ != nullptr; }
    qint64 playedUs() const override { return sink_ ? sink_->processedUSecs() : 0; }
    qint64 latencyUs() const override { return bufferUs_; } // conhecido antes de começar: o buffer que pedimos
    int sampleRate() const override { return rate_; }
    int channels() const override { return channels_; }

private:
    void feed()
    {
        if (!sink_ || !io_ || !mixer_)
            return;
        const int bytesPerFrame = channels_ * (float_ ? 4 : 2);
        const qint64 frames = sink_->bytesFree() / bytesPerFrame;
        if (frames <= 0)
            return;
        samples_.resize(size_t(frames * channels_));
        mixer_->render(samples_.data(), frames);
        if (!float_) {
            io_->write(reinterpret_cast<const char*>(samples_.data()), frames * bytesPerFrame);
        } else {
            floats_.resize(samples_.size());
            for (size_t i = 0; i < samples_.size(); ++i)
                floats_[i] = float(samples_[i]) / 32768.f;
            io_->write(reinterpret_cast<const char*>(floats_.data()), frames * bytesPerFrame);
        }
    }

    qint64 bufferUs_;
    std::unique_ptr<QAudioSink> sink_;
    std::unique_ptr<QTimer> timer_;
    QIODevice* io_ = nullptr;
    media::AudioMixer* mixer_ = nullptr;
    std::vector<qint16> samples_;
    std::vector<float> floats_;
    bool float_ = false;
    int rate_ = 48000;
    int channels_ = 2;
};

class QtInput : public AudioInput {
public:
    bool available() const override { return mediaBackend().usable && !QMediaDevices::defaultAudioInput().isNull(); }
    QString unavailableReason() const override
    {
        if (!mediaBackend().usable)
            return backendUnavailable();
        return available() ? QString() : QCoreApplication::translate("flippad::AudioBackend", "nenhum microfone encontrado");
    }
    bool start(QString* why) override
    {
        if (!mediaBackend().usable) {
            if (why)
                *why = backendUnavailable();
            return false;
        }
#ifdef FLIPPAD_HAS_PERMISSIONS
        const QMicrophonePermission permission;
        switch (qApp->checkPermission(permission)) {
        case Qt::PermissionStatus::Undetermined:
            qApp->requestPermission(permission, [](const QPermission&) {});
            if (why)
                *why = QCoreApplication::translate("flippad::AudioBackend", "Permita o uso do microfone e toque em Gravar de novo.");
            return false;
        case Qt::PermissionStatus::Denied:
            if (why)
                *why = QCoreApplication::translate("flippad::AudioBackend",
                                                   "O FlipPad não tem permissão para usar o microfone (ajuste nas configurações do aparelho).");
            return false;
        case Qt::PermissionStatus::Granted:
            break;
        }
#endif
        const QAudioDevice device = QMediaDevices::defaultAudioInput();
        if (device.isNull()) {
            if (why)
                *why = unavailableReason();
            return false;
        }
        QAudioFormat fmt;
        fmt.setSampleRate(device.preferredFormat().sampleRate() > 0 ? device.preferredFormat().sampleRate() : 48000);
        fmt.setChannelCount(1);
        fmt.setSampleFormat(QAudioFormat::Int16);
        if (!device.isFormatSupported(fmt))
            fmt.setSampleFormat(QAudioFormat::Float);
        float_ = fmt.sampleFormat() == QAudioFormat::Float;
        pcm_ = media::PcmAudio();
        pcm_.sampleRate = fmt.sampleRate();
        pcm_.channels = 1;
        source_ = std::make_unique<QAudioSource>(device, fmt);
        io_ = source_->start();
        if (!io_) {
            source_.reset();
            if (why)
                *why = QCoreApplication::translate("flippad::AudioBackend", "o microfone não pôde ser aberto");
            return false;
        }
        QObject::connect(io_, &QIODevice::readyRead, io_, [this] { pull(); });
        return true;
    }
    void stop() override
    {
        if (!source_)
            return;
        pull();
        source_->stop();
        source_.reset();
        io_ = nullptr;
    }
    bool running() const override { return source_ != nullptr; }
    media::PcmAudio take() override
    {
        media::PcmAudio out = std::move(pcm_);
        pcm_ = media::PcmAudio();
        return out;
    }
    qint64 recordedUs() const override { return pcm_.durationUs(); }
    float level() const override { return level_; }

private:
    void pull()
    {
        if (!io_)
            return;
        const QByteArray bytes = io_->readAll();
        std::vector<qint16> samples;
        if (float_) {
            const float* f = reinterpret_cast<const float*>(bytes.constData());
            for (qsizetype i = 0; i < bytes.size() / 4; ++i)
                samples.push_back(qint16(std::clamp(std::lround(f[i] * 32767.f), -32768L, 32767L)));
        } else {
            const qint16* s = reinterpret_cast<const qint16*>(bytes.constData());
            samples.assign(s, s + bytes.size() / 2);
        }
        int peak = 0;
        for (qint16 v : samples)
            peak = std::max(peak, std::abs(int(v)));
        level_ = float(peak) / 32768.f;
        if (pcm_.durationUs() < 15LL * 60 * 1'000'000)
            media::appendDownmixed(pcm_, samples.data(), qint64(samples.size()), 1);
    }

    std::unique_ptr<QAudioSource> source_;
    QIODevice* io_ = nullptr;
    media::PcmAudio pcm_;
    bool float_ = false;
    float level_ = 0;
};

class QtDecoder : public AudioDecoder {
public:
    // Sem notícia do decodificador por este tempo, a leitura falha com aviso (antes ficava "lendo" para sempre).
    static constexpr int kStallMs = 20'000;

    QtDecoder()
    {
        watchdog_.setSingleShot(true);
        watchdog_.setInterval(kStallMs);
        QObject::connect(&watchdog_, &QTimer::timeout, &watchdog_, [this] {
            finish(QCoreApplication::translate("flippad::AudioBackend", "o decodificador de áudio do sistema não respondeu"));
        });
    }
    bool available() const override { return mediaBackend().usable; }
    void decode(const QByteArray& data, const QString& format, qint64 maxDurationUs, Done done) override
    {
        cancel();
        if (!mediaBackend().usable) {
            done(std::nullopt, backendUnavailable());
            return;
        }
        file_ = std::make_unique<QTemporaryFile>(QStringLiteral("flippad-audio-XXXXXX.") + format);
        if (!file_->open() || file_->write(data) != data.size()) {
            file_.reset();
            done(std::nullopt, QCoreApplication::translate("flippad::AudioBackend", "não foi possível preparar o arquivo temporário"));
            return;
        }
        file_->flush();
        pcm_ = media::PcmAudio();
        max_ = maxDurationUs;
        done_ = std::move(done);
        decoder_ = std::make_unique<QAudioDecoder>();
        QAudioDecoder* d = decoder_.get();
        QObject::connect(d, &QAudioDecoder::bufferReady, d, [this] { onBuffer(); });
        QObject::connect(d, &QAudioDecoder::finished, d, [this] { finish(std::nullopt); });
        QObject::connect(d, qOverload<QAudioDecoder::Error>(&QAudioDecoder::error), d,
                         [this](QAudioDecoder::Error) { finish(decoder_ ? decoder_->errorString() : QString()); });
        if (!d->isSupported()) { // backend sem decodificador: start() não faria nada e não avisaria
            QTimer::singleShot(0, d, [this] {
                finish(QCoreApplication::translate("flippad::AudioBackend", "este aparelho não tem decodificador para este formato"));
            });
            return;
        }
        d->setSource(QUrl::fromLocalFile(file_->fileName()));
        watchdog_.start();
        d->start();
    }
    void cancel() override
    {
        watchdog_.stop();
        if (decoder_) {
            QAudioDecoder* d = decoder_.release();
            d->disconnect();
            d->stop();
            d->deleteLater(); // pode estar dentro de um sinal dele
        }
        file_.reset();
        done_ = nullptr;
    }

private:
    void onBuffer()
    {
        if (!decoder_)
            return;
        watchdog_.start(); // deu sinal de vida: o prazo recomeça
        const QAudioBuffer b = decoder_->read();
        const QAudioFormat f = b.format();
        const int ch = f.channelCount();
        if (ch <= 0 || f.sampleRate() <= 0)
            return;
        if (pcm_.sampleRate == 0)
            pcm_.sampleRate = f.sampleRate();
        const qint64 frames = b.frameCount();
        std::vector<qint16> s(size_t(frames * ch));
        switch (f.sampleFormat()) {
        case QAudioFormat::Int16: std::copy_n(b.constData<qint16>(), s.size(), s.begin()); break;
        case QAudioFormat::Int32:
            for (size_t i = 0; i < s.size(); ++i)
                s[i] = qint16(b.constData<qint32>()[i] >> 16);
            break;
        case QAudioFormat::Float:
            for (size_t i = 0; i < s.size(); ++i)
                s[i] = qint16(std::clamp(std::lround(b.constData<float>()[i] * 32767.f), -32768L, 32767L));
            break;
        case QAudioFormat::UInt8:
            for (size_t i = 0; i < s.size(); ++i)
                s[i] = qint16((int(b.constData<quint8>()[i]) - 128) * 256);
            break;
        default: return;
        }
        media::appendDownmixed(pcm_, s.data(), frames, ch);
        if (pcm_.durationUs() > max_)
            finish(QCoreApplication::translate("flippad::AudioBackend", "áudio longo demais (o máximo é %1 minutos)").arg(max_ / 60'000'000));
    }
    void finish(std::optional<QString> error)
    {
        if (!done_)
            return;
        Done done = std::move(done_);
        done_ = nullptr;
        media::PcmAudio pcm = std::move(pcm_);
        cancel();
        if (error)
            done(std::nullopt, error->isEmpty() ? QCoreApplication::translate("flippad::AudioBackend", "formato não suportado") : *error);
        else if (pcm.isEmpty())
            done(std::nullopt, QCoreApplication::translate("flippad::AudioBackend", "o arquivo não tem áudio que este aparelho decodifique"));
        else
            done(std::move(pcm), QString());
    }

    QTimer watchdog_;
    std::unique_ptr<QAudioDecoder> decoder_;
    std::unique_ptr<QTemporaryFile> file_;
    media::PcmAudio pcm_;
    qint64 max_ = 0;
    Done done_;
};
#endif

} // namespace

QString audioBackendNote()
{
#ifdef FLIPPAD_HAS_MULTIMEDIA
    return mediaBackend().note;
#else
    return QStringLiteral("compilado sem Qt Multimedia");
#endif
}

QString audioDecoderNote()
{
#if defined(FLIPPAD_HAS_FFMPEG)
    return QStringLiteral("FFmpeg %1 (FLAC, AAC, M4A, AC3, CAF)").arg(ffmpegVersionText());
#elif defined(FLIPPAD_HAS_MULTIMEDIA)
    return QStringLiteral("Qt Multimedia (%1)").arg(mediaBackend().usable ? QStringLiteral("disponível") : QStringLiteral("indisponível"));
#else
    return QStringLiteral("nenhum (só os formatos próprios: MP3, MP2, WAV, AIFF, CAF)");
#endif
}

std::unique_ptr<AudioDecoder> createPlatformAudioDecoder()
{
#if defined(FLIPPAD_HAS_FFMPEG)
    // Mega Update: no computador, o decodificador "da plataforma" é o FFmpeg que já vem com o FlipPad (o mesmo em Windows,
    // Linux e macOS, e com AC3 e CAF), em vez do Qt Multimedia, que depende do que o sistema tem instalado.
    std::shared_ptr<MediaBackend> ffmpeg(createFfmpegBackend(false));
    return std::make_unique<OwnAudioDecoder>([ffmpeg](const QByteArray& data, const QString&, qint64 max, QString* error,
                                                      const std::atomic<bool>* cancel) {
        return ffmpeg->decodeAudio(data, max, error, cancel);
    });
#elif defined(FLIPPAD_HAS_MULTIMEDIA)
    mediaBackend(); // escolhe (e, se preciso, troca) o backend ANTES de qualquer uso do Qt Multimedia
    return std::make_unique<QtDecoder>();
#else
    return std::make_unique<NullDecoder>();
#endif
}

std::unique_ptr<AudioOutput> createPlatformAudioOutput(qint64 bufferUs)
{
#ifdef FLIPPAD_HAS_MULTIMEDIA
    mediaBackend();
    return std::make_unique<QtOutput>(bufferUs);
#else
    Q_UNUSED(bufferUs)
    return std::make_unique<NullOutput>();
#endif
}

AudioBackend createPlatformAudioBackend()
{
    AudioBackend b;
#ifdef FLIPPAD_HAS_MULTIMEDIA
    mediaBackend(); // escolhe (e, se preciso, troca) o backend ANTES de qualquer uso do Qt Multimedia
    b.output = std::make_unique<QtOutput>();
    b.input = std::make_unique<QtInput>();
#else
    b.output = std::make_unique<NullOutput>();
    b.input = std::make_unique<NullInput>();
#endif
    b.decoder = createPlatformAudioDecoder();
    return b;
}

} // namespace flippad
