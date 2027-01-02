#pragma once
#include <QtGlobal>

namespace flippad {

// Identificadores estáveis: nunca são reutilizados dentro de um documento e não
// mudam quando quadros/camadas são reordenados, inseridos ou removidos.
using FrameId = quint64;
using LayerId = quint64;
using StrokeId = quint64;
using ContentId = quint64; // identifica uma versão IMUTÁVEL do conteúdo de uma célula

inline constexpr FrameId kInvalidFrameId = 0;
inline constexpr LayerId kInvalidLayerId = 0;
inline constexpr StrokeId kInvalidStrokeId = 0;
inline constexpr ContentId kInvalidContentId = 0;

} // namespace flippad
