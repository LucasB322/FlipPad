#include "media/TgaDecoder.h"

#include <algorithm>
#include <vector>

namespace flippad::media {

TgaHeader readTgaHeader(const QByteArray& d)
{
    TgaHeader h;
    if (d.size() < 18)
        return h;
    const auto u8 = [&](int i) { return int(uchar(d[i])); };
    const auto le16 = [&](int i) { return u8(i) | (u8(i + 1) << 8); };
    h.idLength = u8(0);
    h.colorMapType = u8(1);
    h.imageType = u8(2);
    h.mapFirst = le16(3);
    h.mapLength = le16(5);
    h.mapDepth = u8(7);
    h.width = le16(12);
    h.height = le16(14);
    h.depth = u8(16);
    h.descriptor = u8(17);
    const int base = h.imageType & 7;
    const bool typeOk = (h.imageType & ~8) >= 1 && (h.imageType & ~8) <= 3;
    const bool depthOk = base == 1 ? h.depth == 8 : base == 3 ? (h.depth == 8 || h.depth == 16)
                                                              : (h.depth == 15 || h.depth == 16 || h.depth == 24 || h.depth == 32);
    const bool mapOk = base == 1 ? (h.colorMapType == 1 && h.mapLength > 0 &&
                                    (h.mapDepth == 15 || h.mapDepth == 16 || h.mapDepth == 24 || h.mapDepth == 32))
                                 : h.colorMapType <= 1;
    h.valid = typeOk && depthOk && mapOk && h.width > 0 && h.height > 0;
    return h;
}

namespace {

QRgb color16(int v, bool alphaBit)
{
    const int r = (v >> 10) & 31, g = (v >> 5) & 31, b = v & 31;
    return qRgba((r << 3) | (r >> 2), (g << 3) | (g >> 2), (b << 3) | (b >> 2), alphaBit ? ((v & 0x8000) ? 255 : 0) : 255);
}

QRgb readColor(const uchar* p, int depth, int alphaBits)
{
    switch (depth) {
    case 15:
    case 16: return color16(p[0] | (p[1] << 8), depth == 16 && alphaBits == 1);
    case 24: return qRgb(p[2], p[1], p[0]);
    case 32: return qRgba(p[2], p[1], p[0], p[3]);
    }
    return 0;
}

} // namespace

QImage decodeTga(const QByteArray& d, qint64 maxPixels, QString* error)
{
    const auto fail = [&](const QString& why) {
        if (error)
            *error = why;
        return QImage();
    };
    const TgaHeader h = readTgaHeader(d);
    if (!h.valid)
        return fail(QStringLiteral("TGA com cabeçalho inválido ou tipo não suportado"));
    if (qint64(h.width) * h.height > maxPixels)
        return fail(QStringLiteral("TGA grande demais (%1 x %2)").arg(h.width).arg(h.height));
    const int base = h.imageType & 7;
    const bool rle = h.imageType & 8;
    const int alphaBits = h.descriptor & 0x0F;
    qsizetype pos = 18 + h.idLength;
    // paleta
    std::vector<QRgb> palette;
    if (h.colorMapType == 1) {
        const int entryBytes = (h.mapDepth + 7) / 8;
        if (pos + qsizetype(h.mapLength) * entryBytes > d.size())
            return fail(QStringLiteral("TGA truncado (paleta)"));
        palette.resize(size_t(h.mapFirst + h.mapLength), qRgba(0, 0, 0, 255));
        for (int i = 0; i < h.mapLength; ++i)
            palette[size_t(h.mapFirst + i)] = readColor(reinterpret_cast<const uchar*>(d.constData() + pos + qsizetype(i) * entryBytes),
                                                        h.mapDepth, h.mapDepth == 32 ? 8 : 1);
        pos += qsizetype(h.mapLength) * entryBytes;
    }
    const int bpp = (h.depth + 7) / 8;
    const qint64 count = qint64(h.width) * h.height;
    std::vector<QRgb> pixels(static_cast<size_t>(count));
    const auto decodeOne = [&](const uchar* p) -> QRgb {
        if (base == 1) {
            const int index = bpp == 2 ? (p[0] | (p[1] << 8)) : p[0];
            return index < int(palette.size()) ? palette[size_t(index)] : qRgba(0, 0, 0, 255);
        }
        if (base == 3)
            return bpp == 2 ? qRgba(p[0], p[0], p[0], p[1]) : qRgb(p[0], p[0], p[0]);
        return readColor(p, h.depth, alphaBits);
    };
    const uchar* src = reinterpret_cast<const uchar*>(d.constData());
    if (!rle) {
        if (pos + count * bpp > d.size())
            return fail(QStringLiteral("TGA truncado (pixels)"));
        for (qint64 i = 0; i < count; ++i)
            pixels[size_t(i)] = decodeOne(src + pos + i * bpp);
    } else {
        qint64 i = 0;
        while (i < count) {
            if (pos >= d.size())
                return fail(QStringLiteral("TGA truncado (RLE)"));
            const int packet = src[pos++];
            const qint64 n = std::min<qint64>((packet & 0x7F) + 1, count - i); // um pacote não pode passar do fim
            if (packet & 0x80) {
                if (pos + bpp > d.size())
                    return fail(QStringLiteral("TGA truncado (RLE)"));
                const QRgb c = decodeOne(src + pos);
                pos += bpp;
                for (qint64 k = 0; k < n; ++k)
                    pixels[size_t(i + k)] = c;
            } else {
                if (pos + n * bpp > d.size())
                    return fail(QStringLiteral("TGA truncado (RLE)"));
                for (qint64 k = 0; k < n; ++k)
                    pixels[size_t(i + k)] = decodeOne(src + pos + k * bpp);
                pos += n * bpp;
            }
            i += n;
        }
    }
    // 32 bits com alfa declarado 0: muitos programas gravam assim. Se todo alfa for 0, a imagem é opaca.
    if (h.depth == 32 && alphaBits == 0) {
        const bool allZero = std::all_of(pixels.begin(), pixels.end(), [](QRgb c) { return qAlpha(c) == 0; });
        if (allZero)
            for (QRgb& c : pixels)
                c |= 0xFF000000u;
    }
    QImage out(h.width, h.height, QImage::Format_ARGB32);
    if (out.isNull())
        return fail(QStringLiteral("memória insuficiente para o TGA"));
    const bool topDown = h.descriptor & 0x20, rightToLeft = h.descriptor & 0x10;
    for (int y = 0; y < h.height; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(out.scanLine(topDown ? y : h.height - 1 - y));
        const QRgb* in = pixels.data() + qsizetype(y) * h.width;
        for (int x = 0; x < h.width; ++x)
            row[rightToLeft ? h.width - 1 - x : x] = in[x];
    }
    return out;
}

} // namespace flippad::media
