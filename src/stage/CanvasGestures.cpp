#include "stage/CanvasGestures.h"

#include <algorithm>
#include <cmath>

#include <QLineF>
#include "domain/MathConstants.h"

namespace flippad {

namespace {
double normalizedDelta(double d)
{
    while (d > 180.0)
        d -= 360.0;
    while (d <= -180.0)
        d += 360.0;
    return d;
}

QPointF centroidOf(const QList<CanvasGestures::Point>& pts)
{
    QPointF c;
    for (const auto& p : pts)
        c += p.pos;
    return pts.isEmpty() ? c : c / double(pts.size());
}

const CanvasGestures::Point* find(const QList<CanvasGestures::Point>& pts, int id)
{
    for (const auto& p : pts)
        if (p.id == id)
            return &p;
    return nullptr;
}

QList<CanvasGestures::Point> sortedById(QList<CanvasGestures::Point> pts)
{
    std::sort(pts.begin(), pts.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    return pts;
}
} // namespace

CanvasGestures::Step CanvasGestures::stylusDown(qint64 t)
{
    Q_UNUSED(t);
    stylusDown_ = true;
    Step s;
    switch (role_) {
    case Role::Tool: // a palma chegou antes da caneta e começou um traço: com a rejeição ligada, ele é descartado
        s.toolEnd = true;
        s.toolCommit = !settings_.palmRejection;
        s.toolId = toolId_;
        role_ = Role::Ignored;
        break;
    case Role::Pan:
    case Role::Gesture:
        role_ = Role::Ignored; // os dedos ficam ignorados até saírem da tela
        break;
    default:
        break;
    }
    s.role = role_;
    return s;
}

void CanvasGestures::stylusUp(qint64 t)
{
    stylusDown_ = false;
    stylusUpAt_ = t;
}

CanvasGestures::Step CanvasGestures::cancel()
{
    Step s;
    if (role_ == Role::Tool) {
        s.toolEnd = true;
        s.toolCommit = false;
        s.toolId = toolId_;
    }
    role_ = Role::None;
    toolId_ = -1;
    ids_.clear();
    s.role = role_;
    return s;
}

void CanvasGestures::baseline(const QList<Point>& active)
{
    ids_.clear();
    startPos_.clear();
    for (const Point& p : active) {
        ids_ << p.id;
        startPos_ << p.pos;
    }
    lastCentroid_ = centroidOf(active);
    if (active.size() >= 2) {
        const QPointF d = active[1].pos - active[0].pos;
        lastDistance_ = std::hypot(d.x(), d.y());
        lastAngle_ = std::atan2(d.y(), d.x()) * 180.0 / flippad::kPi;
        if (startDistance_ <= 0)
            startDistance_ = lastDistance_;
    } else {
        lastDistance_ = 0;
    }
}

QString CanvasGestures::actionForTap(int fingers, qint64 t)
{
    const auto actionFor = [this](const QString& g) {
        if (settings_.undoGesture == g)
            return QStringLiteral("undo");
        if (settings_.redoGesture == g)
            return QStringLiteral("redo");
        return QString();
    };
    if (fingers == 2 && (settings_.undoGesture == QLatin1String("doubletap2") || settings_.redoGesture == QLatin1String("doubletap2"))) {
        if (pendingTap_ && t - pendingTapAt_ <= kDoubleTapMs) {
            pendingTap_ = false;
            return actionFor(QStringLiteral("doubletap2"));
        }
        pendingTap_ = true; // espera para ver se vem o segundo toque (poll decide)
        pendingTapAt_ = t;
        return {};
    }
    if (fingers == 2)
        return actionFor(QStringLiteral("tap2"));
    if (fingers == 3)
        return actionFor(QStringLiteral("tap3"));
    return {};
}

QString CanvasGestures::poll(qint64 t)
{
    if (!pendingTap_ || t - pendingTapAt_ <= kDoubleTapMs)
        return {};
    pendingTap_ = false;
    if (settings_.undoGesture == QLatin1String("tap2"))
        return QStringLiteral("undo");
    if (settings_.redoGesture == QLatin1String("tap2"))
        return QStringLiteral("redo");
    return {};
}

CanvasGestures::Step CanvasGestures::update(const QList<Point>& unsorted, qint64 t)
{
    const QList<Point> active = sortedById(unsorted);
    const int n = int(active.size());
    const bool multiTouch = settings_.twoFingerPan || settings_.pinchZoom || settings_.rotate ||
                            settings_.undoGesture != QLatin1String("none") || settings_.redoGesture != QLatin1String("none");
    Step s;
    const auto startGesture = [&](bool fromFirstFinger) {
        role_ = Role::Gesture;
        gestureStart_ = fromFirstFinger ? firstDownAt_ : t;
        maxFingers_ = n;
        moved_ = false;
        rotating_ = false;
        rotated_ = false;
        pendingRotation_ = 0;
        startDistance_ = 0;
        baseline(active);
    };

    if (n == 0) { // todos os dedos saíram
        if (role_ == Role::Tool) {
            s.toolEnd = true;
            s.toolCommit = true;
            s.toolId = toolId_;
        } else if (role_ == Role::Gesture) {
            const qint64 duration = t - gestureStart_;
            if (!moved_ && duration <= kTapMs) {
                s.action = actionForTap(maxFingers_, t);
            } else if (settings_.quickFit && settings_.pinchZoom && startDistance_ > 0 && lastDistance_ > 0 &&
                       lastDistance_ / startDistance_ < kQuickFitScale && duration <= kQuickFitMs) {
                s.action = QStringLiteral("fit");
            }
            s.snapRotation = rotated_ && settings_.rotateSnap;
        }
        role_ = Role::None;
        toolId_ = -1;
        ids_.clear();
        s.role = role_;
        return s;
    }

    switch (role_) {
    case Role::None: {
        firstDownAt_ = t;
        firstDownPos_ = active[0].pos;
        firstMoved_ = false;
        softIgnore_ = false;
        if (stylusDown_ && settings_.palmRejection) {
            role_ = Role::Ignored;
            break;
        }
        if (n >= 2) {
            if (multiTouch)
                startGesture(false);
            else
                role_ = Role::Ignored;
            break;
        }
        if (settings_.palmRejection && t - stylusUpAt_ < GestureSettings::kStylusGuardMs) {
            role_ = Role::Ignored; // um dedo logo depois da caneta: provavelmente a palma
            softIgnore_ = true;    // ...mas dois dedos juntos ainda podem virar gesto
            break;
        }
        if (settings_.fingerDraws) {
            role_ = Role::Tool;
            toolId_ = active[0].id;
            s.toolBegin = true;
            s.toolId = toolId_;
            s.toolPos = active[0].pos;
        } else {
            role_ = Role::Pan;
            moved_ = false;
            lastCentroid_ = active[0].pos;
        }
        break;
    }
    case Role::Tool: {
        if (n >= 2 && multiTouch && (t - firstDownAt_ <= kJoinMs || !firstMoved_)) {
            s.toolEnd = true; // o primeiro dedo era o começo de um gesto: o traço dele é descartado
            s.toolCommit = false;
            s.toolId = toolId_;
            toolId_ = -1;
            startGesture(true);
            break;
        }
        const Point* p = find(active, toolId_);
        if (!p) { // o dedo da ferramenta saiu e outro ficou: termina a ferramenta, o resto é ignorado
            s.toolEnd = true;
            s.toolCommit = true;
            s.toolId = toolId_;
            toolId_ = -1;
            role_ = Role::Ignored;
            softIgnore_ = false;
            break;
        }
        if (QLineF(p->pos, firstDownPos_).length() > kSlop)
            firstMoved_ = true;
        s.toolMove = true; // dedos extras que chegaram tarde são ignorados: o traço continua
        s.toolId = toolId_;
        s.toolPos = p->pos;
        break;
    }
    case Role::Pan: {
        if (n >= 2) {
            const bool wasMoving = moved_;
            startGesture(true);
            moved_ = wasMoving;
            break;
        }
        if (!moved_ && QLineF(active[0].pos, lastCentroid_).length() > kSlop)
            moved_ = true;
        if (moved_) {
            s.view = true;
            s.pivot = lastCentroid_;
            s.pan = active[0].pos - lastCentroid_;
            lastCentroid_ = active[0].pos;
        }
        break;
    }
    case Role::Ignored:
        if (softIgnore_ && n >= 2 && multiTouch && !stylusDown_ && t - firstDownAt_ <= kJoinMs)
            startGesture(true);
        break;
    case Role::Gesture: {
        maxFingers_ = std::max(maxFingers_, n);
        QList<int> ids;
        for (const Point& p : active)
            ids << p.id;
        if (ids != ids_) { // entrou ou saiu um dedo: recomeça a medida (sem pulo na vista)
            const bool keep = moved_;
            baseline(active);
            moved_ = keep;
            break;
        }
        if (!moved_)
            for (int i = 0; i < n; ++i)
                if (QLineF(active[i].pos, startPos_[i]).length() > kSlop)
                    moved_ = true;
        if (!moved_)
            break; // ainda pode ser um toque: a vista não mexe
        const QPointF centroid = centroidOf(active);
        double distance = 0, angle = lastAngle_;
        if (n >= 2) {
            const QPointF d = active[1].pos - active[0].pos;
            distance = std::hypot(d.x(), d.y());
            angle = std::atan2(d.y(), d.x()) * 180.0 / flippad::kPi;
        }
        s.view = true;
        s.pivot = lastCentroid_;
        if (settings_.pinchZoom && n >= 2 && lastDistance_ > 0 && distance > 0)
            s.scale = std::pow(distance / lastDistance_, std::clamp(settings_.zoomSensitivity, 0.25, 4.0));
        if (settings_.rotate && n >= 2 && lastDistance_ > 0) {
            const double delta = normalizedDelta(angle - lastAngle_);
            if (!rotating_) {
                pendingRotation_ += delta;
                if (std::abs(pendingRotation_) >= settings_.rotateThreshold)
                    rotating_ = true; // a partir daqui gira junto (o que passou antes não salta)
            } else {
                s.rotation = delta;
                rotated_ = true;
            }
        }
        if (settings_.twoFingerPan)
            s.pan = centroid - lastCentroid_;
        lastCentroid_ = centroid;
        if (n >= 2) {
            lastDistance_ = distance;
            lastAngle_ = angle;
        }
        break;
    }
    }
    s.role = role_;
    return s;
}

} // namespace flippad
