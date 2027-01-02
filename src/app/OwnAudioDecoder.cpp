#include "app/OwnAudioDecoder.h"

#include <QMetaObject>
#include <QThread>

#include "media/AudioCodec.h"

namespace flippad {

OwnAudioDecoder::OwnAudioDecoder(DecodeFn fn)
    : fn_(fn ? std::move(fn) : DecodeFn([](const QByteArray& data, const QString& format, qint64 max, QString* error,
                                           const std::atomic<bool>* cancel) {
        return media::decodeOwn(format, data, max, error, cancel);
    }))
{
}

OwnAudioDecoder::~OwnAudioDecoder()
{
    cancel();
}

void OwnAudioDecoder::decode(const QByteArray& data, const QString& format, qint64 maxDurationUs, Done done)
{
    cancel();
    done_ = std::move(done);
    const quint64 generation = ++generation_;
    auto cancelled = std::make_shared<std::atomic<bool>>(false);
    cancelled_ = cancelled;
    worker_ = QThread::create([this, fn = fn_, data, format, maxDurationUs, generation, cancelled] {
        QString error;
        std::optional<media::PcmAudio> pcm = fn(data, format, maxDurationUs, &error, cancelled.get());
        if (cancelled->load())
            return;
        // receiver_ vive enquanto a thread existe: cancel() e o destrutor esperam a thread antes de seguir
        QMetaObject::invokeMethod(
            &receiver_,
            [this, generation, pcm = std::move(pcm), error]() mutable { deliver(generation, std::move(pcm), error); },
            Qt::QueuedConnection);
    });
    worker_->start();
}

void OwnAudioDecoder::cancel()
{
    ++generation_; // um resultado já enfileirado é descartado em deliver()
    done_ = nullptr;
    if (cancelled_)
        cancelled_->store(true);
    cancelled_.reset();
    if (worker_) {
        worker_->wait(); // a decodificação confere o cancelamento a cada bloco: a espera é curta
        delete worker_;
        worker_ = nullptr;
    }
}

void OwnAudioDecoder::deliver(quint64 generation, std::optional<media::PcmAudio> pcm, const QString& error)
{
    if (generation != generation_ || !done_)
        return;
    Done done = std::move(done_);
    done_ = nullptr;
    cancelled_.reset();
    if (worker_) {
        worker_->wait(); // já terminou (o resultado é a última coisa que ela faz)
        delete worker_;
        worker_ = nullptr;
    }
    done(std::move(pcm), error);
}

} // namespace flippad
