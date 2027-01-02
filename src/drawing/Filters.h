#pragma once
#include <QImage>
#include <QRect>

#include "domain/Layer.h"
#include "drawing/CelRaster.h"

namespace flippad::filters {

// Filtros de imagem (V.3 fase 5). Todos trabalham em ARGB32 PRÉ-MULTIPLICADO, no lugar ou devolvendo uma imagem do
// mesmo tamanho; fora da imagem é transparente. Determinísticos (o ruído usa um hash da posição no quadro, não um
// sorteio): a mesma entrada dá sempre a mesma saída, ao vivo, ao reabrir e na exportação.

// Matiz (graus), saturação e brilho (-1..1). Só a cor muda; o alfa fica igual.
void hueSaturationBrightness(QImage& image, float hueDegrees, float saturation, float brightness);
// Desfoque gaussiano (sigma = radius px), aproximado por 3 desfoques de caixa (erro típico < 2%).
QImage gaussianBlur(const QImage& image, float radius);
// Ruído na cor (amount 0..1), só onde há tinta; `origin` = posição da imagem no quadro (o grão não "anda" com o raster).
void noise(QImage& image, QPoint origin, float amount, bool monochrome, quint32 seed);
// Nitidez (máscara de nitidez): original + amount × (original − desfoque(radius)).
QImage sharpen(const QImage& image, float amount, float radius);
// Desfoque de lente: média num disco de raio `radius` (o "bokeh" de uma lente), O(raio) por pixel.
QImage lensBlur(const QImage& image, float radius);

// --- Mega Update, Parte 2 (ArtFilters.cpp): imagem, artísticos e animados ---------------------------------------
void grain(QImage& image, QPoint origin, float amount, float size, quint32 seed, double scale);
void contrast(QImage& image, float c);
void colorBalance(QImage& image, float red, float green, float blue);
void opacity(QImage& image, float o);
void paperTexture(QImage& image, QPoint origin, float amount, float textureScale, double scale);
void pencilTexture(QImage& image, QPoint origin, float amount, float textureScale, double scale);
QImage watercolor(const QImage& image, QPoint origin, float radius, float amount, quint32 seed, double scale);
QImage inkBleed(const QImage& image, QPoint origin, float radius, float amount, quint32 seed, double scale);
QImage cartoonOutline(const QImage& image, float width, QRgb color);
QImage softGlow(const QImage& image, float radius, float amount);
QImage sketch(const QImage& image, QPoint origin, float amount, float width, double scale);
QImage halftone(const QImage& image, QPoint origin, float cell, float angleDegrees, double scale);
QImage colorOffset(const QImage& image, float distance, float angleDegrees);
QImage shake(const QImage& image, float amplitude, quint32 seed, int time);
void applyArtistic(QImage& image, QPoint origin, const LayerEffect& effect, double scale);
// Os bytes que identificam o resultado de um efeito avaliado (chave de cache: tudo o que muda a imagem).
QByteArray keyOf(const LayerEffect& effect);

// Quanto um efeito espalha a tinta para fora do desenho (px, na escala 1).
int spread(const LayerEffect& effect);
// Quanto um efeito precisa LER em volta de um pixel para calculá-lo (px, na escala 1).
int reach(const LayerEffect& effect);
// Desfoque de lente é caro (área × raio): limite de custo para a pré-visualização e a confirmação.
inline constexpr qint64 kLensBudget = 300'000'000;
qint64 lensCost(QSize size, float radius);

// Um efeito numa imagem inteira (`origin` = posição dela no quadro; `scale` = escala da imagem em relação ao quadro,
// para miniaturas: raios e grão acompanham).
void apply(QImage& image, QPoint origin, const LayerEffect& effect, double scale = 1.0);
// A cadeia de efeitos (habilitados, em ordem) sobre um raster: o resultado cresce o quanto os efeitos espalham, sem
// passar de `limit`. Sem efeitos habilitados devolve o próprio raster.
CelRaster applyChain(const CelRaster& in, const QList<LayerEffect>& effects, double scale, const QRect& limit);
bool hasEnabled(const QList<LayerEffect>& effects);

} // namespace flippad::filters
