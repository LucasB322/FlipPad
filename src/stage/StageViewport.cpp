#include "stage/StageViewport.h"

namespace flippad {

StageViewport::StageViewport(QObject* parent)
    : QObject(parent)
{
}

void StageViewport::setMode(Mode mode)
{
    if (mode_ == mode)
        return;
    if (moving_)
        cancelMove();
    mode_ = mode;
    emit modeChanged();
}

void StageViewport::setStageSize(QSize size)
{
    view_.setStageSize(size);
    emit changed();
}

void StageViewport::setWorkspace(QRect workspace)
{
    view_.setWorkspace(workspace);
    emit changed();
}

void StageViewport::setViewportSize(QSizeF size)
{
    const StageView before = view_;
    view_.setViewportSize(size);
    if (!(view_ == before))
        emit changed();
}

void StageViewport::setFitPadding(double pixels)
{
    view_.setFitPadding(pixels);
    emit changed();
}

void StageViewport::fit()
{
    view_.fit();
    emit changed();
}

void StageViewport::actualSize()
{
    view_.actualSize();
    emit changed();
}

void StageViewport::zoomIn()
{
    view_.zoomAt(kZoomStep, QPointF(view_.viewportSize().width() / 2, view_.viewportSize().height() / 2));
    emit changed();
}

void StageViewport::zoomOut()
{
    view_.zoomAt(1.0 / kZoomStep, QPointF(view_.viewportSize().width() / 2, view_.viewportSize().height() / 2));
    emit changed();
}

void StageViewport::zoomAt(double factor, QPointF viewportPoint)
{
    view_.zoomAt(factor, viewportPoint);
    emit changed();
}

void StageViewport::panBy(QPointF viewportDelta)
{
    view_.panBy(viewportDelta);
    emit changed();
}

void StageViewport::pinch(QPointF previousCentroid, QPointF centroid, double scaleFactor)
{
    view_.pinch(previousCentroid, centroid, scaleFactor);
    emit changed();
}

void StageViewport::setView(double zoom, QPointF center)
{
    view_.setView(zoom, center);
    emit changed();
}

void StageViewport::setMovePreview(QPoint offset)
{
    if (moving_ && movePreview_ == offset)
        return;
    moving_ = true;
    movePreview_ = offset;
    emit movePreviewChanged();
}

void StageViewport::commitMove()
{
    if (!moving_)
        return;
    const QPoint delta = movePreview_;
    moving_ = false;
    movePreview_ = QPoint();
    emit movePreviewChanged();
    if (!delta.isNull())
        emit moveCommitted(delta);
}

void StageViewport::cancelMove()
{
    if (!moving_)
        return;
    moving_ = false;
    movePreview_ = QPoint();
    emit movePreviewChanged();
}

void StageViewport::setEditOverlay(const EditOverlay& overlay)
{
    if (overlay == overlay_)
        return;
    overlay_ = overlay;
    emit editOverlayChanged();
}

void StageViewport::setGuide(const QPolygonF& quad)
{
    if (quad == guide_)
        return;
    guide_ = quad;
    emit editOverlayChanged();
}

void StageViewport::setPlacementPreview(const QImage& image, const QTransform& transform)
{
    if (image.cacheKey() == placementImage_.cacheKey() && transform == placementTransform_ && image.isNull() == placementImage_.isNull())
        return;
    placementImage_ = image;
    placementTransform_ = transform;
    emit editOverlayChanged();
}

void StageViewport::setEditCursor(int shape)
{
    if (shape == editCursor_)
        return;
    editCursor_ = shape;
    emit editCursorChanged();
}

void StageViewport::rotateAt(double degrees, QPointF viewportPoint)
{
    view_.rotateAt(degrees, viewportPoint);
    emit changed();
}

void StageViewport::rotateBy(double degrees)
{
    view_.rotateAt(degrees, QPointF(view_.viewportSize().width() / 2, view_.viewportSize().height() / 2));
    emit changed();
}

void StageViewport::resetRotation()
{
    if (view_.rotation() == 0.0)
        return;
    rotateBy(-view_.rotation());
    view_.setRotation(0.0);
    emit changed();
}

void StageViewport::snapRotation(double tolerance)
{
    if (view_.snapRotation(tolerance))
        emit changed();
}

void StageViewport::setGestureSettings(const GestureSettings& settings)
{
    if (settings == gestures_)
        return;
    gestures_ = settings;
    emit gestureSettingsChanged();
}

} // namespace flippad
