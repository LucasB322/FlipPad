#include "export/MediaBackend.h"

namespace flippad {

bool MediaCapabilities::supports(VideoContainer container, VideoCodec codec) const
{
    if (!encoderFor(codec))
        return false;
    // política do FlipPad: ProRes só em MOV (é o contêiner dele); MP4 fica com H.264 e HEVC
    if (codec == VideoCodec::ProRes && container != VideoContainer::Mov)
        return false;
    return combos.contains({container, codec});
}

bool MediaCapabilities::supports(VideoContainer container, VideoCodec codec, AudioCodec audio) const
{
    if (!supports(container, codec))
        return false;
    switch (audio) {
    case AudioCodec::None: return true;
    case AudioCodec::Aac: return aac && audioCombos.contains({container, audio});
    // PCM linear só no MOV: no MP4 não há forma padronizada e amplamente lida (players da Apple recusam)
    case AudioCodec::Pcm: return pcm && container == VideoContainer::Mov && audioCombos.contains({container, audio});
    }
    return false;
}

} // namespace flippad
