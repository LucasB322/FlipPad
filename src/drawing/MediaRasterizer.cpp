#include "drawing/MediaRasterizer.h"

#include <algorithm>
#include <cmath>

#include <QBuffer>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>

namespace flippad {

namespace {

MediaRasterizer::VideoSourceFactory& defaultFactory()
{
    static MediaRasterizer::VideoSourceFactory factory;
    return factory;
}

QSize originalSize(const MediaAsset& asset, const QImage& decoded)
{
    if (asset.width > 0 && asset.height > 0)
        return QSize(asset.width, asset.height);
    return decoded.size();
}

} // namespace

MediaRasterizer::MediaRasterizer(qint64 budgetBytes)
    : budget_(budgetBytes)
{
}

void MediaRasterizer::setDefaultVideoSourceFactory(VideoSourceFactory factory)
{
    defaultFactory() = std::move(factory);
}

bool MediaRasterizer::videoSupported()
{
    return bool(defaultFactory());
}

void MediaRasterizer::setVideoSource(std::shared_ptr<VideoFrameSource> source)
{
    std::lock_guard<std::mutex> lock(mutex_);
    video_ = std::move(source);
    rasters_.clear();
    bytes_ = 0;
}

bool MediaRasterizer::hasVideoSource() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return video_ != nullptr;
}

void MediaRasterizer::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    images_.clear();
    rasters_.clear();
    bytes_ = 0;
}

QImage MediaRasterizer::image(const MediaAsset& asset)
{
    std::lock_guard<std::mutex> lock(mutex_);
    return decodedFor(asset, 0);
}

QImage MediaRasterizer::videoFrame(const MediaAsset& asset, qint64 timeUs)
{
    std::lock_guard<std::mutex> lock(mutex_);
    return decodedFor(asset, timeUs);
}

// (mutex_ já travado)
QImage MediaRasterizer::decodedFor(const MediaAsset& asset, qint64 timeUs)
{
    if (asset.kind == MediaKind::Video) {
        if (!video_ && defaultFactory())
            video_ = defaultFactory()(); // a fonte do FFmpeg, criada na primeira vez que um vídeo aparece
        return video_ ? video_->frameAt(asset, timeUs, kMaxSide) : QImage();
    }
    if (asset.kind != MediaKind::Image)
        return {};
    const auto it = images_.constFind(asset.id);
    if (it != images_.cend())
        return *it;
    QByteArray data = asset.data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAutoTransform(true); // orientação EXIF
    reader.setAllocationLimit(1024); // MB: o mesmo teto da importação
    QSize size = reader.size();
    if (size.isValid() && (size.width() > kMaxSide || size.height() > kMaxSide))
        reader.setScaledSize(size.scaled(kMaxSide, kMaxSide, Qt::KeepAspectRatio));
    QImage img = reader.read();
    if (img.isNull())
        return {};
    img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (images_.size() > 64)
        images_.clear(); // reconstruíveis; um projeto com muitas imagens não cresce sem limite
    images_.insert(asset.id, img);
    return img;
}

QRectF MediaRasterizer::cropRect(const MediaPlacement& m, QSize decoded)
{
    return QRectF(m.crop.x() * decoded.width(), m.crop.y() * decoded.height(), m.crop.width() * decoded.width(),
                  m.crop.height() * decoded.height());
}

QTransform MediaRasterizer::placementMatrix(const MediaPlacement& m, QSize original, QSize decoded)
{
    const QRectF crop = cropRect(m, decoded);
    const double kx = decoded.width() > 0 ? double(original.width()) / decoded.width() : 1.0;
    const double ky = decoded.height() > 0 ? double(original.height()) / decoded.height() : 1.0;
    QTransform t;
    t.translate(m.x, m.y);
    t.rotate(m.rotation);
    t.scale(m.flipH ? -1.0 : 1.0, m.flipV ? -1.0 : 1.0);
    t.scale(m.scaleX * kx, m.scaleY * ky);
    t.translate(-crop.center().x(), -crop.center().y());
    return t;
}

CelRaster MediaRasterizer::raster(const Layer& layer, const MediaAsset& asset, qint64 mediaTimeUs, double scale,
                                  const QRect& limit)
{
    if (!layer.isMedia() || scale <= 0 || limit.isEmpty())
        return {};
    const MediaPlacement& m = layer.media;
    const qint64 time = asset.kind == MediaKind::Video ? mediaTimeUs : 0;
    QByteArray key = asset.id.toLatin1();
    for (double v : {m.x, m.y, m.scaleX, m.scaleY, m.rotation, m.crop.x(), m.crop.y(), m.crop.width(), m.crop.height(), scale})
        key += QByteArray::number(v, 'g', 12) + ',';
    key += QByteArray::number(qint64(m.flipH) * 2 + qint64(m.flipV)) + ',' + QByteArray::number(time) + ','
           + QByteArray::number(limit.x()) + ',' + QByteArray::number(limit.y()) + ',' + QByteArray::number(limit.width()) + ','
           + QByteArray::number(limit.height());
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i < rasters_.size(); ++i) {
        if (rasters_[i].key == key) {
            rasters_.move(i, rasters_.size() - 1); // usado agora: vai para o fim (último a sair)
            return rasters_.last().raster;
        }
    }
    const QImage decoded = decodedFor(asset, time);
    if (decoded.isNull())
        return {};
    const QTransform toStage = placementMatrix(m, originalSize(asset, decoded), decoded.size());
    const QRectF crop = cropRect(m, decoded.size());
    QTransform toRaster = toStage;
    toRaster *= QTransform::fromScale(scale, scale);
    const QRect wanted = toRaster.mapRect(crop).toAlignedRect();
    const QRect bounds = wanted.intersected(QRectF(limit.x() * scale, limit.y() * scale, limit.width() * scale,
                                                   limit.height() * scale).toAlignedRect());
    if (bounds.isEmpty() || qint64(bounds.width()) * bounds.height() > 16384LL * 16384)
        return {};
    QImage out(bounds.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    {
        QPainter p(&out);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.translate(-bounds.topLeft());
        p.setTransform(toRaster, true);
        QPainterPath clip;
        clip.addRect(crop);
        p.setClipPath(clip);
        p.drawImage(QPointF(0, 0), decoded);
    }
    const CelRaster r{out, bounds.topLeft()};
    const qint64 bytes = out.sizeInBytes();
    while (!rasters_.isEmpty() && bytes_ + bytes > budget_) {
        bytes_ -= rasters_.first().bytes;
        rasters_.removeFirst();
    }
    rasters_.append(Entry{key, r, bytes});
    bytes_ += bytes;
    return r;
}

} // namespace flippad
