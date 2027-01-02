#include "drawing/MaterialStroke.h"

#include <algorithm>
#include <cmath>

namespace flippad {

bool MaterialStroke::usable(const BrushSettings& brush)
{
    return brush.usesMaterial() && materials::find(brush.material.id) != nullptr;
}

quint32 MaterialStroke::seedFor(quint64 layer, const QList<Stroke>& drawn)
{
    const auto pieces = std::count_if(drawn.cbegin(), drawn.cend(),
                                      [](const Stroke& s) { return s.brush.usesMaterial() && s.brush.tool == ToolType::Brush; });
    quint32 h = quint32(layer) * 0x9e3779b1u ^ (quint32(pieces) + 0x165667b1u) * 0x85ebca6bu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    return h | 1u; // nunca 0: no arquivo, 0 é "sem semente"
}

MaterialStroke::MaterialStroke(const BrushSettings& brush, const StrokePoint& first, double totalLength)
    : brush_(brush)
    , piece_(brush.material, brush.color, brush.width, QPointF(first.x, first.y), brush.opacity * float(brush.color.alphaF()),
             brush.tool == ToolType::Eraser)
    , field_(piece_.needsTrail())
    , walker_(brush, totalLength)
{
}

QRect MaterialStroke::stamp(const Dab& dab, const QRect& window)
{
    // a direção muda aos poucos (em ~meio raio de caminho): sem isso, as ondas do papelão quebrariam a cada degrau do mouse
    const double sx = std::cos(dab.direction), sy = std::sin(dab.direction);
    const double keep = travelled_ > 0 || dab.travelled > 0 ? std::exp(-(dab.travelled - travelled_) / std::max(1.0, 0.5 * double(dab.radius))) : 0.0;
    double x = dirX_ * keep + sx * (1 - keep), y = dirY_ * keep + sy * (1 - keep);
    const double l = std::hypot(x, y);
    if (l < 0.2) // meia-volta
        x = sx, y = sy;
    else
        x /= l, y /= l;
    dirX_ = x;
    dirY_ = y;
    travelled_ = dab.travelled;
    materials::StrokeField::Disc d;
    d.x = dab.x;
    d.y = dab.y;
    d.radius = dab.radius;
    d.angle = dab.angle;
    d.roundness = dab.roundness >= 0.f ? dab.roundness : brush_.roundness;
    d.square = brush_.shape == BrushShape::Square;
    d.travelled = dab.travelled;
    d.direction = std::atan2(y, x);
    const float reach = piece_.reach();
    if (window.isValid()) {
        const double r = double(d.radius) * 1.4143 + double(reach) * 2.0 + 4.0;
        if (!QRectF(d.x - r, d.y - r, 2 * r, 2 * r).intersects(QRectF(window)))
            return {};
    }
    return field_.stamp(d, reach);
}

QRect MaterialStroke::add(const StrokePoint& p, const QRect& window)
{
    QRect dirty;
    if (points_ > 0 && !oriented_ && (p.x != last_.x || p.y != last_.y)) {
        // agora se sabe para onde o traço vai: o primeiro carimbo é refeito, já virado
        oriented_ = true;
        field_.clear();
        first_.direction = std::atan2(double(p.y) - last_.y, double(p.x) - last_.x);
        if (brush_.followPath)
            first_.angle += float(first_.direction);
        dirX_ = std::cos(first_.direction);
        dirY_ = std::sin(first_.direction);
        travelled_ = 0;
        dirty |= stamp(first_, window);
    }
    walker_.add(p, [&](const Dab& dab) {
        if (points_ == 0)
            first_ = dab;
        dirty |= stamp(dab, window);
    });
    ++points_;
    last_ = p;
    return dirty;
}

QRect MaterialStroke::fill(const QList<StrokePoint>& points)
{
    QPolygonF outline;
    outline.reserve(points.size());
    for (const StrokePoint& p : points)
        outline.append(QPointF(p.x, p.y));
    return field_.fillShape(outline, brush_.maxRadius(), piece_.reach());
}

void MaterialStroke::compose(QImage& dst, QPoint dstOrigin, const QImage& base, QPoint baseOrigin, const QRect& region) const
{
    piece_.compose(dst, dstOrigin, base, baseOrigin, field_, region);
}

void MaterialStroke::apply(QImage& image, QPoint origin, const Stroke& s, const QRect& rect)
{
    if (s.points.isEmpty() || rect.isEmpty())
        return;
    const double total = s.brush.taperEnd > 0.f ? DabWalker::strokeLength(s.points) : -1.0;
    MaterialStroke stroke(s.brush, s.points.first(), total);
    if (!stroke.piece_.isValid())
        return;
    const QRect window = s.brush.blob ? QRect() : rect; // a forma cheia precisa do contorno inteiro
    QRect touched;
    for (const StrokePoint& p : s.points)
        touched |= stroke.add(p, window);
    if (s.brush.blob)
        touched |= stroke.fill(s.points);
    stroke.compose(image, origin, image, origin, touched.intersected(rect));
}

} // namespace flippad
