#include "editing/TransformState.h"

#include <algorithm>
#include <cmath>

#include <QLineF>
#include <QString>

#include <optional>

namespace flippad {

namespace {
constexpr double kPi = 3.14159265358979323846;

QPointF sourcePoint(const QRectF& r, TransformHandle h)
{
    switch (h) {
    case TransformHandle::ScaleTopLeft: return r.topLeft();
    case TransformHandle::ScaleTop: return QPointF(r.center().x(), r.top());
    case TransformHandle::ScaleTopRight: return r.topRight();
    case TransformHandle::ScaleRight: return QPointF(r.right(), r.center().y());
    case TransformHandle::ScaleBottomRight: return r.bottomRight();
    case TransformHandle::ScaleBottom: return QPointF(r.center().x(), r.bottom());
    case TransformHandle::ScaleBottomLeft: return r.bottomLeft();
    case TransformHandle::ScaleLeft: return QPointF(r.left(), r.center().y());
    default: return r.center();
    }
}

double clampScale(double s)
{
    return std::isfinite(s) ? std::clamp(s, TransformState::kMinScale, TransformState::kMaxScale) : 1.0;
}

// menor ajuste (com sinal) que encosta um dos valores de `mine` num dos alvos, se for <= limite
std::optional<double> snapDelta(std::initializer_list<double> mine, std::initializer_list<double> targets, double limit)
{
    std::optional<double> best;
    for (double m : mine)
        for (double t : targets)
            if (std::fabs(t - m) <= limit && (!best || std::fabs(t - m) < std::fabs(*best)))
                best = t - m;
    return best;
}
} // namespace

TransformState TransformState::forSource(const QRectF& source)
{
    TransformState s;
    s.source = source;
    s.anchor = source.center();
    return s;
}

QTransform TransformState::matrix() const
{
    QTransform t;
    t.translate(translate.x() + anchor.x(), translate.y() + anchor.y());
    t.rotate(rotation);
    t.scale(scaleX * (flipH ? -1.0 : 1.0), scaleY * (flipV ? -1.0 : 1.0));
    t.translate(-anchor.x(), -anchor.y());
    return t;
}

QPolygonF TransformState::quad() const
{
    const QTransform m = matrix();
    return QPolygonF{m.map(source.topLeft()), m.map(source.topRight()), m.map(source.bottomRight()), m.map(source.bottomLeft())};
}

bool TransformState::isIdentity() const
{
    return matrix().isIdentity();
}

bool TransformState::isUniform() const
{
    return std::fabs(scaleX - scaleY) <= 1e-9 * std::max(1.0, scaleX);
}

void TransformState::setAnchorOnCanvas(const QPointF& canvas)
{
    // o novo pivô, em coordenadas do conteúdo original; o deslocamento compensa para nada sair do lugar
    bool invertible = false;
    const QTransform inv = matrix().inverted(&invertible);
    if (!invertible)
        return;
    const QTransform before = matrix();
    anchor = inv.map(canvas);
    translate = QPointF(0, 0);
    const QPointF drift = matrix().map(source.topLeft()) - before.map(source.topLeft());
    translate = -drift;
}

namespace transform {

QPointF handlePosition(const TransformState& s, TransformHandle h, double rotateOffset)
{
    const QTransform m = s.matrix();
    if (h == TransformHandle::Anchor)
        return s.anchorOnCanvas();
    if (h == TransformHandle::Rotate) {
        const QPointF top = m.map(sourcePoint(s.source, TransformHandle::ScaleTop));
        const QPointF center = m.map(s.source.center());
        QPointF dir = top - center;
        const double len = std::hypot(dir.x(), dir.y());
        dir = len > 1e-9 ? dir / len : QPointF(0, -1);
        return top + dir * rotateOffset;
    }
    return m.map(sourcePoint(s.source, h));
}

TransformHandle hitTest(const TransformState& s, const QPointF& p, double radius, double rotateOffset)
{
    const auto near = [&](TransformHandle h) { return QLineF(p, handlePosition(s, h, rotateOffset)).length() <= radius; };
    if (near(TransformHandle::Anchor))
        return TransformHandle::Anchor;
    if (near(TransformHandle::Rotate))
        return TransformHandle::Rotate;
    for (TransformHandle h : {TransformHandle::ScaleTopLeft, TransformHandle::ScaleTopRight, TransformHandle::ScaleBottomRight,
                              TransformHandle::ScaleBottomLeft, TransformHandle::ScaleTop, TransformHandle::ScaleRight,
                              TransformHandle::ScaleBottom, TransformHandle::ScaleLeft})
        if (near(h))
            return h;
    if (s.quad().containsPoint(p, Qt::OddEvenFill))
        return TransformHandle::Move;
    return TransformHandle::None;
}

TransformState drag(const TransformState& start, TransformHandle handle, const QPointF& from, const QPointF& to,
                    const TransformDragOptions& o)
{
    TransformState s = start;
    switch (handle) {
    case TransformHandle::None:
        return s;
    case TransformHandle::Move: {
        s.translate = start.translate + (to - from);
        if (o.snap && !o.stage.isEmpty()) {
            const QRectF r = s.boundingRect();
            if (const auto dx = snapDelta({r.left(), r.center().x(), r.right()}, {o.stage.left(), o.stage.center().x(), o.stage.right()},
                                          o.snapDistance))
                s.translate.rx() += *dx;
            if (const auto dy = snapDelta({r.top(), r.center().y(), r.bottom()}, {o.stage.top(), o.stage.center().y(), o.stage.bottom()},
                                          o.snapDistance))
                s.translate.ry() += *dy;
        }
        return s;
    }
    case TransformHandle::Anchor: {
        QPointF target = start.anchorOnCanvas() + (to - from);
        if (o.snap) { // encaixa no centro do conteúdo ou do Stage
            const QPointF centers[2] = {start.matrix().map(start.source.center()), o.stage.center()};
            for (const QPointF& c : centers)
                if (QLineF(target, c).length() <= o.snapDistance)
                    target = c;
        }
        s.setAnchorOnCanvas(target);
        return s;
    }
    case TransformHandle::Rotate: {
        const QPointF a = start.anchorOnCanvas();
        const double a0 = std::atan2(from.y() - a.y(), from.x() - a.x());
        const double a1 = std::atan2(to.y() - a.y(), to.x() - a.x());
        double deg = start.rotation + (a1 - a0) * 180.0 / kPi;
        if (o.snap)
            deg = std::round(deg / 15.0) * 15.0;
        deg = std::fmod(deg, 360.0);
        if (deg > 180.0)
            deg -= 360.0;
        if (deg <= -180.0)
            deg += 360.0;
        s.rotation = deg;
        return s;
    }
    default:
        break;
    }
    // escala: o ponteiro, no sistema do conteúdo (sem rotação e sem espelho), em relação ao pivô
    QTransform rot;
    rot.rotate(-start.rotation);
    QPointF q = rot.map(to - start.anchorOnCanvas());
    if (start.flipH)
        q.rx() = -q.x();
    if (start.flipV)
        q.ry() = -q.y();
    const QPointF d = sourcePoint(start.source, handle) - start.anchor; // distância da alça ao pivô, no original
    const bool corner = handle == TransformHandle::ScaleTopLeft || handle == TransformHandle::ScaleTopRight ||
                        handle == TransformHandle::ScaleBottomLeft || handle == TransformHandle::ScaleBottomRight;
    const bool horizontal = corner || handle == TransformHandle::ScaleLeft || handle == TransformHandle::ScaleRight;
    const bool vertical = corner || handle == TransformHandle::ScaleTop || handle == TransformHandle::ScaleBottom;
    const bool canX = horizontal && std::fabs(d.x()) > 1e-6;
    const bool canY = vertical && std::fabs(d.y()) > 1e-6;
    if (o.uniform) {
        double f = 1.0;
        if (corner && canX && canY) { // projeção na diagonal atual: mantém a proporção
            const QPointF e(start.scaleX * d.x(), start.scaleY * d.y());
            f = (q.x() * e.x() + q.y() * e.y()) / (e.x() * e.x() + e.y() * e.y());
        } else if (canX) {
            f = q.x() / (start.scaleX * d.x());
        } else if (canY) {
            f = q.y() / (start.scaleY * d.y());
        }
        f = std::max(f, TransformState::kMinScale / std::min(start.scaleX, start.scaleY));
        s.scaleX = clampScale(start.scaleX * f);
        s.scaleY = clampScale(start.scaleY * f);
    } else {
        if (canX)
            s.scaleX = clampScale(q.x() / d.x());
        if (canY)
            s.scaleY = clampScale(q.y() / d.y());
    }
    return s;
}

TransformState align(const TransformState& s, const QString& where, const QRectF& stage)
{
    TransformState out = s;
    const QRectF r = s.boundingRect();
    if (where == QLatin1String("left"))
        out.translate.rx() += stage.left() - r.left();
    else if (where == QLatin1String("right"))
        out.translate.rx() += stage.right() - r.right();
    else if (where == QLatin1String("hcenter"))
        out.translate.rx() += stage.center().x() - r.center().x();
    else if (where == QLatin1String("top"))
        out.translate.ry() += stage.top() - r.top();
    else if (where == QLatin1String("bottom"))
        out.translate.ry() += stage.bottom() - r.bottom();
    else if (where == QLatin1String("vcenter"))
        out.translate.ry() += stage.center().y() - r.center().y();
    else if (where == QLatin1String("center"))
        out.translate += stage.center() - r.center();
    return out;
}

} // namespace transform

} // namespace flippad
