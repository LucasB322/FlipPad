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
           strength == d.strength && (tool == ToolType::Brush || tool == ToolType::Eraser) && hasDefaultV3();
}

bool BrushSettings::hasDefaultV3() const
{
    const BrushSettings d;
    return scatter == d.scatter && sizeJitter == d.sizeJitter && opacityJitter == d.opacityJitter && angleJitter == d.angleJitter &&
           followPath == d.followPath && speedSize == d.speedSize && taperStart == d.taperStart && taperEnd == d.taperEnd &&
           flow == d.flow && pressureGrain == d.pressureGrain && pressureScatter == d.pressureScatter &&
           pressureRoundness == d.pressureRoundness && grainScale == d.grainScale && pressureCurve == d.pressureCurve &&
           tip == d.tip && blob == d.blob && animation == d.animation && material == d.material;
}

bool BrushSettings::linearPressure() const
{
    const auto& c = pressureCurve;
    return c[0] == c[1] && c[2] == c[3];
}

float BrushSettings::curvedPressure(float pressure) const
{
    const float p = std::clamp(pressure, 0.f, 1.f);
    if (linearPressure())
        return p;
    // Bézier cúbica de (0,0) a (1,1) com os pontos de controle (x1,y1) e (x2,y2): acha t com x(t) = p (x é crescente
    // porque x1 e x2 ficam em 0..1) e devolve y(t).
    const float x1 = std::clamp(pressureCurve[0], 0.f, 1.f), y1 = std::clamp(pressureCurve[1], 0.f, 1.f);
    const float x2 = std::clamp(pressureCurve[2], 0.f, 1.f), y2 = std::clamp(pressureCurve[3], 0.f, 1.f);
    const auto bez = [](float a, float b, float t) {
        const float u = 1.f - t;
        return 3.f * u * u * t * a + 3.f * u * t * t * b + t * t * t;
    };
    float lo = 0.f, hi = 1.f;
    for (int i = 0; i < 24; ++i) {
        const float mid = 0.5f * (lo + hi);
        if (bez(x1, x2, mid) < p)
            lo = mid;
        else
            hi = mid;
    }
    return std::clamp(bez(y1, y2, 0.5f * (lo + hi)), 0.f, 1.f);
}

float BrushSettings::sizeFactor(float pressure, float tiltX, float tiltY) const
{
    float f = 1.f;
    if (pressureSensitive)
        f = 1.f - std::clamp(pressureSize, 0.f, 1.f) * (1.f - curvedPressure(pressure));
    if (tiltSize > 0.f) {
        const float tilt = std::min(90.f, std::sqrt(tiltX * tiltX + tiltY * tiltY));
        f *= 1.f + tiltSize * tilt / 90.f;
    }
    return f;
}

float BrushSettings::maxRadius() const
{
    float r = std::max(0.25f, width * 0.5f * (1.f + std::max(0.f, tiltSize)));
    r *= 1.f + std::clamp(sizeJitter, 0.f, 1.f);              // variação de tamanho: até o dobro
    r *= 1.f + 0.5f * std::min(1.f, std::abs(speedSize));      // traço lento com "rápido afina": até +50%
    if (shape == BrushShape::Square || !tip.isEmpty())
        r *= 1.4143f; // o canto do quadrado (a imagem da ponta também é um quadrado que gira)
    return r;
}

double BrushSettings::boundsMargin() const
{
    const double boil = animation.isStatic() ? 0.0 : double(animation.maxDisplacement(width));
    if (engine == BrushEngine::Classic) // a margem histórica do motor clássico (não muda: rasters antigos iguais)
        return std::max(0.5f, width) * 0.5 + 3.0 + boil;
    const double scatterReach = 2.3 * double(std::clamp(scatter, 0.f, kMaxScatter)) * double(maxRadius());
    return double(maxRadius()) + 3.0 + scatterReach + boil + (usesMaterial() ? material.maxReach() : 0.0);
}

