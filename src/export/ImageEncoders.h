#pragma once
#include <QByteArray>
#include <QImage>
#include <QSize>
#include <QString>

#include "export/ExportSettings.h"

namespace flippad {

// "Filtros" de saída aplicados a cada quadro composto (V.3 fase 8), na ordem:
//  1. reamostragem para o tamanho de saída (reduzir: média de área; ampliar: bilinear — o desenho é rasterizado no
//     tamanho do documento, então ampliar não cria detalhe novo);
//  2. fundo: com transparência, nada é incorporado (o papel nem é pintado; o xadrez é só da interface e nunca chega
//     aqui); sem transparência, o papel por baixo de tudo, resultado opaco.
// Entrada: o quadro composto SEM papel (ARGB32 pré-multiplicado, tamanho do documento). Saída: ARGB32 pré-multiplicado.
QImage finishFrame(const QImage& composedWithoutPaper, QSize outputSize, bool transparent);

// Codifica uma imagem já finalizada. Formatos sem alfa (JPG, BMP) recebem o papel por baixo se ainda houver
// transparência (nunca preto). JPEG: `jpegQuality` 1..100. TGA: codificador próprio, 32 bits com alfa (RLE) ou 24 bits.
QByteArray encodeImage(const QImage& image, ImageFormat format, int jpegQuality, bool keepAlpha, QString* error);

// TGA (Truevision): tipo 10 (RLE) ou 2, origem no canto superior esquerdo, BGRA 32 bits com 8 bits de alfa (descritor
// 0x28) ou BGR 24 bits. Lido de volta pelo decodificador da fase 7, pelo Pillow e pelo FFmpeg nos testes.
QByteArray encodeTga(const QImage& image, bool alpha, bool rle = true);

} // namespace flippad
