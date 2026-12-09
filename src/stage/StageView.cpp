#include "stage/StageView.h"

#include <algorithm>
#include <cmath>
#include "domain/MathConstants.h"

namespace flippad {

void StageView::setStageSize(QSize size)
{
    if (size.width() < 1 || size.height() < 1)
        return;
    stage_ = size;
    if (!workspace_.contains(QRect(QPoint(0, 0), stage_)))
        workspace_ = workspace_.united(QRect(QPoint(0, 0), stage_));
    if (autoFit_)
        fit();
    else
        constrain();
}

void StageView::setWorkspace(QRect workspace)
{
    workspace_ = workspace.united(QRect(QPoint(0, 0), stage_)); // o Stage sempre pertence à área de trabalho
    constrain();
}

void StageView::setViewportSize(QSizeF size)
{
    if (size.width() < 1 || size.height() < 1)
        return;
    viewport_ = size;
    if (autoFit_)
        fit();
    else
        constrain();
}

void StageView::setFitPadding(double pixels)
{
    padding_ = std::max(0.0, pixels);
    if (autoFit_)
        fit();
}

void StageView::fit()
{
    const double availW = std::max(1.0, viewport_.width() - 2 * padding_);
    const double availH = std::max(1.0, viewport_.height() - 2 * padding_);
    zoom_ = std::clamp(std::min(availW / stage_.width(), availH / stage_.height()), kMinZoom, kMaxZoom);
    center_ = QPointF(stage_.width() / 2.0, stage_.height() / 2.0);
    rotation_ = 0.0; // ajustar à tela também endireita a vista
    autoFit_ = true;
}

void StageView::actualSize()
{
    zoom_ = 1.0;
    autoFit_ = false;
    constrain();
}

void StageView::setZoom(double zoom)
{
    zoom_ = std::clamp(zoom, kMinZoom, kMaxZoom);
    autoFit_ = false;
    constrain();
}

void StageView::zoomAt(double factor, QPointF viewportPoint)
{
    if (!(factor > 0) || !std::isfinite(factor))
        return;
    const QPointF anchor = toStage(viewportPoint);
    zoom_ = std::clamp(zoom_ * factor, kMinZoom, kMaxZoom);
    center_ = anchor - unrotate(viewportPoint - viewportCenter()) / zoom_; // o ponto sob o dedo/cursor continua sob ele
    autoFit_ = false;
    constrain();
}

void StageView::panBy(QPointF viewportDelta)
{
    center_ -= unrotate(viewportDelta) / zoom_;
    autoFit_ = false;
    constrain();
}

void StageView::centerOn(QPointF stagePoint)
{
    center_ = stagePoint;
    autoFit_ = false;
    constrain();
}

void StageView::setView(double zoom, QPointF center)
{
    zoom_ = std::clamp(zoom, kMinZoom, kMaxZoom);
    center_ = center;
    autoFit_ = false;
    constrain();
}

void StageView::pinch(QPointF previousCentroid, QPointF centroid, double scaleFactor)
{
    if (scaleFactor > 0 && std::isfinite(scaleFactor))
        zoomAt(scaleFactor, previousCentroid);
    panBy(centroid - previousCentroid);
}

void StageView::rotateAt(double degrees, QPointF viewportPoint)
{
    if (!std::isfinite(degrees) || degrees == 0.0)
        return;
    const QPointF anchor = toStage(viewportPoint);
    rotation_ = normalized(rotation_ + degrees);
    center_ = anchor - unrotate(viewportPoint - viewportCenter()) / zoom_;
    autoFit_ = false;
    constrain();
}

void StageView::setRotation(double degrees)
{
    if (!std::isfinite(degrees))
        return;
    rotation_ = normalized(degrees);
    if (rotation_ != 0.0)
        autoFit_ = false;
}

bool StageView::snapRotation(double tolerance)
{
    const double nearest = std::round(rotation_ / 90.0) * 90.0;
    if (std::abs(rotation_ - nearest) > tolerance || rotation_ == normalized(nearest))
        return false;
    rotateAt(normalized(nearest) - rotation_, viewportCenter());
    rotation_ = normalized(nearest); // exato
    return true;
}

double StageView::normalized(double degrees)
{
    double d = std::fmod(degrees, 360.0);
    if (d > 180.0)
        d -= 360.0;
    if (d <= -180.0)
        d += 360.0;
    if (std::abs(d) < 1e-9)
        d = 0.0;
    return d;
}

QPointF StageView::rotate(QPointF v) const
{
    if (rotation_ == 0.0)
        return v;
    const double r = rotation_ * flippad::kPi / 180.0, c = std::cos(r), s = std::sin(r);
    return QPointF(v.x() * c - v.y() * s, v.x() * s + v.y() * c);
}

QPointF StageView::unrotate(QPointF v) const
{
    if (rotation_ == 0.0)
        return v;
    const double r = -rotation_ * flippad::kPi / 180.0, c = std::cos(r), s = std::sin(r);
    return QPointF(v.x() * c - v.y() * s, v.x() * s + v.y() * c);
}

QPointF StageView::toStage(QPointF v) const
{
    return center_ + unrotate(v - viewportCenter()) / zoom_;
}

QPointF StageView::toViewport(QPointF s) const
{
    return viewportCenter() + rotate((s - center_) * zoom_);
}

QTransform StageView::stageToViewport() const
{
    QTransform t;
    t.translate(viewportCenter().x(), viewportCenter().y());
    if (rotation_ != 0.0)
        t.rotate(rotation_);
    t.scale(zoom_, zoom_);
    t.translate(-center_.x(), -center_.y());
    return t;
}

QRectF StageView::visibleStageRect() const
{
    QPolygonF corners;
    for (const QPointF& v : {QPointF(0, 0), QPointF(viewport_.width(), 0), QPointF(viewport_.width(), viewport_.height()),
                             QPointF(0, viewport_.height())})
        corners << toStage(v);
    return corners.boundingRect();
}

QPolygonF StageView::stagePolygonInViewport() const
{
    return QPolygonF({toViewport(QPointF(0, 0)), toViewport(QPointF(stage_.width(), 0)), toViewport(QPointF(stage_.width(), stage_.height())),
                      toViewport(QPointF(0, stage_.height()))});
}

QPolygonF StageView::workspacePolygonInViewport() const
{
    const QRectF w(workspace_.topLeft(), QPointF(workspace_.right() + 1, workspace_.bottom() + 1));
    return QPolygonF({toViewport(w.topLeft()), toViewport(w.topRight()), toViewport(w.bottomRight()), toViewport(w.bottomLeft())});
}

QRectF StageView::stageRectInViewport() const
{
    return stagePolygonInViewport().boundingRect();
}

QRectF StageView::workspaceRectInViewport() const
{
    return workspacePolygonInViewport().boundingRect();
}

void StageView::constrain()
{
    const QRectF ws(workspace_);
    center_.setX(std::clamp(center_.x(), ws.left(), ws.right()));
    center_.setY(std::clamp(center_.y(), ws.top(), ws.bottom()));
}

} // namespace flippad
