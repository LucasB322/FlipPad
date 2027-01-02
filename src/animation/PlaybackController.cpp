#include <memory>
#include <utility>

#include "animation/PlaybackController.h"

namespace flippad {
namespace {
constexpr qint64 kNsPerSecond = 1'000'000'000LL;
qint64 ceilDiv(qint64 a, qint64 b) { return (a + b - 1) / b; }
}

PlaybackController::PlaybackController(AnimationDocument* document, std::shared_ptr<IClock> clock, QObject* parent)
    : QObject(parent)
    , doc_(document)
    , clock_(std::move(clock))
{
    timer_.setSingleShot(true);
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, [this] { advanceTo(clock_->nowNs()); });

    // Trocar o FPS durante a reprodução: reancora no tick atual para não "pular".
    connect(doc_, &AnimationDocument::framesPerSecondChanged, this, [this](int fps) {
        if (!playing_)
            return;
        const qint64 now = clock_->nowNs();
        const qint64 current = tickAt(now);
        anchorAt(current, now);
        anchorFps_ = fps;
        scheduleNext();
    });
    // Qualquer mudança estrutural invalida o mapeamento tick -> quadro: pausa.
    const auto pauseOnStructure = [this] { pause(); };
    connect(doc_, &AnimationDocument::frameInserted, this, pauseOnStructure);
    connect(doc_, &AnimationDocument::frameRemoved, this, pauseOnStructure);
    connect(doc_, &AnimationDocument::frameMoved, this, pauseOnStructure);
    connect(doc_, &AnimationDocument::frameHoldChanged, this, pauseOnStructure);
    // Trocar o modo tocando: continua do quadro atual, indo para frente.
    connect(doc_, &AnimationDocument::playbackModeChanged, this, [this] {
        emit loopChanged(loop());
        if (!playing_)
            return;
        anchorAt(tickOfFrame(doc_->currentIndex()), clock_->nowNs());
        scheduleNext();
    });
}

void PlaybackController::setLoop(bool loop)
{
    if (loop == this->loop())
        return;
    doc_->setPlaybackMode(loop ? PlaybackMode::Loop : PlaybackMode::OneShot);
}

qint64 PlaybackController::cycleTicks() const
{
    const qint64 total = doc_->totalHoldCount();
    const int n = doc_->frameCount();
    if (doc_->playbackMode() != PlaybackMode::PingPong || n < 2)
        return total;
    return 2 * total - doc_->frameAt(0).holdCount() - doc_->frameAt(n - 1).holdCount();
}

int PlaybackController::frameIndexAtTick(qint64 tick) const
{
    const int n = doc_->frameCount();
    const qint64 total = doc_->totalHoldCount();
    tick = qMax<qint64>(0, tick);
    switch (doc_->playbackMode()) {
    case PlaybackMode::OneShot:
        return tick >= total ? n - 1 : frameIndexForTick(tick);
    case PlaybackMode::Loop:
        return frameIndexForTick(tick % total);
    case PlaybackMode::PingPong: {
        if (n < 2)
            return 0;
        qint64 t = tick % cycleTicks();
        if (t < total)
            return frameIndexForTick(t); // ida
        t -= total;                     // volta: n-2, n-3, ..., 1
        for (int i = n - 2; i >= 1; --i) {
            t -= doc_->frameAt(i).holdCount();
            if (t < 0)
                return i;
        }
        return 0;
    }
    }
    return 0;
}

qint64 PlaybackController::tickAt(qint64 nowNs) const
{
    const qint64 elapsed = qMax<qint64>(0, nowNs - anchorNs_);
    return anchorTick_ + (elapsed * anchorFps_) / kNsPerSecond;
}

qint64 PlaybackController::tickOfFrame(int index) const
{
    qint64 tick = 0;
    for (int i = 0; i < index && i < doc_->frameCount(); ++i)
        tick += doc_->frameAt(i).holdCount();
    return tick;
}

int PlaybackController::frameIndexForTick(qint64 tick) const
{
    qint64 accumulated = 0;
    for (int i = 0; i < doc_->frameCount(); ++i) {
        accumulated += doc_->frameAt(i).holdCount();
        if (tick < accumulated)
            return i;
    }
    return doc_->frameCount() - 1;
}

void PlaybackController::anchorAt(qint64 tick, qint64 nowNs)
{
    anchorTick_ = tick;
    anchorNs_ = nowNs;
    anchorFps_ = doc_->framesPerSecond();
    lastTick_ = tick;
}

void PlaybackController::play()
{
    if (playing_)
        return;
    int start = doc_->currentIndex();
    if (!loop() && doc_->frameCount() > 1 && start == doc_->frameCount() - 1)
        start = 0; // sem loop e parado no fim: recomeça do início

    anchorAt(tickOfFrame(start), clock_->nowNs());
    skippedTicks_ = 0;
    playing_ = true;
    emit playingChanged(true);
    if (start != doc_->currentIndex())
        doc_->setCurrentIndex(start);
    scheduleNext();
}

void PlaybackController::pause()
{
    if (!playing_)
        return;
    playing_ = false;
    timer_.stop();
    emit playingChanged(false);
}

void PlaybackController::toggle()
{
    if (playing_)
        pause();
    else
        play();
}

void PlaybackController::rewind()
{
    if (playing_) {
        anchorAt(0, clock_->nowNs());
        doc_->setCurrentIndex(0);
        scheduleNext();
    } else {
        doc_->setCurrentIndex(0);
    }
}

void PlaybackController::advanceTo(qint64 nowNs)
{
    if (!playing_)
        return;

    const qint64 total = doc_->totalHoldCount();
    const qint64 rawTick = tickAt(nowNs);

    if (!loop() && rawTick >= total) { // One Shot: fim da animação
        doc_->setCurrentIndex(doc_->frameCount() - 1);
        pause();
        return;
    }

    if (rawTick - lastTick_ > 1)
        skippedTicks_ += quint64(rawTick - lastTick_ - 1);
    lastTick_ = rawTick;

    const int index = frameIndexAtTick(rawTick);
    if (index != doc_->currentIndex())
        doc_->setCurrentIndex(index);
    scheduleNext();
}

void PlaybackController::scheduleNext()
{
    const qint64 now = clock_->nowNs();
    const qint64 tick = tickAt(now);
    const qint64 nextNs = anchorNs_ + ceilDiv((tick + 1 - anchorTick_) * kNsPerSecond, anchorFps_);
    const qint64 delayMs = ceilDiv(qMax<qint64>(0, nextNs - now), 1'000'000LL);
    timer_.start(int(qBound<qint64>(1LL, delayMs, 1000LL)));
}

} // namespace flippad
