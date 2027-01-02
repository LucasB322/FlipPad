#pragma once
#include <QByteArray>
#include <QSize>
#include <QString>
#include <QStringList>

namespace flippad::media {

// Limites da importação: protegem a memória contra arquivos enormes ou malformados (um PNG pequeno pode declarar
// 60000 x 60000 pixels). Tudo é conferido ANTES de decodificar.
struct ImportLimits {
    qint64 maxFileBytes = 256LL * 1024 * 1024;   // arquivo de imagem/GIF/fonte
    qint64 maxAudioBytes = 100LL * 1024 * 1024;  // arquivo de áudio (= AudioTrack::kMaxDataBytes)
    qint64 maxSourcePixels = 120'000'000;        // dimensões declaradas no cabeçalho (ex.: 12000 x 10000)
    int maxDecodeSide = 8192;                    // a decodificação é reduzida para caber nisto (o resto seria desperdício)
    int allocationLimitMB = 512;                 // teto de memória do decodificador do Qt por imagem
    int maxGifFrames = 2000;
    qint64 maxVideoBytes = 1024LL * 1024 * 1024; // vídeo MP4/MOV (= MediaAsset::kMaxVideoBytes)
};

enum class FileKind { Unknown, Image, AnimatedGif, Audio, Font, Video };

// Resultado da inspeção de um arquivo pelo CONTEÚDO (assinatura dos primeiros bytes), não pela extensão: um .png que é
// texto é recusado, e um JPEG chamado .png é lido como JPEG. A extensão só decide o TGA, que não tem assinatura.
struct FileProbe {
    FileKind kind = FileKind::Unknown;
    QString format;     // png, jpeg, gif, tiff, tga, heic, webp, bmp | wav, aiff, mp3, flac, aac, m4a | ttf, otf, ttc | mp4, mov
    QString label;      // nome legível ("PNG", "JPEG", "GIF animado", "MP3", "TrueType"...)
    bool supported = false;
    QSize size;         // imagens (do cabeçalho; nada é decodificado)
    int frameCount = 0; // GIF
    QString error;      // mensagem clara quando não dá para importar
    bool ok() const { return supported && error.isEmpty(); }
};

// Reconhece o tipo pelos bytes iniciais (pelo menos 64, se o arquivo tiver). `fileName` só serve para o TGA.
FileProbe identify(const QByteArray& head, qint64 fileSize, const QString& fileName);
// Inspeciona um arquivo inteiro: tipo, tamanho, dimensões (imagens), quadros (GIF) e limites.
FileProbe probeFile(const QString& path, const ImportLimits& limits = {});

// Formatos de imagem que ESTE aparelho decodifica (plugins do Qt presentes), dentre os que o FlipPad aceita.
QStringList supportedImageFormats();      // ex.: {"png","jpeg","gif","tiff","tga","webp","bmp"} (+ "heic" se houver)
bool imageFormatSupported(const QString& format);
QStringList imageExtensions();            // para o seletor de arquivos: "*.png", "*.jpg", ...

} // namespace flippad::media
