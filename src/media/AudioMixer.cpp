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

void AudioMixer::setVoices(std::vector<MixVoice> voices)
{
    std::lock_guard<std::mutex> lock(mutex_);
    voices_ = std::move(voices);
}

int AudioMixer::voiceCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return int(voices_.size());
}

qint64 clipStartUs(const AudioClip& clip, const QList<int>& holds, int fps)
{
    return frameStartUs(holds, std::min<int>(clip.startFrame, int(holds.size())), fps) + clip.offsetUs;
}

std::vector<MixVoice> voicesFor(const AudioArrangement& arrangement, const QList<int>& holds, int fps,
                                const std::function<std::shared_ptr<const PcmAudio>(const QString&)>& pcmFor)
{
    std::vector<MixVoice> voices;
    for (const AudioClip& clip : arrangement.clips) {
        const auto lane = std::find_if(arrangement.lanes.cbegin(), arrangement.lanes.cend(),
                                       [&](const AudioLane& l) { return l.id == clip.laneId; });
        if (lane == arrangement.lanes.cend() || !laneAudible(arrangement, *lane))
            continue;
        std::shared_ptr<const PcmAudio> pcm = pcmFor(clip.assetId);
        if (!pcm || pcm->isEmpty())
            continue;
        AudioWindow window{clipStartUs(clip, holds, fps), clip.trimStartUs, clip.lengthUs()};
        qint64 skipped = 0;
        if (window.startUs < 0) { // começa antes da animação: o trecho anterior a 0 não toca
            skipped = -window.startUs;
            if (skipped >= window.lengthUs)
                continue;
            window.trimStartUs += skipped;
            window.lengthUs -= skipped;
            window.startUs = 0;
        }
        voices.push_back(MixVoice{std::move(pcm), window, lane->volume, clip, skipped});
    }
    return voices;
}

void AudioMixer::mixVoice(const PcmAudio& src, const AudioWindow& window, float gain, const AudioClip* clip,
                          qint64 envelopeOffsetUs, qint64 frames)
{
    const qint64 srcFrames = src.frames();
    if (srcFrames <= 0)
        return;
    const qint64 bufferStartUs = positionFrames_ * 1'000'000 / rate_;
    const qint64 bufferEndUs = (positionFrames_ + frames) * 1'000'000 / rate_;
    if (bufferEndUs < window.startUs || bufferStartUs >= window.endUs())
        return; // nada desta voz neste bloco
    const double step = double(src.sampleRate) / double(rate_); // quadros da fonte por quadro de saída
    const qint64 windowStartFrame = window.startUs * rate_ / 1'000'000;
    for (qint64 i = 0; i < frames; ++i) {
        const qint64 outFrame = positionFrames_ + i;
        // instante da animação desta amostra -> posição (fracionária) no arquivo
        const qint64 us = outFrame * 1'000'000 / rate_;
        if (us < window.startUs || us >= window.endUs())
            continue;
        const double srcPos = double(window.trimStartUs) * src.sampleRate / 1e6 + double(outFrame - windowStartFrame) * step;
        const qint64 s0 = qint64(std::floor(srcPos));
        if (s0 < 0 || s0 >= srcFrames)
            continue;
        const qint64 s1 = std::min(srcFrames - 1, s0 + 1);
        const double t = srcPos - double(s0);
        const double g = clip ? double(gain) * clipGainAt(*clip, envelopeOffsetUs + (us - window.startUs)) : double(gain);
        sounding_[size_t(i)] = 1;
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
            mix_[size_t(i * channels_ + c)] += float(v * g);
        }
    }
}

qint64 AudioMixer::render(qint16* out, qint64 frames)
{
    std::lock_guard<std::mutex> lock(mutex_);
    const size_t samples = size_t(frames * channels_);
    mix_.assign(samples, 0.f);
    sounding_.assign(size_t(frames), 0);
    if (pcm_ && !pcm_->isEmpty())
        mixVoice(*pcm_, window_, volume_, nullptr, 0, frames);
    for (const MixVoice& v : voices_) {
        if (v.pcm && !v.pcm->isEmpty())
            mixVoice(*v.pcm, v.window, v.gain, v.clip ? &*v.clip : nullptr, v.envelopeOffsetUs, frames);
    }
    for (size_t k = 0; k < samples; ++k)
        out[k] = qint16(std::clamp(std::lround(mix_[k]), -32768L, 32767L));
    positionFrames_ += frames;
    return std::count(sounding_.cbegin(), sounding_.cend(), quint8(1));
}

} // namespace flippad::media
