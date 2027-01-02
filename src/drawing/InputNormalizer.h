#pragma once
#include <QEventPoint>
#include <QMouseEvent>
#include <QTabletEvent>

#include "drawing/InputSample.h"

namespace flippad {

// Adaptadores dos eventos do Qt para InputSample. A posição no canvas é
// calculada por quem chama (o item de canvas conhece a escala da visualização).
class InputNormalizer {
public:
    static InputSample fromMouse(const QMouseEvent& event, const QPointF& canvasPos);
    static InputSample fromTablet(const QTabletEvent& event, const QPointF& canvasPos);
    static InputSample fromTouch(const QEventPoint& point, const QPointF& canvasPos);
};

} // namespace flippad
