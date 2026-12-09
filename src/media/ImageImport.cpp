#include "media/ImageImport.h"

#include <algorithm>
#include <cmath>

#include <QFile>
#include <QImageReader>

#include "media/TgaDecoder.h"

namespace flippad::media {

DecodedImage decodeImage(const QString& path, QSize maxSize, const ImportLimits& limits)
{
    DecodedImage out;
    const FileProbe probe = probeFile(path, limits);
    if (!probe.ok()) {
        out.error = probe.error.isEmpty() ? QStringLiteral("formato não suportado") : probe.error;
        return out;
    }
    if (probe.kind != FileKind::Image && probe.kind != FileKind::AnimatedGif) {
        out.error = QStringLiteral("o arquivo não é uma imagem");
        return out;
    }
    if (probe.format == QLatin1String("tga")) { // decodificador próprio
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            out.error = file.errorString();
            return out;
        }
        const QByteArray bytes = file.readAll();
        const TgaHeader header = readTgaHeader(bytes);
        QImage tga = decodeTga(bytes, limits.maxSourcePixels, &out.error);
        if (tga.isNull())
            return out;
        out.sourceSize = tga.size();
        out.hasAlpha = (header.descriptor & 0x0F) > 0 || header.depth == 32;
        const QSize limit = maxSize.isEmpty() ? QSize(limits.maxDecodeSide, limits.maxDecodeSide)
                                              : maxSize.boundedTo(QSize(limits.maxDecodeSide, limits.maxDecodeSide));
        if (tga.width() > limit.width() || tga.height() > limit.height()) {
            tga = tga.scaled(limit, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            out.reduced = true;
        }
        out.image = tga.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        return out;
    }
    QImageReader reader(path, probe.format.toLatin1());
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true);
    reader.setAllocationLimit(limits.allocationLimitMB);
    QSize stored = reader.size(); // como está no arquivo (antes de girar pela orientação EXIF)
    if (!stored.isValid() || stored.isEmpty()) {
        out.error = QStringLiteral("não foi possível ler as dimensões da imagem");
        return out;
    }
    const bool swaps = reader.transformation() & QImageIOHandler::TransformationRotate90;
    out.sourceSize = swaps ? stored.transposed() : stored;
    QSize limit = maxSize.isEmpty() ? QSize(limits.maxDecodeSide, limits.maxDecodeSide)
                                    : maxSize.boundedTo(QSize(limits.maxDecodeSide, limits.maxDecodeSide));
    if (out.sourceSize.width() > limit.width() || out.sourceSize.height() > limit.height()) {
        const QSize target = out.sourceSize.scaled(limit, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
        reader.setScaledSize(swaps ? target.transposed() : target); // a redução vale ANTES da rotação
        reader.setQuality(100); // redução suave
        out.reduced = true;
    }
    QImage image;
    if (!reader.read(&image)) {
        out.error = QStringLiteral("a imagem não pôde ser decodificada (%1)").arg(reader.errorString());
        return out;
    }
    out.hasAlpha = image.hasAlphaChannel();
    out.image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (out.image.isNull())
        out.error = QStringLiteral("memória insuficiente para a imagem");
    return out;
}

QRectF placementRect(QSize image, QSize stage, bool fit)
{
    if (image.isEmpty() || stage.isEmpty())
        return {};
    QSizeF size(image);
    if (fit && (size.width() > stage.width() || size.height() > stage.height()))
        size = size.scaled(QSizeF(stage), Qt::KeepAspectRatio);
    const QPointF topLeft((stage.width() - size.width()) / 2.0, (stage.height() - size.height()) / 2.0);
    return QRectF(QPointF(std::round(topLeft.x()), std::round(topLeft.y())), size);
}

QImage cropTransparent(const QImage& img, QRect* where)
{
    int x0 = img.width(), y0 = img.height(), x1 = -1, y1 = -1;
    for (int y = 0; y < img.height(); ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            if (qAlpha(row[x])) {
                x0 = std::min(x0, x), x1 = std::max(x1, x);
                y0 = std::min(y0, y), y1 = std::max(y1, y);
            }
        }
    }
    if (x1 < 0) {
        if (where)
            *where = QRect();
        return QImage();
    }
    const QRect r(QPoint(x0, y0), QPoint(x1, y1));
    if (where)
        *where = r;
    return r == img.rect() ? img : img.copy(r);
}

} // namespace flippad::media
