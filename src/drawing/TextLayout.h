#pragma once
#include <QFont>
#include <QList>
#include <QRectF>
#include <QString>

#include "domain/TextElement.h"

class QPainter;

namespace flippad {

// Composição e desenho de textos (V.3 fase 7). A MESMA conta serve para medir (a caixa guardada no elemento, usada nos
// limites da célula) e para desenhar (cache, miniaturas, exportação), então o que se mede é o que se pinta.
namespace text {

QFont fontFor(const TextElement& t);

struct Line {
    QString text;
    double x = 0;        // início da linha (alinhamento aplicado), em coordenadas locais
    double baseline = 0; // linha de base
    double width = 0;
};

struct Layout {
    QList<Line> lines;
    QRectF box;          // caixa do texto (local): de (0,0) até (largura da maior linha, altura das linhas)
    double ascent = 0;
};

Layout layout(const TextElement& t);
QRectF measure(const TextElement& t); // = layout(t).box
// Desenha no pintor: o texto vai pela transformação do elemento SOBRE a transformação atual do pintor.
void paint(QPainter& painter, const TextElement& t);

} // namespace text
} // namespace flippad
