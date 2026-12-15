#pragma once
#include <QColor>
#include <QHash>
#include <QList>
#include <QSize>
#include <QString>

#include "domain/Ids.h"

namespace flippad {

// O QUE exportar e COMO (V.3 fase 8). Só dados: quem decide o que é possível nesta plataforma é a combinação destas
// escolhas com as capacidades do backend de mídia (MediaCapabilities) e dos formatos de imagem (imageFormatAvailable).

enum class ExportKind { Video, Gif, Image, ImageSequence };
enum class ImageFormat { Png, Jpg, Tiff, Tga, Bmp, Webp };
enum class ResolutionPreset { Document, P480, P720, P1080, P2160, Custom };
enum class ExportPlayback { OneShot, PingPong };

enum class VideoContainer { Mp4, Mov };
enum class VideoCodec { H264, Hevc, ProRes };
enum class AudioCodec { None, Aac, Pcm };
enum class ProResProfile { Proxy = 0, Lt = 1, Standard = 2, Hq = 3, P4444 = 4, P4444Xq = 5 };
enum class ExportQuality { Low, Medium, High, Max };

enum class GifPaletteMode { Adaptive, Custom };
enum class GifTiming { Auto, Custom };
enum class GifDither { None, FloydSteinberg, Ordered };

struct ResolutionSpec {
    ResolutionPreset preset = ResolutionPreset::Document;
    int customWidth = 0;  // personalizada: largura OU altura (a outra sai da proporção do documento)
    int customHeight = 0;
    friend bool operator==(const ResolutionSpec&, const ResolutionSpec&) = default;
};

struct VideoSettings {
    VideoContainer container = VideoContainer::Mp4;
    VideoCodec codec = VideoCodec::H264;
    ProResProfile proresProfile = ProResProfile::Hq;
    ExportQuality quality = ExportQuality::High;
    AudioCodec audio = AudioCodec::Aac;
    friend bool operator==(const VideoSettings&, const VideoSettings&) = default;
};

struct GifSettings {
    static constexpr int kMinColors = 2;
    static constexpr int kMaxColors = 256;
    static constexpr int kMinDelayCs = 2; // abaixo disso os navegadores trocam por 10 cs
    int colors = 256;
    GifPaletteMode paletteMode = GifPaletteMode::Adaptive;
    QList<QRgb> customPalette;  // 2..256 cores (opacas); com transparência, no máximo 255
    int alphaThreshold = 128;   // com transparência: alfa < limiar = transparente; senão, opaco
    GifTiming timing = GifTiming::Auto;
    QHash<FrameId, int> customDelayMs; // durações personalizadas por QUADRO do projeto (vale também na volta do Ping Pong)
    int defaultCustomDelayMs = 100;    // quadros sem duração própria no modo personalizado
    int loopCount = 0;                  // 0 = repetir sempre; N = tocar N vezes no total; -1 = sem laço (toca uma vez)
    GifDither dither = GifDither::FloydSteinberg;
    double ditherStrength = 1.0;        // 0..1 (dithering ordenado)
    friend bool operator==(const GifSettings&, const GifSettings&) = default;
};

struct ExportSettings {
    ExportKind kind = ExportKind::Video;
    ImageFormat imageFormat = ImageFormat::Png;
    int jpegQuality = 90;          // 1..100 (JPG e WebP)
    bool expandHolds = true;       // sequência: um arquivo por tick (toca na taxa do projeto) ou um por quadro
    ResolutionSpec resolution;
    ExportPlayback playback = ExportPlayback::OneShot;
    bool transparent = false;      // sem o papel (só se o formato e o codec tiverem alfa)
    bool includeAudio = true;      // vídeo: a faixa complementar, se houver
    VideoSettings video;
    GifSettings gif;
    friend bool operator==(const ExportSettings&, const ExportSettings&) = default;
};

// ---- tamanho de saída

inline constexpr int kMaxExportSide = 8192;
inline constexpr int kMinExportSide = 16;

// Tamanho final, SEMPRE com a proporção do documento: "480p".."4K" fixam o LADO MENOR (um documento em pé de 1080p sai
// 1080 x 1920); "personalizada" usa a largura (ou, sem ela, a altura) e calcula a outra. Limitado a 16..8192 px por
// lado, encolhendo os dois lados juntos. `even` = lados pares (vídeo 4:2:0 exige); o arredondamento muda a proporção em
// menos de 1 px.
QSize exportSize(QSize document, const ResolutionSpec& spec, bool even);
int presetShortSide(ResolutionPreset preset); // 480, 720, 1080, 2160 (0 = não é de lado fixo)
QString resolutionLabel(ResolutionPreset preset);

// ---- formatos de imagem

QString imageFormatName(ImageFormat format);   // "PNG", "JPG", ...
QString imageFormatSuffix(ImageFormat format); // "png", "jpg", "tif", "tga", "bmp"
bool imageFormatHasAlpha(ImageFormat format);  // PNG, TIFF e TGA; JPG e BMP não (BMP sai em 24 bits, o mais compatível)
bool imageFormatAvailable(ImageFormat format); // TIFF depende do plugin do Qt; o resto é garantido (TGA é nosso)

QString videoContainerName(VideoContainer container);
QString videoContainerSuffix(VideoContainer container);
QString videoCodecName(VideoCodec codec);
QString audioCodecName(AudioCodec codec);
QString proresProfileName(ProResProfile profile);
bool proresProfileHasAlpha(ProResProfile profile);

// Interpretação de uma paleta digitada ("#ff0000 00ff00, 0000FF"): cores válidas na ordem, sem repetir. `error` explica
// o primeiro trecho que não é cor.
QList<QRgb> parsePalette(const QString& text, QString* error = nullptr);
QString paletteToText(const QList<QRgb>& colors);

} // namespace flippad
