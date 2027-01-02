#pragma once
#include <functional>
#include <memory>
#include <optional>

#include <QByteArray>
#include <QString>

#include "media/AudioCodec.h"
#include "media/AudioMixer.h"

namespace flippad {

// Peças de áudio que dependem da PLATAFORMA (Qt Multimedia): saída de som, microfone e o decodificador de MP3/FLAC/AAC/M4A.
// O AudioController só conhece estas interfaces; os testes usam versões falsas (relógio e amostras controlados) e o
// programa usa as do Qt Multimedia quando ele existe na compilação (sem ele: importa WAV/AIFF e guarda o áudio no projeto,
// mas não toca nem grava, e diz isso na interface).

class AudioOutput {
public:
    virtual ~AudioOutput() = default;
    virtual bool available() const = 0;
    virtual QString unavailableReason() const = 0;
    // Começa a puxar amostras do mixer (que já está na posição certa). O mixer vive enquanto a saída estiver ligada.
    virtual bool start(media::AudioMixer* mixer) = 0;
    virtual void stop() = 0;
    virtual bool running() const = 0;
    virtual qint64 playedUs() const = 0;  // tocado desde start() (o que já saiu do alto-falante, aproximado)
    virtual qint64 latencyUs() const { return 0; } // atraso estimado entre entregar a amostra e ela soar (buffer)
    virtual int sampleRate() const = 0;   // formato que o dispositivo usa (o mixer converte para ele)
    virtual int channels() const = 0;
};

class AudioInput {
public:
    virtual ~AudioInput() = default;
    virtual bool available() const = 0;
    virtual QString unavailableReason() const = 0;
    // Pode pedir permissão ao sistema (Android/iOS): devolve false com `why` se ainda não pode gravar.
    virtual bool start(QString* why) = 0;
    virtual void stop() = 0;
    virtual bool running() const = 0;
    virtual media::PcmAudio take() = 0;   // o que foi gravado até agora (e esvazia)
    virtual qint64 recordedUs() const = 0;
    virtual float level() const = 0;      // 0..1, pico recente (medidor)
};

class AudioDecoder {
public:
    using Done = std::function<void(std::optional<media::PcmAudio> pcm, QString error)>;
    virtual ~AudioDecoder() = default;
    virtual bool available() const = 0;
    // Decodifica em segundo plano e chama `done` na thread da interface. Uma decodificação por vez (a nova cancela a anterior).
    virtual void decode(const QByteArray& data, const QString& format, qint64 maxDurationUs, Done done) = 0;
    virtual void cancel() = 0;
};

struct AudioBackend {
    std::unique_ptr<AudioOutput> output;
    std::unique_ptr<AudioInput> input;
    std::unique_ptr<AudioDecoder> decoder;
};

// O da plataforma (Qt Multimedia, se presente na compilação; senão, peças "indisponíveis").
AudioBackend createPlatformAudioBackend();
// Só uma saída de som, com o buffer pedido: pequeno para efeitos (soam logo), grande para música (não falha se a tela engasgar).
std::unique_ptr<AudioOutput> createPlatformAudioOutput(qint64 bufferUs);
// Só o decodificador da plataforma (FFmpeg no computador; Qt Multimedia no celular): a biblioteca de sons usa um seu.
std::unique_ptr<AudioDecoder> createPlatformAudioDecoder();
bool platformHasMultimedia();
// Qual backend do Qt Multimedia está em uso e por quê (para o registro e o autoteste).
QString audioBackendNote();
// Quem decodifica FLAC/AAC/M4A/AC3/CAF comprimido neste aparelho (FFmpeg no computador; Qt Multimedia no celular).
QString audioDecoderNote();

} // namespace flippad
