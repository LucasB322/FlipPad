#pragma once
#include <memory>
#include <vector>

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QIODevice>
#include <QList>

#include "export/ExportSettings.h"

namespace flippad {

// Codificador GIF próprio (V.3 fase 8): não depende do FFmpeg, então GIF existe em toda plataforma, e a MESMA conta
// de paleta e dithering serve à prévia e ao arquivo.

struct GifPalette {
    QList<QRgb> colors;        // cores opacas, na ordem dos índices
    int transparentIndex = -1; // índice reservado à transparência (-1 = sem)
    int size() const { return int(colors.size()) + (transparentIndex >= 0 ? 1 : 0); }
};

// Amostra de um quadro finalizado para montar a paleta: reduzida de forma determinística para caber em 256 x 256 (a
// prévia e a exportação amostram as mesmas imagens, então chegam à MESMA paleta).
QImage gifPaletteSample(const QImage& finished);

// Paleta adaptativa (median cut sobre um histograma de 15 bits, refinada por 3 rodadas de k-means) com no máximo
// `settings.colors` entradas (uma delas é a transparente, se houver), ou a paleta personalizada. Cores de pixels com alfa
// abaixo do limiar não entram (viram transparentes); as outras entram sem pré-multiplicação.
GifPalette buildGifPalette(const QList<QImage>& samples, const GifSettings& settings, bool transparent);

// Converte quadros finalizados (ARGB32 pré-multiplicado) em índices da paleta, com o dithering escolhido:
// Floyd-Steinberg (difusão serpentina; a transparência não recebe nem espalha erro) ou ordenado (Bayer 8x8, intensidade
// 0..1). A cor mais próxima usa distância ponderada (2,4,3) com cache de 18 bits; cores exatas da paleta saem exatas.
class GifQuantizer {
public:
    GifQuantizer(GifPalette palette, GifDither dither, double strength, bool transparent, int alphaThreshold);
    QByteArray indices(const QImage& frame) const;
    QImage toImage(const QByteArray& indices, QSize size) const; // como o GIF vai aparecer (prévia)
    const GifPalette& palette() const { return palette_; }
    int nearest(int r, int g, int b) const;

private:
    GifPalette palette_;
    GifDither dither_;
    double strength_;
    bool transparent_;
    int alphaThreshold_;
    QHash<QRgb, int> exact_;
    mutable std::vector<qint16> lut_;
};

// Grava o GIF89a em fluxo (quadro a quadro), sem guardar a animação inteira na memória.
//  - opaco: cada quadro grava só o retângulo que mudou em relação ao anterior (descarte "não descartar");
//  - transparente: descarte "restaurar o fundo" (senão a transparência mostraria o quadro anterior), recortado na área
//    com tinta;
//  - quadros consecutivos iguais viram um só, com as durações somadas (a duração total não muda);
//  - laço: extensão NETSCAPE2.0 (0 = sempre; N = tocar N vezes; sem extensão = uma vez).
class GifWriter {
public:
    GifWriter(QIODevice* device, QSize size, GifPalette palette, int loopCount);
    bool addFrame(const QByteArray& indices, int delayCs);
    bool finish();
    int framesWritten() const { return written_; }
    QString error() const { return error_; }

private:
    struct Pending {
        QByteArray indices;
        int delayCs = 0;
    };
    bool writeHeader();
    bool writeFrame(const Pending& frame, const QByteArray* previous);
    bool put(const QByteArray& bytes);

    QIODevice* device_;
    QSize size_;
    GifPalette palette_;
    int loopCount_;
    bool headerDone_ = false;
    bool havePending_ = false;
    Pending pending_;
    QByteArray lastWritten_; // índices do último quadro gravado (para o retângulo que mudou)
    int written_ = 0;
    QString error_;
};

// LZW do GIF (exposto para os testes): `minCodeSize` 2..8; devolve os bytes já em sub-blocos de até 255 + terminador.
QByteArray gifLzwEncode(const QByteArray& indices, int minCodeSize);

} // namespace flippad
