#include "domain/Stroke.h"

#include <algorithm>
#include <cmath>

namespace flippad {

bool BrushSettings::hasDefaultExtras() const
{
    const BrushSettings d;
    return opacity == d.opacity && engine == d.engine && shape == d.shape && hardness == d.hardness && spacing == d.spacing &&
           angle == d.angle && roundness == d.roundness && pressureSize == d.pressureSize &&
           pressureOpacity == d.pressureOpacity && tiltAngle == d.tiltAngle && tiltSize == d.tiltSize && grain == d.grain &&
           strength == d.strength && (tool == ToolType::Brush || tool == ToolType::Eraser);
}

float BrushSettings::sizeFactor(float pressure, float tiltX, float tiltY) const
{
    float f = 1.f;
    if (pressureSensitive)
        f = 1.f - std::clamp(pressureSize, 0.f, 1.f) * (1.f - std::clamp(pressure, 0.f, 1.f));
    if (tiltSize > 0.f) {
        const float tilt = std::min(90.f, std::sqrt(tiltX * tiltX + tiltY * tiltY));
        f *= 1.f + tiltSize * tilt / 90.f;
    }
    return f;
}

float BrushSettings::maxRadius() const
{
    float r = std::max(0.25f, width * 0.5f * (1.f + std::max(0.f, tiltSize)));
    if (shape == BrushShape::Square)
        r *= 1.4143f; // o canto do quadrado
    return r;
}

double BrushSettings::boundsMargin() const
{
    if (engine == BrushEngine::Classic)
        return std::max(0.5f, width) * 0.5 + 3.0; // a margem histórica do motor clássico (não muda: rasters antigos iguais)
    return double(maxRadius()) + 3.0;
}

} // namespace flippad
