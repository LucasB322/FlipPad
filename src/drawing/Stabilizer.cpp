#include "drawing/Stabilizer.h"

#include <algorithm>
#include <cmath>

namespace flippad {

void Stabilizer::reset(float amount, const StrokePoint& first)
{
    amount_ = std::clamp(amount, 0.f, 1.f);
    smooth_ = raw_ = first;
}

StrokePoint Stabilizer::next(const StrokePoint& raw)
{
    raw_ = raw;
    if (amount_ <= 0.f)
        return smooth_ = raw;
    const float k = 1.f - 0.9f * amount_; // 1 = sem atraso; 0,1 = muito estável
    StrokePoint p = raw;
    p.x = smooth_.x + (raw.x - smooth_.x) * k;
    p.y = smooth_.y + (raw.y - smooth_.y) * k;
    smooth_ = p;
    return p;
}

QList<StrokePoint> Stabilizer::catchUp() const
{
    QList<StrokePoint> out;
    if (amount_ <= 0.f)
        return out;
    StrokePoint p = smooth_;
    for (int i = 0; i < 24; ++i) {
        const float dx = raw_.x - p.x, dy = raw_.y - p.y;
        if (dx * dx + dy * dy < 0.5625f) // 0,75 px
            break;
        p.x += dx * 0.5f;
        p.y += dy * 0.5f;
        p.pressure = raw_.pressure;
        p.tiltX = raw_.tiltX;
        p.tiltY = raw_.tiltY;
        out.append(p);
    }
    const float dx = raw_.x - p.x, dy = raw_.y - p.y;
    if (dx * dx + dy * dy > 0.04f)
        out.append(raw_);
    return out;
}

} // namespace flippad
