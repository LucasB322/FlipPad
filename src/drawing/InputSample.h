#pragma once
#include <QPointF>
#include <QtGlobal>

namespace flippad {

enum class InputDevice : quint8 { Mouse, Touch, Stylus, StylusEraser };

// Entrada normalizada: o motor de desenho só conhece esta estrutura, nunca
// eventos de uma plataforma específica. A posição já está em pixels do canvas.
struct InputSample {
    QPointF position;
    float pressure = 1.f;   // 0..1; só vale quando hasPressure == true
    float tiltX = 0.f;      // graus
    float tiltY = 0.f;
    qint64 timestampMs = 0;
    InputDevice device = InputDevice::Mouse;
    bool hasPressure = false; // o dispositivo informou pressão de verdade?
};

} // namespace flippad
