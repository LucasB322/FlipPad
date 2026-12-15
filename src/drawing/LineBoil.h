#pragma once
#include <QImage>
#include <QList>
#include <QPointF>

#include "domain/Stroke.h"

namespace flippad::boil {

// Mega Update, Parte 2 — Animated Stroke Engine / Line Boil Engine ("linha viva", inspirada no Flipnote e no Smart
// Boil do Moho, com regras próprias).
//
// Nada é destrutivo: o traço guardado não muda. Em cada quadro exibido, os pontos são deslocados por um CAMPO suave
// (o mesmo para todos os traços com a mesma semente: o desenho se move junto, sem abrir buracos entre linhas que se
// tocam) mais um tremor fino ao longo de cada traço (bordas), e a espessura varia um pouco. Tudo vem de hashes da
// semente, da variação e da posição: o mesmo projeto dá o mesmo resultado sempre (ao vivo, reaberto, exportado).
//
// Variação no tempo: uma nova a cada `every` quadros; com `randomness` 0 são só 3 variações que se repetem (como
// redesenhar o quadro 3 vezes), com 1 cada troca é nova; `speed` > 0 passa suavemente de uma à outra.

using Phase = StrokeAnimation::Phase;
Phase phaseAt(const StrokeAnimation& a, int frameIndex);

// Chave da aparência num quadro: quadros com a mesma chave mostram os mesmos pixels (cache).
quint64 variantKey(const StrokeAnimation& a, int frameIndex);
// Chave para um conjunto de animações (os traços de uma célula).
quint64 variantKey(const QList<StrokeAnimation>& animations, int frameIndex);

// O traço se move? (animação ligada e é um traço de pontos: pincel ou borracha; mistura, balde e texto não)
bool animates(const Stroke& stroke);
// Deslocamento do campo em (x, y), em px.
QPointF fieldAt(const StrokeAnimation& a, const Phase& phase, double x, double y, float width);
// O traço como aparece no quadro (traços que não se movem voltam iguais).
Stroke animate(const Stroke& stroke, int frameIndex);
QList<Stroke> animate(const QList<Stroke>& strokes, int frameIndex);

// Linha viva sobre um raster inteiro (efeito de camada): amostragem pelo mesmo campo. `origin` = posição da imagem no
// quadro; `scale` = escala da imagem em relação ao quadro (miniaturas). Devolve uma imagem do mesmo tamanho.
QImage warp(const QImage& image, QPoint origin, const StrokeAnimation& a, int frameIndex, double scale);
// Quanto o efeito pode mover a tinta (px na escala 1), para crescer o raster.
int warpReach(const StrokeAnimation& a);

} // namespace flippad::boil
