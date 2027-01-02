#pragma once
#include <optional>

#include <QHash>
#include <QImage>
#include <QList>
#include <QPoint>

#include "domain/Stroke.h"
#include "drawing/CelRaster.h"

namespace flippad {

// Aplica traços de QUALQUER tipo sobre uma imagem ARGB32 pré-multiplicada que representa o retângulo do quadro que
// começa em `origin`. É a única porta de entrada para "refazer" (cache, derivação incremental, miniaturas):
//   - clássico com opacidade 100%: o motor vetorial original, sem nenhuma mudança (pixels iguais aos de antes);
//   - clássico com opacidade < 100% e pincéis de carimbo: máscara do traço + composição (sem acúmulo);
//   - pincéis de material (coleção Papercraft): o traço vira uma peça com superfície, borda e sombra (MaterialStroke);
//   - mistura e preenchimento: copia os pixels guardados (remendo).
namespace StrokeRenderer {

// Traço do motor clássico (vetorial) sem remendo? (as miniaturas usam o caminho vetorial em escala para esses)
bool isClassicDirect(const Stroke& stroke);

// Cobertura do motor clássico em LADRILHOS CANÔNICOS de kTile x kTile px, alinhados ao quadro. Medido: o QPainter
// arredonda a borda suavizada de forma diferente conforme o tamanho/origem da imagem em que pinta; ladrilhos fixos
// tornam a cobertura igual ao vivo (peça por peça) e ao refazer (tudo de uma vez). `tiles` guarda os ladrilhos já pintados
// (o motor ao vivo mantém o mesmo mapa durante o traço). Copia o alfa para `mask` (A8) em `area` e devolve a área.
constexpr int kTile = 256;
using CoverageTiles = QHash<quint64, QImage>;
QRect classicCoverage(QImage& mask, QPoint maskOrigin, const Stroke& stroke, int firstPiece, int lastPiece, bool withDot,
                      CoverageTiles& tiles);
void apply(QImage& image, QPoint origin, const Stroke& stroke);
void replayAt(QImage& image, QPoint origin, const QList<Stroke>& strokes);
// Miniatura: `bounds` é a caixa do conteúdo. Conteúdo só clássico usa o caminho vetorial em escala (como antes);
// o resto é feito em tamanho real e reduzido.
void replayScaled(QImage& image, const QList<Stroke>& strokes, qreal scale, const QRect& bounds);
// O conteúdo é feito em tamanho real? (há algum traço que não é do caminho vetorial)
bool scalesFromFullSize(const QList<Stroke>& strokes);
// A mesma miniatura de replayScaled, a partir do raster já pronto: sem refazer os traços.
void shrink(QImage& image, const CelRaster& ready, qreal scale, const QRect& bounds);

// Remendo <-> imagem (sem cópia na ida: a imagem aponta para os bytes do remendo, que são imutáveis).
QImage patchImage(const RasterPatch& patch);
RasterPatch makePatch(const QImage& image, QPoint imageOrigin, const QRect& rect);

} // namespace StrokeRenderer

// Preenchimento por região (balde): a partir de `seed`, pinta os pixels conectados (4 vizinhos) parecidos com o pixel
// da semente (diferença máxima por canal <= `tolerance`), dentro de `domain`. Em área transparente a cor entra POR BAIXO
// das linhas (com 1 px de folga para cobrir a borda suavizada); sobre uma cor opaca, ela é trocada. Devolve os pixels
// resultantes (remendo) ou nada se nada mudaria.
std::optional<RasterPatch> floodFill(const CelRaster& layer, const QRect& domain, QPoint seed, const QColor& color, int tolerance);
// Mega Update, Parte 2 — os 3 baldes: `gap` > 0 fecha falhas de até `gap` px nas linhas (a região não vaza pelo buraco e
// depois volta a encostar nas linhas); `reference` (opcional) é o desenho que define as bordas (todas as camadas) — a cor
// continua indo para a camada atual.
struct FillOptions {
    int tolerance = 32;
    int gap = 0;
    const CelRaster* reference = nullptr;
};
std::optional<RasterPatch> floodFill(const CelRaster& layer, const QRect& domain, QPoint seed, const QColor& color, const FillOptions& options);

} // namespace flippad
