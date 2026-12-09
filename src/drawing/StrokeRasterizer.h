#pragma once
#include <QImage>
#include <QList>
#include <QPainter>
#include <QRect>

#include "domain/Stroke.h"

namespace flippad {

// Rasterização determinística de traços. Um traço é desenhado como:
//   [ponto em p0] + "peças" ao longo da curva que passa pelos pontos médios.
// A peça j só depende dos pontos até j+1, então dá para desenhar ao vivo, aos
// poucos, e obter exatamente os mesmos pixels de uma reprodução completa
// (essencial para o desfazer/refazer ser fiel ao que o usuário viu).
class StrokeRasterizer {
public:
    static float pressureFactor(const BrushSettings& brush, float pressure);
    static float widthAt(const Stroke& stroke, int pointIndex);

    // Quantas peças já podem ser desenhadas com `pointCount` pontos. A última
    // peça (até o ponto final) só existe quando o traço termina (`finished`).
    static int availablePieces(int pointCount, bool finished);

    static void configurePainter(QPainter& painter, const BrushSettings& brush);
    static QRect drawDot(QPainter& painter, const Stroke& stroke);
    static QRect drawPieces(QPainter& painter, const Stroke& stroke, int first, int last); // [first, last)
    static QRect drawStroke(QPainter& painter, const Stroke& stroke);

    // Redesenha strokes[from..] sobre a imagem (ARGB32 premultiplicada).
    static void replay(QImage& image, const QList<Stroke>& strokes, qsizetype from = 0);

    // Igual a replay, mas a imagem representa o retângulo do canvas que começa em `origin` (raster esparso).
    static void replayAt(QImage& image, QPoint origin, const QList<Stroke>& strokes);

    // Igual a replay, mas na escala dada (ex.: 0,1 = 10% do canvas). Serve às miniaturas:
    // desenha direto na imagem pequena, sem criar um raster em tamanho real.
    static void replayScaled(QImage& image, const QList<Stroke>& strokes, qreal scale);
};

} // namespace flippad
