#pragma once
// Áudio falso para os testes (relógio, amostras e decodificador controlados pelo teste). Usado por tst_import e
// tst_audioarea.
#include <QFile>
#include <QTemporaryDir>
#include <QTimer>

#include "app/AudioBackend.h"
#include "media/AudioCodec.h"
#include "media/AudioMixer.h"

namespace {

using namespace flippad;

// --- áudio falso: relógio e amostras controlados pelo teste ----------------------------------------------------------
struct FakeAudio {
    bool outputAvailable = true;
    bool inputAvailable = true;
    bool decoderAvailable = true;
    // saída
    bool running = false;
    int starts = 0;
    qint64 played = 0;          // o teste avança
    qint64 seekAtStart = -1;    // posição do mixer no último start
    media::AudioMixer* mixer = nullptr;
    // entrada
    bool recording = false;
    media::PcmAudio captured;
    // decodificador (assíncrono como o de verdade: entrega no próximo ciclo de eventos)
    int decodes = 0;
};

class FakeOutput : public AudioOutput {
public:
    explicit FakeOutput(FakeAudio* a) : a_(a) {}
    bool available() const override { return a_->outputAvailable; }
    QString unavailableReason() const override { return QStringLiteral("sem saída (teste)"); }
    bool start(media::AudioMixer* m) override
    {
        a_->running = true;
        ++a_->starts;
        a_->played = 0;
        a_->mixer = m;
        m->setOutputFormat(8000, 2);
        a_->seekAtStart = m->position();
        return true;
    }
    void stop() override { a_->running = false; }
    bool running() const override { return a_->running; }
    qint64 playedUs() const override { return a_->played; }
    int sampleRate() const override { return 8000; }
    int channels() const override { return 2; }

private:
    FakeAudio* a_;
};

class FakeInput : public AudioInput {
public:
    explicit FakeInput(FakeAudio* a) : a_(a) {}
    bool available() const override { return a_->inputAvailable; }
    QString unavailableReason() const override { return QStringLiteral("sem microfone (teste)"); }
    bool start(QString*) override { a_->recording = true; a_->captured = media::PcmAudio(); return true; }
    void stop() override { a_->recording = false; }
    bool running() const override { return a_->recording; }
    media::PcmAudio take() override { media::PcmAudio p = std::move(a_->captured); a_->captured = media::PcmAudio(); return p; }
    qint64 recordedUs() const override { return a_->captured.durationUs(); }
    float level() const override { return 0.5f; }

private:
    FakeAudio* a_;
};

class FakeDecoder : public AudioDecoder {
public:
    explicit FakeDecoder(FakeAudio* a) : a_(a) {}
    bool available() const override { return a_->decoderAvailable; }
    void decode(const QByteArray& data, const QString& format, qint64 max, Done done) override
    {
        ++a_->decodes;
        QTimer::singleShot(0, [data, format, max, done] {
            // "decodifica" um formato da plataforma (FLAC, M4A, AAC) como 0,5 s de som constante, estéreo a 44,1 kHz
            // (V.3.1: o MP3 é do próprio FlipPad e não passa mais por aqui)
            if (format == QLatin1String("flac") || format == QLatin1String("m4a") || format == QLatin1String("aac")) {
                media::PcmAudio p;
                p.sampleRate = 44100;
                p.channels = 2;
                p.samples.assign(44100, qint16(1000));
                done(std::move(p), QString());
                return;
            }
            QString error;
            auto pcm = media::decodeOwn(format, data, max, &error);
            done(pcm ? std::optional<media::PcmAudio>(std::move(*pcm)) : std::nullopt, error);
        });
    }
    void cancel() override {}

private:
    FakeAudio* a_;
};

inline AudioBackend fakeBackend(FakeAudio* a)
{
    AudioBackend b;
    b.output = std::make_unique<FakeOutput>(a);
    b.input = std::make_unique<FakeInput>(a);
    b.decoder = std::make_unique<FakeDecoder>(a);
    return b;
}

inline media::PcmAudio ramp(int rate, double seconds)
{
    media::PcmAudio p;
    p.sampleRate = rate;
    p.channels = 1;
    for (qint64 i = 0; i < qint64(rate * seconds); ++i)
        p.samples.push_back(qint16(i % 30000));
    return p;
}

inline QString writeWav(const QTemporaryDir& dir, const QString& name, const media::PcmAudio& pcm)
{
    const QString path = dir.filePath(name);
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(media::encodeWav(pcm));
    return path;
}

} // namespace
