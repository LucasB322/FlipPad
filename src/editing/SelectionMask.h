#pragma once
#include <QImage>
#include <QPainterPath>
#include <QRect>
#include <QTransform>

#include "drawing/CelRaster.h"

namespace flippad {

// Seleção de pixels (V.3 fase 5): cobertura de 0 a 255 por pixel (bordas suaves no laço e na elipse), numa área fixa
// do quadro — a área de trabalho, Stage e Backstage. Fora da área nada pode ser selecionado.
class SelectionMask {
public:
    enum class Op { Replace, Add, Subtract };

    SelectionMask() = default;
    explicit SelectionMask(const QRect& area);

    QRect area() const { return area_; }
    bool isEmpty() const;           // nenhum pixel com cobertura
    QRect bounds() const;           // menor retângulo (no quadro) com cobertura > 0
    const QImage& image() const { return mask_; } // Alpha8, do tamanho da área
    int coverageAt(QPoint canvas) const;
    qint64 selectedPixels() const;  // com cobertura >= 128 (diagnóstico/testes)

    // Formas (em coordenadas do quadro), combinadas com a seleção atual.
    void combine(const QPainterPath& shape, Op op, bool antialias = true);
    void combineRect(const QRectF& rect, Op op);
    void combineEllipse(const QRectF& rect, Op op);
    void combineMask(const QImage& alpha8Area, Op op); // imagem do tamanho da área
    // Varinha (seleção automática): pixels de `layer` parecidos com o do ponto `seed` (diferença por canal, RGBA
    // pré-multiplicado, <= tolerance). Contígua = só a região ligada ao ponto; senão, todos os parecidos da área.
    void combineSimilar(const CelRaster& layer, QPoint seed, int tolerance, bool contiguous, Op op);

    void invert();
    void clear();
    void selectAll();
    // Nova área (a área de trabalho mudou): o que ficou fora some.
    void setArea(const QRect& area);
    // A mesma seleção levada por `m` (do quadro para o quadro), suavizada; o que sair da área é cortado.
    SelectionMask transformed(const QTransform& m) const;

    // Contorno (bordas entre pixels selecionados >= 128 e não selecionados), em coordenadas do quadro: segmentos
    // horizontais e verticais, para desenhar a linha tracejada da seleção.
    QPainterPath outline() const;

private:
    void apply(const QImage& shape, Op op);
    void touch();

    QRect area_;
    QImage mask_; // Format_Alpha8
    mutable QRect bounds_;
    mutable bool boundsValid_ = false;
};

} // namespace flippad
