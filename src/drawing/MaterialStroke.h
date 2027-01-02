#pragma once
#include <QImage>
#include <QList>
#include <QPoint>
#include <QRect>

#include "domain/Stroke.h"
#include "drawing/BrushDabs.h"
#include "materials/MaterialPainter.h"

namespace flippad {

// Um traço de MATERIAL (coleção Papercraft): o caminho de carimbos é o mesmo dos outros pincéis (espaçamento, pressão,
// variações, pontas que afinam), mas cada carimbo grava a DISTÂNCIA até a borda em vez de tinta. Deste campo sai a peça
// inteira: superfície, borda, espessura e sombra.
//
// Ao vivo os pontos chegam aos poucos; ao refazer, todos de uma vez. O campo guarda sempre o maior valor, e a pintura só
// consulta o campo e as coordenadas: os pixels são os mesmos nos dois casos (e em qualquer recorte da tela).
class MaterialStroke {
public:
    // O pincel é de um material que este FlipPad conhece? (um material de uma versão mais nova é desenhado em cor lisa)
    static bool usable(const BrushSettings& brush);
    // Que pedaço da folha usar: a enésima peça de cada quadro sai sempre da mesma folha. Quem redesenha um personagem de
    // papel quadro a quadro, na mesma ordem, mantém a textura de cada parte. Só as peças contam: um traço de tinta ou de
    // borracha a mais num quadro não muda a folha das seguintes.
    static quint32 seedFor(quint64 layer, const QList<Stroke>& drawn);

    MaterialStroke(const BrushSettings& brush, const StrokePoint& first, double totalLength = -1.0);
    // Um ponto novo; devolve a área da peça que muda. `window`: o que cai fora dela nem é gravado (refazer um pedaço).
    QRect add(const StrokePoint& point, const QRect& window = QRect());
    // Blob e Recorte: o que o caminho fecha vira peça cheia.
    QRect fill(const QList<StrokePoint>& points);
    // destino[região] = a peça por cima de fundo[região] (que pode ser o próprio destino)
    void compose(QImage& dst, QPoint dstOrigin, const QImage& base, QPoint baseOrigin, const QRect& region) const;

    // O traço inteiro, no lugar (refazer). `rect`: a parte da imagem que interessa.
    static void apply(QImage& image, QPoint origin, const Stroke& stroke, const QRect& rect);

private:
    QRect stamp(const Dab& dab, const QRect& window);
    BrushSettings brush_;
    materials::Piece piece_;
    materials::StrokeField field_;
    DabWalker walker_;
    StrokePoint last_;
    Dab first_;             // o primeiro carimbo só sabe para que lado vai quando chega o segundo ponto
    int points_ = 0;
    bool oriented_ = false;
    double dirX_ = 1, dirY_ = 0, travelled_ = 0; // a direção, sem os degraus de um mouse que anda de ponto em ponto
};

} // namespace flippad
