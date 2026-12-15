#include "media/FileProbe.h"

#include <QFile>
#include <QFileInfo>
#include <QImageReader>

#include "media/AudioCodec.h"
#include "media/FontFile.h"
#include "media/GifImport.h"
#include "media/TgaDecoder.h"

namespace flippad::media {

namespace {

// Ordem de exibição; o nome do formato é o do plugin do Qt.
const char* const kImageFormats[] = {"png", "jpeg", "gif", "tiff", "tga", "heic", "webp", "bmp"};

QString imageLabel(const QString& f)
{
    if (f == QLatin1String("jpeg"))
        return QStringLiteral("JPEG");
    if (f == QLatin1String("heic"))
        return QStringLiteral("HEIC");
    return f.toUpper();
}

FileProbe image(const QString& format)
{
    FileProbe p;
    p.kind = FileKind::Image;
    p.format = format;
    p.label = imageLabel(format);
    p.supported = imageFormatSupported(format);
    if (!p.supported)
        p.error = format == QLatin1String("heic")
                      ? QStringLiteral("HEIC não é suportado neste aparelho: converta a foto para JPG ou PNG")
                      : QStringLiteral("%1 não é suportado neste aparelho (falta o decodificador)").arg(p.label);
    return p;
}

FileProbe refused(const QString& why)
{
    FileProbe p;
    p.error = why;
    return p;
}

// TGA não tem assinatura: só é aceito com a extensão certa E um cabeçalho coerente.
bool looksLikeTga(const QByteArray& h, const QString& fileName)
{
    const QString ext = QFileInfo(fileName).suffix().toLower();
    if (ext != QLatin1String("tga") && ext != QLatin1String("tpic") && ext != QLatin1String("icb") && ext != QLatin1String("vda"))
        return false;
    if (h.size() < 18)
        return false;
    const int colorMapType = uchar(h[1]), type = uchar(h[2]);
    const int w = uchar(h[12]) | (uchar(h[13]) << 8), height = uchar(h[14]) | (uchar(h[15]) << 8), depth = uchar(h[16]);
    const bool typeOk = type == 1 || type == 2 || type == 3 || type == 9 || type == 10 || type == 11;
    const bool depthOk = depth == 8 || depth == 15 || depth == 16 || depth == 24 || depth == 32;
    return colorMapType <= 1 && typeOk && depthOk && w > 0 && height > 0;
}

} // namespace

QStringList supportedImageFormats()
{
    static const QStringList formats = [] {
        const QList<QByteArray> available = QImageReader::supportedImageFormats();
        QStringList out;
        for (const char* f : kImageFormats)
            if (available.contains(QByteArray(f)) || (QByteArray(f) == "heic" && available.contains("heif")) ||
                QByteArray(f) == "tga") // TGA: decodificador próprio (media/TgaDecoder), presente em toda plataforma
                out << QString::fromLatin1(f);
        return out;
    }();
    return formats;
}

bool imageFormatSupported(const QString& format)
{
    return supportedImageFormats().contains(format);
}

QStringList imageExtensions()
{
    QStringList out;
    for (const QString& f : supportedImageFormats()) {
        if (f == QLatin1String("jpeg"))
            out << QStringLiteral("*.jpg") << QStringLiteral("*.jpeg");
        else if (f == QLatin1String("tiff"))
            out << QStringLiteral("*.tif") << QStringLiteral("*.tiff");
        else if (f == QLatin1String("heic"))
            out << QStringLiteral("*.heic") << QStringLiteral("*.heif");
        else
            out << QStringLiteral("*.") + f;
    }
    return out;
}

FileProbe identify(const QByteArray& h, qint64 fileSize, const QString& fileName)
{
    if (fileSize <= 0 || h.isEmpty())
        return refused(QStringLiteral("o arquivo está vazio"));
    const auto u = [&](int i) { return i < h.size() ? uchar(h[i]) : 0; };
    // --- imagens
    if (h.startsWith("\x89PNG\r\n\x1a\n"))
        return image(QStringLiteral("png"));
    if (u(0) == 0xFF && u(1) == 0xD8 && u(2) == 0xFF)
        return image(QStringLiteral("jpeg"));
    if (h.startsWith("GIF87a") || h.startsWith("GIF89a"))
        return image(QStringLiteral("gif"));
    if (h.startsWith(QByteArray("II*\0", 4)) || h.startsWith(QByteArray("MM\0*", 4)))
        return image(QStringLiteral("tiff"));
    if (h.size() >= 12 && h.startsWith("RIFF") && h.mid(8, 4) == "WEBP")
        return image(QStringLiteral("webp"));
    if (h.startsWith("BM") && h.size() >= 26)
        return image(QStringLiteral("bmp"));
    if (h.size() >= 12 && h.mid(4, 4) == "ftyp") {
        const QByteArray brands = h.mid(8, qMin<qsizetype>(h.size() - 8, 40));
        if (brands.contains("heic") || brands.contains("heix") || brands.contains("hevc") || brands.contains("heim") ||
            brands.contains("heis") || brands.contains("mif1") || brands.contains("msf1"))
            return brands.contains("avif") ? refused(QStringLiteral("AVIF não é suportado: converta para JPG ou PNG"))
                                           : image(QStringLiteral("heic"));
        if (brands.startsWith("avif") || brands.startsWith("avis"))
            return refused(QStringLiteral("AVIF não é suportado: converta para JPG ou PNG"));
        // Mega Update: MP4/MOV de VÍDEO (as marcas de áudio — M4A, M4B, M4P — continuam áudio, logo abaixo)
        const QByteArray major = h.mid(8, 4);
        if (major != "M4A " && major != "M4B " && major != "M4P " && major != "F4A ") {
            FileProbe p;
            p.kind = FileKind::Video;
            p.format = major == "qt  " ? QStringLiteral("mov") : QStringLiteral("mp4");
            p.label = major == "qt  " ? QStringLiteral("vídeo MOV") : QStringLiteral("vídeo MP4");
            p.supported = true; // o FFmpeg decide de verdade (e diz se não tem vídeo)
            return p;
        }
    }
    if (h.size() >= 8 && (h.mid(4, 4) == "moov" || h.mid(4, 4) == "mdat" || h.mid(4, 4) == "wide")) { // QuickTime antigo
        FileProbe p;
        p.kind = FileKind::Video;
        p.format = QStringLiteral("mov");
        p.label = QStringLiteral("vídeo MOV");
        p.supported = true;
        return p;
    }
    if (h.startsWith("8BPS"))
        return refused(QStringLiteral("arquivos do Photoshop (PSD) não são aceitos: exporte como PNG"));
    if (looksLikeTga(h, fileName))
        return image(QStringLiteral("tga"));
    // --- áudio
    const AudioFormatInfo audio = identifyAudio(h);
    if (!audio.format.isEmpty()) {
        FileProbe p;
        p.kind = FileKind::Audio;
        p.format = audio.format;
        p.label = audio.label;
        p.supported = true; // a decodificação de verdade decide (formatos da plataforma podem falhar)
        return p;
    }
    if (!audio.error.isEmpty())
        return refused(audio.error);
    // --- fontes
    const QByteArray tag = h.left(4);
    if (tag == QByteArray("\0\1\0\0", 4) || tag == "OTTO" || tag == "true" || tag == "ttcf") {
        FileProbe p;
        p.kind = FileKind::Font;
        p.format = tag == "ttcf" ? QStringLiteral("ttc") : tag == "OTTO" ? QStringLiteral("otf") : QStringLiteral("ttf");
        p.label = tag == "ttcf" ? QStringLiteral("coleção TrueType (TTC)") : tag == "OTTO" ? QStringLiteral("OpenType (OTF)")
                                                                                        : QStringLiteral("TrueType (TTF)");
        p.supported = true;
        return p;
    }
    if (tag == "wOFF" || tag == "wOF2")
        return refused(QStringLiteral("fontes WOFF/WOFF2 (para a web) não são aceitas: use OTF, TTF ou TTC"));
    if (h.startsWith("%PDF"))
        return refused(QStringLiteral("PDF não é aceito: exporte a página como PNG ou JPG"));
    if (h.startsWith("PK\x03\x04"))
        return refused(QStringLiteral("arquivos compactados (ZIP) não são aceitos: extraia o arquivo antes"));
    if (h.startsWith("<svg") || h.startsWith("<?xml"))
        return refused(QStringLiteral("SVG não é aceito: exporte como PNG"));
    return refused(QStringLiteral("formato não reconhecido: o FlipPad importa imagens (JPG, PNG, WebP, TIFF, GIF, TGA, HEIC), "
                                  "vídeo (MP4, MOV), áudio (MP3, WAV, AIFF, CAF, FLAC, AAC, M4A, AC3) e fontes (OTF, TTF, TTC)"));
}

FileProbe probeFile(const QString& path, const ImportLimits& limits)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return refused(QStringLiteral("não foi possível abrir o arquivo: %1").arg(file.errorString()));
    const qint64 size = file.size();
    const QByteArray head = file.peek(64);
    FileProbe p = identify(head, size, QFileInfo(path).fileName());
    if (!p.error.isEmpty())
        return p;
    const qint64 maxBytes = p.kind == FileKind::Audio ? limits.maxAudioBytes
                            : p.kind == FileKind::Video ? limits.maxVideoBytes
                                                        : limits.maxFileBytes;
    if (size > maxBytes) {
        p.supported = false;
        p.error = QStringLiteral("arquivo grande demais (%1 MB; o máximo é %2 MB)").arg(size / (1024 * 1024)).arg(maxBytes / (1024 * 1024));
        return p;
    }
    if (p.kind == FileKind::Font) {
        const FontFileInfo font = inspectFont(file.readAll());
        if (!font.ok()) {
            p.supported = false;
            p.error = QStringLiteral("fonte inválida: %1").arg(font.error);
        }
        return p;
    }
    if (p.kind != FileKind::Image)
        return p;
    if (!p.supported)
        return p;
    QSize s;
    if (p.format == QLatin1String("tga")) {
        const TgaHeader tga = readTgaHeader(file.peek(18));
        if (tga.valid)
            s = QSize(tga.width, tga.height);
    } else {
        QImageReader reader(&file, p.format.toLatin1());
        s = reader.size();
    }
    if (!s.isValid() || s.isEmpty()) {
        p.supported = false;
        p.error = QStringLiteral("imagem %1 inválida ou corrompida (não foi possível ler o tamanho)").arg(p.label);
        return p;
    }
    p.size = s;
    if (qint64(s.width()) * s.height() > limits.maxSourcePixels) {
        p.supported = false;
        p.error = QStringLiteral("imagem grande demais (%1 x %2 pixels; o máximo é %3 megapixels)")
                      .arg(s.width()).arg(s.height()).arg(limits.maxSourcePixels / 1'000'000);
        return p;
    }
    if (p.format == QLatin1String("gif")) {
        file.seek(0);
        const GifInfo gif = scanGif(file.readAll(), limits.maxGifFrames);
        p.frameCount = int(gif.frames.size());
        if (gif.frames.isEmpty()) {
            p.supported = false;
            p.error = QStringLiteral("GIF inválido: %1").arg(gif.error);
            return p;
        }
        if (p.frameCount > 1) {
            p.kind = FileKind::AnimatedGif;
            p.label = QStringLiteral("GIF animado");
        }
        if (!gif.error.isEmpty() && gif.error.contains(QLatin1String("demais"))) {
            p.supported = false;
            p.error = gif.error;
        }
    }
    return p;
}

} // namespace flippad::media
