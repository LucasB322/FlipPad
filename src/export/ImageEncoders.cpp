#include "export/ImageEncoders.h"

#include <algorithm>
#include <cstring>

#include <QBuffer>
#include <QImageWriter>
#include <QPainter>

#include "domain/Language.h"
#include "drawing/Paper.h"

namespace flippad {

QImage finishFrame(const QImage& composed, QSize outputSize, bool transparent)
{
    QImage scaled = composed.size() == outputSize
                        ? composed
                        : composed.scaled(outputSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    if (scaled.format() != QImage::Format_ARGB32_Premultiplied)
        scaled = scaled.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (transparent)
        return scaled;
    QImage out(outputSize, QImage::Format_ARGB32_Premultiplied);
    out.fill(paperColor());
    QPainter p(&out);
    p.drawImage(0, 0, scaled);
    return out;
}

namespace {

QImage onPaper(const QImage& image)
{
    QImage out(image.size(), QImage::Format_RGB32);
    out.fill(paperColor());
    QPainter p(&out);
    p.drawImage(0, 0, image);
    return out;
}

void putLe16(QByteArray& b, int v)
{
    b.append(char(v & 0xFF));
    b.append(char((v >> 8) & 0xFF));
}

} // namespace

QByteArray encodeTga(const QImage& source, bool alpha, bool rle)
{
    const QImage img = source.convertToFormat(QImage::Format_ARGB32); // não pré-multiplicado: B G R A na memória (LE)
    const int w = img.width();
    const int h = img.height();
    const int bpp = alpha ? 4 : 3;
    QByteArray out;
    out.reserve(18 + w * h * bpp / (rle ? 2 : 1));
    out.append(char(0));               // sem campo de identificação
    out.append(char(0));               // sem mapa de cores
    out.append(char(rle ? 10 : 2));    // true color (RLE ou não)
    out.append(QByteArray(5, '\0'));   // especificação do mapa de cores
    putLe16(out, 0);
    putLe16(out, 0);
    putLe16(out, w);
    putLe16(out, h);
    out.append(char(alpha ? 32 : 24));
    out.append(char((alpha ? 8 : 0) | 0x20)); // bits de alfa + origem no topo
    const auto pixel = [&](const uchar* p) { return QByteArray(reinterpret_cast<const char*>(p), bpp); };
    for (int y = 0; y < h; ++y) {
        const uchar* line = img.constScanLine(y);
        if (!rle) {
            for (int x = 0; x < w; ++x)
                out.append(reinterpret_cast<const char*>(line + x * 4), bpp);
            continue;
        }
        int x = 0;
        while (x < w) { // pacotes por linha (a especificação recomenda não atravessar linhas)
            int run = 1;
            while (x + run < w && run < 128 && std::memcmp(line + (x + run) * 4, line + x * 4, size_t(bpp)) == 0)
                ++run;
            if (run > 1) {
                out.append(char(0x80 | (run - 1)));
                out.append(pixel(line + x * 4));
                x += run;
                continue;
            }
            int raw = 1;
            while (x + raw < w && raw < 128 &&
                   !(x + raw + 1 < w && std::memcmp(line + (x + raw) * 4, line + (x + raw + 1) * 4, size_t(bpp)) == 0))
                ++raw;
            out.append(char(raw - 1));
            for (int i = 0; i < raw; ++i)
                out.append(reinterpret_cast<const char*>(line + (x + i) * 4), bpp);
            x += raw;
        }
    }
    // rodapé TGA 2.0 (sem extensões)
    out.append(QByteArray(8, '\0'));
    out.append("TRUEVISION-XFILE.");
    out.append(char(0));
    return out;
}

QByteArray encodeImage(const QImage& image, ImageFormat format, int jpegQuality, bool keepAlpha, QString* error)
{
    const bool alpha = keepAlpha && imageFormatHasAlpha(format);
    if (format == ImageFormat::Tga)
        return encodeTga(alpha ? image : onPaper(image), alpha);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer;
    writer.setDevice(&buffer);
    QImage toWrite;
    switch (format) {
    case ImageFormat::Png:
        writer.setFormat("png");
        toWrite = alpha ? image.convertToFormat(QImage::Format_ARGB32) : onPaper(image).convertToFormat(QImage::Format_RGB888);
        break;
    case ImageFormat::Jpg:
        writer.setFormat("jpeg");
        writer.setQuality(std::clamp(jpegQuality, 1, 100));
        toWrite = onPaper(image).convertToFormat(QImage::Format_RGB888);
        break;
    case ImageFormat::Tiff:
        writer.setFormat("tiff");
        writer.setCompression(1); // LZW (sem perdas)
        toWrite = alpha ? image.convertToFormat(QImage::Format_ARGB32) : onPaper(image).convertToFormat(QImage::Format_RGB888);
        break;
    case ImageFormat::Bmp:
        writer.setFormat("bmp");
        toWrite = onPaper(image).convertToFormat(QImage::Format_RGB888);
        break;
    case ImageFormat::Webp: // Mega Update: qualidade 100 = sem perdas no plugin do Qt
        writer.setFormat("webp");
        writer.setQuality(std::clamp(jpegQuality, 1, 100));
        toWrite = alpha ? image.convertToFormat(QImage::Format_ARGB32) : onPaper(image).convertToFormat(QImage::Format_RGB888);
        break;
    case ImageFormat::Tga:
        break;
    }
    if (!writer.write(toWrite)) {
        if (error)
            *error = say("Falha ao codificar %1: %2").arg(imageFormatName(format), writer.errorString());
        return {};
    }
    return bytes;
}

} // namespace flippad
