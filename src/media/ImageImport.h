#pragma once
#include <QImage>
#include <QRectF>
#include <QSize>
#include <QString>

#include "media/FileProbe.h"

namespace flippad::media {

struct DecodedImage {
    QImage image;          // ARGB32 pré-multiplicado (a transparência do arquivo é preservada)
    QSize sourceSize;      // tamanho no arquivo (já com a orientação EXIF aplicada)
    bool reduced = false;  // decodificada menor que o original (para caber em maxSize)
    bool hasAlpha = false; // o arquivo tem canal alfa
    QString error;
    bool ok() const { return error.isEmpty() && !image.isNull(); }
};

// Decodifica uma imagem respeitando os limites: dimensões do cabeçalho conferidas ANTES de alocar, decodificação já
// reduzida quando o original passa de `maxSize` (o JPEG reduz durante a decodificação, sem o pico do tamanho cheio),
// orientação EXIF aplicada e teto de memória do decodificador. `maxSize` vazio = só os limites.
DecodedImage decodeImage(const QString& path, QSize maxSize, const ImportLimits& limits = {});

// Retângulo onde a imagem entra no quadro: "fit" = cabe no Stage, centralizada (sem ampliar além de 100%);
// "original" = tamanho real (1 pixel da imagem = 1 pixel do quadro), centralizada no Stage.
QRectF placementRect(QSize image, QSize stage, bool fit);

// Retira as bordas totalmente transparentes. Devolve a parte com conteúdo e onde ela estava (vazia se tudo é transparente).
QImage cropTransparent(const QImage& premultiplied, QRect* where);

} // namespace flippad::media
