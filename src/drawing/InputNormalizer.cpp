#include "drawing/InputNormalizer.h"

#include <QPointingDevice>

namespace flippad {

InputSample InputNormalizer::fromMouse(const QMouseEvent& event, const QPointF& canvasPos)
{
    InputSample s;
    s.position = canvasPos;
    s.device = InputDevice::Mouse;
    s.hasPressure = false; // mouse não tem pressão: o motor usa o valor padrão (1)
    s.timestampMs = qint64(event.timestamp());
    return s;
}

InputSample InputNormalizer::fromTablet(const QTabletEvent& event, const QPointF& canvasPos)
{
    InputSample s;
    s.position = canvasPos;
    s.device = event.pointerType() == QPointingDevice::PointerType::Eraser ? InputDevice::StylusEraser
                                                                           : InputDevice::Stylus;
    s.pressure = float(qBound(0.0, double(event.pressure()), 1.0));
    s.hasPressure = true;
    s.tiltX = float(event.xTilt());
    s.tiltY = float(event.yTilt());
    s.timestampMs = qint64(event.timestamp());
    return s;
}

InputSample InputNormalizer::fromTouch(const QEventPoint& point, const QPointF& canvasPos)
{
    InputSample s;
    s.position = canvasPos;
    s.device = InputDevice::Touch;
    s.hasPressure = false; // a pressão de toque varia muito entre telas: ignorada de propósito
    s.timestampMs = qint64(point.timestamp());
    return s;
}

} // namespace flippad
