#pragma once
#include <memory>

#include <QString>

#include "export/MediaBackend.h"

namespace flippad {

// Adaptador FFmpeg (V.3 fase 8): implementa a porta MediaBackend com libavcodec/libavformat/libswscale/libswresample.
// É o ÚNICO lugar do FlipPad que inclui cabeçalhos do FFmpeg; o resto da exportação não sabe que ele existe.
//
// Capacidades: cada encoder candidato é ABERTO de verdade (um contexto pequeno) antes de ser oferecido; os que falham
// (ex.: NVENC sem placa NVIDIA, VideoToolbox fora da Apple) somem da interface. Ordem de preferência: os do sistema
// (VideoToolbox, Media Foundation, MediaCodec), depois os de software (libx264/libx265/OpenH264), depois os de GPU.
// ProRes: o da Apple (prores_videotoolbox) quando existe; o do próprio FFmpeg (prores_ks, implementação independente,
// sem licença da Apple) só se `allowSoftwareProRes` (opção de compilação FLIPPAD_PRORES_SOFTWARE).
std::unique_ptr<MediaBackend> createFfmpegBackend(bool allowSoftwareProRes);
QString ffmpegVersionText();

} // namespace flippad
