#pragma once
#include <atomic>
#include <functional>
#include <memory>

#include <QObject>

#include "app/AudioBackend.h"

class QThread;

namespace flippad {

// Decodificação numa thread de fundo: um MP3 de vários minutos leva alguns segundos num celular e a interface não pode
// parar. Por padrão usa os decodificadores próprios do FlipPad (media::decodeOwn: WAV, AIFF, CAF, MP1/MP2/MP3), que não
// dependem do Qt Multimedia e funcionam igual em toda plataforma; com outra função (ex.: o FFmpeg no computador) serve de
// decodificador da plataforma. `done` é chamado na thread da interface; cancelar (ou destruir) espera a thread terminar
// o bloco atual e descarta o resultado, de modo que nenhum `done` chega depois disso.
class OwnAudioDecoder : public AudioDecoder {
public:
    using DecodeFn = std::function<std::optional<media::PcmAudio>(const QByteArray& data, const QString& format,
                                                                  qint64 maxDurationUs, QString* error,
                                                                  const std::atomic<bool>* cancel)>;
    explicit OwnAudioDecoder(DecodeFn fn = {});
    ~OwnAudioDecoder() override;
    bool available() const override { return true; }
    void decode(const QByteArray& data, const QString& format, qint64 maxDurationUs, Done done) override;
    void cancel() override;

private:
    void deliver(quint64 generation, std::optional<media::PcmAudio> pcm, const QString& error);

    DecodeFn fn_;
    QObject receiver_; // vive na thread da interface: o resultado chega por ele (fila de eventos)
    QThread* worker_ = nullptr;
    std::shared_ptr<std::atomic<bool>> cancelled_;
    quint64 generation_ = 0;
    Done done_;
};

} // namespace flippad