// ------------------------------------------------------------------------------------------------- linha viva
StrokeAnimation StrokeAnimation::preset(LineAnimation mode, const StrokeAnimation& current)
{
    StrokeAnimation a = current;
    a.mode = mode;
    const auto set = [&](float amount, int every, float line, float position, float edge, float randomness, float stability,
                         float speed) {
        a.amount = amount;
        a.every = every;
        a.line = line;
        a.position = position;
        a.edge = edge;
        a.randomness = randomness;
        a.stability = stability;
        a.speed = speed;
    };
    switch (mode) {
    case LineAnimation::HandDrawn: set(0.5f, 0, 0.25f, 0.25f, 0.45f, 0.f, 0.6f, 0.f); break;
    case LineAnimation::LineBoil: set(0.5f, 2, 0.3f, 0.35f, 0.3f, 0.f, 0.5f, 0.f); break;
    case LineAnimation::Organic: set(0.8f, 3, 0.35f, 0.7f, 0.15f, 0.6f, 0.3f, 1.f); break;
    case LineAnimation::Static:
    case LineAnimation::Custom: break;
    }
    return a;
}

StrokeAnimation StrokeAnimation::preset(LineAnimation mode)
{
    return preset(mode, StrokeAnimation{});
}

float StrokeAnimation::maxDisplacement(float brushWidth) const
{
    const float w = std::max(0.5f, brushWidth);
    const float a = std::clamp(amount, 0.f, 1.f);
    const float pos = std::min(24.f, a * std::clamp(position, 0.f, 1.f) * (2.f + 0.35f * w));
    const float edgeAmp = std::min(8.f, a * std::clamp(edge, 0.f, 1.f) * (0.8f + 0.15f * w));
    const float thick = w * 0.5f * 0.35f * a * std::clamp(line, 0.f, 1.f);
    return pos + edgeAmp + thick + 1.f;
}

StrokeAnimation::Phase StrokeAnimation::phaseAt(int frameIndex) const
{
    Phase p;
    if (isStatic() || every <= 0 || frameIndex < 0)
        return p; // sem variação no tempo (Hand Drawn): sempre a mesma irregularidade
    const int n = std::min(every, kMaxEvery);
    const quint32 k = quint32(frameIndex / n);
    const float f = float(frameIndex % n) / float(n);
    if (randomness >= 0.999f) {
        p.variant = k;
        p.next = k + 1;
    } else {
        const quint32 count = 3u + quint32(std::clamp(randomness, 0.f, 1.f) * 29.f);
        p.variant = k % count;
        p.next = (k + 1) % count;
    }
    const float t = std::clamp(f, 0.f, 1.f);
    p.blend = speed > 0.f ? std::clamp(speed, 0.f, 1.f) * (t * t * (3.f - 2.f * t)) : 0.f;
    return p;
}

int StrokeAnimation::canonicalFrame(int frameIndex) const
{
    if (isStatic() || every <= 0 || frameIndex < 0)
        return 0;
    const int n = std::min(every, kMaxEvery);
    if (randomness >= 0.999f)
        return frameIndex;
    const int count = 3 + int(std::clamp(randomness, 0.f, 1.f) * 29.f);
    return frameIndex % (count * n); // o ciclo se repete: mesmo quadro no ciclo = mesma variação
}

QString lineAnimationName(LineAnimation mode)
{
    switch (mode) {
    case LineAnimation::Static: return QStringLiteral("static");
    case LineAnimation::HandDrawn: return QStringLiteral("handDrawn");
    case LineAnimation::LineBoil: return QStringLiteral("boil");
    case LineAnimation::Organic: return QStringLiteral("organic");
    case LineAnimation::Custom: return QStringLiteral("custom");
    }
    return QStringLiteral("static");
}

bool lineAnimationFromName(const QString& name, LineAnimation* out)
{
    for (int i = 0; i <= int(LineAnimation::Custom); ++i)
        if (lineAnimationName(LineAnimation(i)) == name) {
            *out = LineAnimation(i);
            return true;
        }
    return false;
}

} // namespace flippad
