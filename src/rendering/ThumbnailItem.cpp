#include "rendering/ThumbnailItem.h"

#include <QPainter>
#include <QtMath>

#include "drawing/Paper.h"

namespace flippad {

ThumbnailItem::ThumbnailItem(QQuickItem* parent)
    : QQuickPaintedItem(parent)
{
    setOpaquePainting(true);
}

void ThumbnailItem::setRenderer(FrameRenderer* renderer)
{
    if (renderer == renderer_.data())
        return;
    renderer_ = renderer;
    emit rendererChanged();
    update();
}

void ThumbnailItem::setFrameId(double value)
{
    const quint64 id = value >= 0 ? quint64(value) : 0;
    if (id == frameId_)
        return;
    frameId_ = id;
    emit frameIdChanged();
    update();
}

void ThumbnailItem::setLayerId(double value)
{
    const quint64 id = value >= 0 ? quint64(value) : 0;
    if (id == layerId_)
        return;
    layerId_ = id;
    emit layerIdChanged();
    update();
}

void ThumbnailItem::setRevision(double value)
{
    const quint64 revision = value >= 0 ? quint64(value) : 0;
    if (revision == revision_)
        return;
    revision_ = revision;
    emit revisionChanged();
    update();
}

void ThumbnailItem::paint(QPainter* painter)
{
    const QRectF target(0, 0, width(), height());
    painter->fillRect(target, paperColor());
    if (!renderer_ || frameId_ == 0 || width() < 1)
        return;
    const int w = qMax(1, int(qCeil(width())));
    const QImage thumb = layerId_ == 0 ? renderer_->frameThumbnail(frameId_, w)
                                       : renderer_->layerThumbnail(frameId_, layerId_, w);
    if (!thumb.isNull())
        painter->drawImage(target, thumb);
}

} // namespace flippad
