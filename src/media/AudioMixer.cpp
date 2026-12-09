#include "media/AudioMixer.h"

#include <algorithm>
#include <cmath>

namespace flippad::media {

qint64 frameStartUs(const QList<int>& holds, int index, int fps)
{
    qint64 ticks = 0;
    const int n = std::min<int>(index, int(holds.size()));
    for (int i = 0; i < n; ++i)
        ticks += holds[i];
    if (index > n)
        ticks += index - n; // quadros além da lista contam 1 tick (não acontece no uso normal)
    return ticks * 1'000'000 / std::max(1, fps);
}

int frameAtUs(const QList<int>& holds, qint64 us, int fps)
{
    if (holds.isEmpty())
        return 0;
    const qint64 tick = std::max<qint64>(0, us) * std::max(1, fps) / 1'000'000;
    qint64 acc = 0;
    for (int i = 0; i < holds.size(); ++i) {
        acc += holds[i];
        if (tick < acc)
            return i;
    }
    return int(holds.size()) - 1;
}

void AudioMixer::setSource(std::shared_ptr<const PcmAudio> pcm)
{
    std::lock_guard<std::mutex> lock(mutex_);
    pcm_ = std::move(pcm);
}

void AudioMixer::setWindow(const AudioWindow& window)
{
    std::lock_guard<std::mutex> lock(mutex_);
    window_ = window;
}

void AudioMixer::setVolume(float volume)
{
    std::lock_guard<std::mutex> lock(mutex_);
    volume_ = std::isfinite(volume) ? std::clamp(volume, 0.f, 4.f) : 1.f;
}

void AudioMixer::setOutputFormat(int sampleRate, int channels)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const qint64 us = rate_ > 0 ? positionFrames_ * 1'000'000 / rate_ : 0;
    rate_ = std::clamp(sampleRate, 1000, 384000);
    channels_ = std::clamp(channels, 1, 8);
    positionFrames_ = us * rate_ / 1'000'000;
}

int AudioMixer::outputRate() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return rate_;
}

int AudioMixer::outputChannels() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return channels_;
}

void AudioMixer::seek(qint64 animationUs)
{
    std::lock_guard<std::mutex> lock(mutex_);
    positionFrames_ = std::max<qint64>(0, animationUs) * rate_ / 1'000'000;
}

qint64 AudioMixer::position() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return positionFrames_ * 1'000'000 / rate_;
}

qint64 AudioMixer::render(qint16* out, qint64 frames)
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::fill(out, out + frames * channels_, qint16(0));
    qint64 audible = 0;
    if (!pcm_ || pcm_->isEmpty()) {
        positionFrames_ += frames;
        return 0;
    }
    const PcmAudio& src = *pcm_;
    const qint64 srcFrames = src.frames();
    const double step = double(src.sampleRate) / double(rate_); // quadros da fonte por quadro de saída
    const float gain = volume_;
    for (qint64 i = 0; i < frames; ++i) {
        const qint64 outFrame = positionFrames_ + i;
        // instante da animação desta amostra -> posição (fracionária) no arquivo
        const qint64 us = outFrame * 1'000'000 / rate_;
        if (us < window_.startUs || us >= window_.endUs())
            continue;
        const double srcPos = double(window_.trimStartUs) * src.sampleRate / 1e6 + double(outFrame - window_.startUs * rate_ / 1'000'000) * step;
        const qint64 s0 = qint64(std::floor(srcPos));
        if (s0 < 0 || s0 >= srcFrames)
            continue;
        const qint64 s1 = std::min(srcFrames - 1, s0 + 1);
        const double t = srcPos - double(s0);
        ++audible;
        for (int c = 0; c < channels_; ++c) {
            const int sc = std::min(c, src.channels - 1); // mono -> todos os canais; estéreo -> 1:1 (extras repetem o último)
            double v;
            if (channels_ == 1 && src.channels == 2) { // estéreo -> mono: média
                const double a = (src.samples[size_t(s0 * 2)] + src.samples[size_t(s0 * 2 + 1)]) * 0.5;
                const double b = (src.samples[size_t(s1 * 2)] + src.samples[size_t(s1 * 2 + 1)]) * 0.5;
                v = a + (b - a) * t;
            } else {
                const double a = src.samples[size_t(s0 * src.channels + sc)];
                const double b = src.samples[size_t(s1 * src.channels + sc)];
                v = a + (b - a) * t;
            }
            v *= gain;
            out[i * channels_ + c] = qint16(std::clamp(std::lround(v), -32768L, 32767L));
        }
    }
    positionFrames_ += frames;
    return audible;
}

} // namespace flippad::media
