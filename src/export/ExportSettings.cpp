#include "export/ExportSettings.h"

#include <algorithm>
#include <cmath>

#include <QImageWriter>
#include <QRegularExpression>

namespace flippad {

int presetShortSide(ResolutionPreset preset)
{
    switch (preset) {
    case ResolutionPreset::P480: return 480;
    case ResolutionPreset::P720: return 720;
    case ResolutionPreset::P1080: return 1080;
    case ResolutionPreset::P2160: return 2160;
    case ResolutionPreset::Document:
    case ResolutionPreset::Custom: return 0;
    }
    return 0;
}

QString resolutionLabel(ResolutionPreset preset)
{
    switch (preset) {
    case ResolutionPreset::Document: return QStringLiteral("Documento");
    case ResolutionPreset::P480: return QStringLiteral("480p");
    case ResolutionPreset::P720: return QStringLiteral("720p");
    case ResolutionPreset::P1080: return QStringLiteral("1080p");
    case ResolutionPreset::P2160: return QStringLiteral("4K");
    case ResolutionPreset::Custom: return QStringLiteral("Personalizada");
    }
    return {};
}

namespace {

int roundSide(double v, bool even)
{
    int n = int(std::lround(v));
    if (even)
        n = std::max(2, int(std::lround(v / 2.0)) * 2);
    return std::max(1, n);
}

} // namespace

QSize exportSize(QSize document, const ResolutionSpec& spec, bool even)
{
    const double dw = std::max(1, document.width());
    const double dh = std::max(1, document.height());
    double w = dw;
    double h = dh;
    if (const int shortSide = presetShortSide(spec.preset)) {
        const double s = shortSide / std::min(dw, dh);
        w = dw * s;
        h = dh * s;
    } else if (spec.preset == ResolutionPreset::Custom) {
        if (spec.customWidth > 0) {
            w = spec.customWidth;
            h = w * dh / dw;
        } else if (spec.customHeight > 0) {
            h = spec.customHeight;
            w = h * dw / dh;
        }
    }
    // limites: encolhe (ou cresce) os dois lados juntos, mantendo a proporção
    const double maxSide = std::max(w, h);
    if (maxSide > kMaxExportSide) {
        w *= kMaxExportSide / maxSide;
        h *= kMaxExportSide / maxSide;
    }
    const double minSide = std::min(w, h);
    if (minSide < kMinExportSide && std::max(w, h) * kMinExportSide / minSide <= kMaxExportSide) {
        w *= kMinExportSide / minSide;
        h *= kMinExportSide / minSide;
    }
    return {std::min(kMaxExportSide, roundSide(w, even)), std::min(kMaxExportSide, roundSide(h, even))};
}

QString imageFormatName(ImageFormat format)
{
    switch (format) {
    case ImageFormat::Png: return QStringLiteral("PNG");
    case ImageFormat::Jpg: return QStringLiteral("JPG");
    case ImageFormat::Tiff: return QStringLiteral("TIFF");
    case ImageFormat::Tga: return QStringLiteral("TGA");
    case ImageFormat::Bmp: return QStringLiteral("BMP");
    case ImageFormat::Webp: return QStringLiteral("WebP");
    }
    return {};
}

QString imageFormatSuffix(ImageFormat format)
{
    switch (format) {
    case ImageFormat::Png: return QStringLiteral("png");
    case ImageFormat::Jpg: return QStringLiteral("jpg");
    case ImageFormat::Tiff: return QStringLiteral("tif");
    case ImageFormat::Tga: return QStringLiteral("tga");
    case ImageFormat::Bmp: return QStringLiteral("bmp");
    case ImageFormat::Webp: return QStringLiteral("webp");
    }
    return {};
}

bool imageFormatHasAlpha(ImageFormat format)
{
    return format == ImageFormat::Png || format == ImageFormat::Tiff || format == ImageFormat::Tga || format == ImageFormat::Webp;
}

bool imageFormatAvailable(ImageFormat format)
{
    switch (format) {
    case ImageFormat::Png: return QImageWriter::supportedImageFormats().contains("png");
    case ImageFormat::Jpg: return QImageWriter::supportedImageFormats().contains("jpeg");
    case ImageFormat::Tiff: return QImageWriter::supportedImageFormats().contains("tiff");
    case ImageFormat::Tga: return true; // codificador próprio
    case ImageFormat::Bmp: return QImageWriter::supportedImageFormats().contains("bmp");
    case ImageFormat::Webp: return QImageWriter::supportedImageFormats().contains("webp"); // plugin qtimageformats
    }
    return false;
}

QString videoContainerName(VideoContainer container)
{
    return container == VideoContainer::Mp4 ? QStringLiteral("MP4") : QStringLiteral("MOV");
}

QString videoContainerSuffix(VideoContainer container)
{
    return container == VideoContainer::Mp4 ? QStringLiteral("mp4") : QStringLiteral("mov");
}

QString videoCodecName(VideoCodec codec)
{
    switch (codec) {
    case VideoCodec::H264: return QStringLiteral("H.264");
    case VideoCodec::Hevc: return QStringLiteral("HEVC/H.265");
    case VideoCodec::ProRes: return QStringLiteral("Apple ProRes");
    }
    return {};
}

QString audioCodecName(AudioCodec codec)
{
    switch (codec) {
    case AudioCodec::None: return QStringLiteral("Sem áudio");
    case AudioCodec::Aac: return QStringLiteral("AAC");
    case AudioCodec::Pcm: return QStringLiteral("PCM linear");
    }
    return {};
}

QString proresProfileName(ProResProfile profile)
{
    switch (profile) {
    case ProResProfile::Proxy: return QStringLiteral("Proxy");
    case ProResProfile::Lt: return QStringLiteral("LT");
    case ProResProfile::Standard: return QStringLiteral("422");
    case ProResProfile::Hq: return QStringLiteral("422 HQ");
    case ProResProfile::P4444: return QStringLiteral("4444");
    case ProResProfile::P4444Xq: return QStringLiteral("4444 XQ");
    }
    return {};
}

bool proresProfileHasAlpha(ProResProfile profile)
{
    return profile == ProResProfile::P4444 || profile == ProResProfile::P4444Xq;
}

QList<QRgb> parsePalette(const QString& text, QString* error)
{
    QList<QRgb> out;
    static const QRegularExpression sep(QStringLiteral("[\\s,;]+"));
    for (QString token : text.split(sep, Qt::SkipEmptyParts)) {
        if (token.startsWith(QLatin1Char('#')))
            token.remove(0, 1);
        bool ok = token.size() == 6 || token.size() == 3;
        uint v = ok ? token.toUInt(&ok, 16) : 0;
        if (!ok) {
            if (error && error->isEmpty())
                *error = QStringLiteral("\"%1\" não é uma cor (use #RRGGBB).").arg(token);
            continue;
        }
        if (token.size() == 3)
            v = ((v >> 8 & 0xF) * 0x11) << 16 | ((v >> 4 & 0xF) * 0x11) << 8 | (v & 0xF) * 0x11;
        const QRgb c = qRgb(int(v >> 16 & 0xFF), int(v >> 8 & 0xFF), int(v & 0xFF));
        if (!out.contains(c))
            out << c;
    }
    return out;
}

QString paletteToText(const QList<QRgb>& colors)
{
    QStringList parts;
    for (QRgb c : colors)
        parts << QColor(c).name(QColor::HexRgb);
    return parts.join(QLatin1Char(' '));
}

} // namespace flippad
