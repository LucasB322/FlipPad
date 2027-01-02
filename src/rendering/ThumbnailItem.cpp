#include "rendering/ThumbnailItem.h"

#include <QPainter>
#include <QTimerEvent>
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
    last_ = QImage();
    emit rendererChanged();
    update();
}

void ThumbnailItem::setFrameId(double value)
{
    const quint64 id = value >= 0 ? quint64(value) : 0;
    if (id == frameId_)
        return;
    frameId_ = id;
    last_ = QImage();
    emit frameIdChanged();
    update();
}

void ThumbnailItem::setLayerId(double value)
{
    const quint64 id = value >= 0 ? quint64(value) : 0;
    if (id == layerId_)
        return;
    layerId_ = id;
    last_ = QImage();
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
    waiting_ = renderer_->isPreparingThumbnail(frameId_, layerId_, w);
    if (waiting_) { // peças de papel ainda não feitas: a interface não para por causa de uma miniatura
        if (!last_.isNull())
            painter->drawImage(target, last_);
        QMetaObject::invokeMethod(this, &ThumbnailItem::askAgain, Qt::QueuedConnection); // (o paint pode vir de outra thread)
        return;
    }
    last_ = layerId_ == 0 ? renderer_->frameThumbnail(frameId_, w) : renderer_->layerThumbnail(frameId_, layerId_, w);
    if (!last_.isNull())
        painter->drawImage(target, last_);
}

void ThumbnailItem::askAgain()
{
    if (!retry_.isActive())
        retry_.start(60, this);
}

void ThumbnailItem::timerEvent(QTimerEvent* event)
{
    if (event->timerId() != retry_.timerId()) {
        QQuickPaintedItem::timerEvent(event);
        return;
    }
    retry_.stop();
    update();
}

} // namespace flippad
