#pragma once
#include <QColor>
#include <QImage>
#include <QPainterPath>
#include <QRectF>

namespace flippad::brand {

// Texturas do ateliê, geradas por código (nenhuma imagem pesada no pacote) e sem emendas: podem ser repetidas lado a
// lado em qualquer tamanho de tela. Determinísticas pela semente (a mesma tela sempre fica igual).
//
// Papel: o tom-base com variação muito leve e algumas fibras. Madeira: veios horizontais entre dois tons.
// `strength` 0..1 regula o quanto a textura aparece (o padrão é discreto: não pode competir com o desenho).
QImage paperTexture(int size, const QColor& base, quint32 seed = 7, double strength = 1.0);
QImage woodTexture(int width, int height, const QColor& light, const QColor& dark, quint32 seed = 11, double strength = 1.0);

// Cartão "recortado à mão" para BorderImage (9 partes): retângulo arredondado com borda levemente irregular, como papel
// cortado com tesoura e contornado a lápis. A imagem tem `size` x `size` px; as bordas do BorderImage = radius + edge + 3.
QImage sketchCard(int size, int radius, const QColor& fill, const QColor& edge, double edgeWidth, quint32 seed = 3);

// Retângulo arredondado "cortado à mão": o contorno oscila suavemente (amplitude em px), sempre do mesmo jeito para a
// mesma semente. Usado pelos cartões, botões e painéis do ateliê.
QPainterPath handDrawnRoundedRect(const QRectF& rect, double radius, double amplitude, quint32 seed);

// Textura pronta e guardada em cache (thread-safe): "papel" (tom `a`), "madeira" (veios entre `a` e `b`) ou "xadrez"
// (fundo de transparência entre `a` e `b`). É a mesma
// para a interface (TextureItem) e para o canvas (mesa e papel do Backstage).
QImage sharedTexture(const QString& kind, const QColor& a, const QColor& b, double strength = 1.0);

// Semente estável a partir de um texto (FNV-1a): o mesmo nome dá o mesmo tremor em qualquer execução e plataforma.
quint32 stableSeed(const QString& text);

} // namespace flippad::brand
