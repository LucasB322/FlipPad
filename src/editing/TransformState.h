#pragma once
#include <QPolygonF>
#include <QRectF>
#include <QTransform>

namespace flippad {

// Estado de uma transformação livre (V.3 fase 5): mover, escala (uniforme ou livre), rotação, espelhar e ponto de
// ancoragem. Tudo em coordenadas do QUADRO. A matriz leva o conteúdo original (source) para onde ele vai:
//     M = T(translate + anchor) · R(rotation) · S(scaleX·flipH, scaleY·flipV) · T(−anchor)
// O ponto de ancoragem é o pivô da rotação e da escala; ele fica fixo enquanto se gira ou escala.
struct TransformState {
    QRectF source;          // contorno do conteúdo original
    QPointF anchor;         // pivô, em coordenadas do conteúdo ORIGINAL
    QPointF translate;      // deslocamento do pivô
    double scaleX = 1.0;    // > 0 (o espelhamento é separado)
    double scaleY = 1.0;
    double rotation = 0.0;  // graus, sentido horário na tela (y para baixo)
    bool flipH = false;
    bool flipV = false;

    static constexpr double kMinScale = 0.01;
    static constexpr double kMaxScale = 100.0;

    static TransformState forSource(const QRectF& source); // identidade, pivô no centro
    QTransform matrix() const;
    QPolygonF quad() const;            // os 4 cantos transformados (topo-esq., topo-dir., baixo-dir., baixo-esq.)
    QRectF boundingRect() const { return quad().boundingRect(); }
    QPointF anchorOnCanvas() const { return translate + anchor; }
    bool isIdentity() const;
    bool isUniform() const;            // escala igual nos dois eixos (rotação e espelho permitidos)
    // Move o pivô SEM mexer no conteúdo (recalcula o deslocamento).
    void setAnchorOnCanvas(const QPointF& canvas);
    bool operator==(const TransformState&) const = default;
};

// Alças da caixa de transformação na tela.
enum class TransformHandle { None, Move, Anchor, Rotate, ScaleTopLeft, ScaleTop, ScaleTopRight, ScaleRight, ScaleBottomRight, ScaleBottom, ScaleBottomLeft, ScaleLeft };

struct TransformDragOptions {
    bool uniform = true;     // escala uniforme (Shift inverte, na interface)
    bool snap = false;       // encaixe: bordas/centro no Stage, rotação de 15 em 15 graus
    QRectF stage;            // alvo do encaixe e do alinhamento
    double snapDistance = 6; // em pixels do quadro (a interface converte da tela)
};

namespace transform {
// Onde fica cada alça (no quadro). A de rotação fica `rotateOffset` acima do meio do lado de cima.
QPointF handlePosition(const TransformState& s, TransformHandle h, double rotateOffset);
// Qual alça está sob o ponto (raio de toque `radius`, no quadro). Dentro da caixa = mover; fora = nada.
TransformHandle hitTest(const TransformState& s, const QPointF& p, double radius, double rotateOffset);
// Arrasto de uma alça: do estado no início, do ponto onde começou até o ponto atual.
TransformState drag(const TransformState& start, TransformHandle handle, const QPointF& from, const QPointF& to,
                    const TransformDragOptions& options);
// Alinhar a caixa (o contorno transformado) ao Stage: "left", "hcenter", "right", "top", "vcenter", "bottom", "center".
TransformState align(const TransformState& s, const QString& where, const QRectF& stage);
} // namespace transform

} // namespace flippad
