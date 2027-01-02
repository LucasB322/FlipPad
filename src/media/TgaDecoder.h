#pragma once
#include <QByteArray>
#include <QImage>
#include <QSize>
#include <QString>

namespace flippad::media {

// Decodificador próprio de TGA (Truevision). O plugin TGA do Qt não lê RLE nem várias variações comuns, e o TGA é um
// formato pedido; com um decodificador próprio ele funciona igual em todas as plataformas.
// Aceita: tipos 1/2/3 (paleta, cores, cinza) e 9/10/11 (as mesmas com RLE); 8, 15, 16, 24 e 32 bits; origem em
// qualquer canto; alfa de 1 ou 8 bits. Tudo é conferido contra o tamanho do arquivo.
struct TgaHeader {
    int idLength = 0, colorMapType = 0, imageType = 0;
    int mapFirst = 0, mapLength = 0, mapDepth = 0;
    int width = 0, height = 0, depth = 0, descriptor = 0;
    bool valid = false;
};

TgaHeader readTgaHeader(const QByteArray& data);
// Imagem ARGB32 (não pré-multiplicada). `maxPixels` protege contra cabeçalhos enormes (conferido antes de alocar).
QImage decodeTga(const QByteArray& data, qint64 maxPixels, QString* error);

} // namespace flippad::media
