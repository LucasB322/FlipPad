#pragma once
#include <QPointF>
#include <QPolygonF>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QSizeF>
#include <QTransform>

namespace flippad {

// Vista do Stage: o zoom e a posição (pan) de uma "câmera" sobre o espaço do quadro. Só matemática (sem QObject e sem
// QML): é o que o item de canvas, os gestos e os testes usam. Convenções:
//  - Coordenadas do QUADRO: pixels do canvas. (0,0)-(W,H) é o STAGE (o que é reproduzido e exportado); o resto da área de
//    trabalho é o BACKSTAGE. Podem ser negativas.
//  - Coordenadas da VISTA: pixels do item que mostra o Stage.
//  - `center` é o ponto do quadro que aparece no centro da vista; `zoom` = pixels da vista por pixel do quadro.
//  - O centro nunca sai da área de trabalho: não dá para "se perder" arrastando a vista.
//  - V.3 fase 6: a vista pode GIRAR (`rotation`, graus, horário na tela) em torno do centro. Ajustar (fit) volta a 0°.
class StageView {
public:
    static constexpr double kMinZoom = 0.1;
    static constexpr double kMaxZoom = 16.0;

    void setStageSize(QSize size);       // não mexe na vista; use fit() para reajustar
    void setWorkspace(QRect workspace);  // área de trabalho (contém o Stage)
    void setViewportSize(QSizeF size);   // se a vista está "ajustada" (autoFit), reajusta sozinha
    void setFitPadding(double pixels);

    QSize stageSize() const { return stage_; }
    QRect workspace() const { return workspace_; }
    QSizeF viewportSize() const { return viewport_; }
    double zoom() const { return zoom_; }
    double rotation() const { return rotation_; } // (-180, 180]
    QPointF center() const { return center_; }
    bool autoFit() const { return autoFit_; }
    double fitPadding() const { return padding_; }

    // O Stage inteiro cabe na vista (com a margem de ajuste) e fica centralizado; a vista passa a acompanhar o tamanho.
    void fit();
    void actualSize();                       // 100%: um pixel do quadro = um pixel da vista, mantendo o centro
    void setZoom(double zoom);               // em torno do centro atual
    void zoomAt(double factor, QPointF viewportPoint); // o ponto do quadro sob `viewportPoint` não se move
    void panBy(QPointF viewportDelta);       // arrastar o conteúdo `viewportDelta` pixels da vista
    void centerOn(QPointF stagePoint);
    void setView(double zoom, QPointF center); // restaura uma vista (limitada como as demais)
    // Pinça de dois dedos: zoom em torno do centroide anterior e arrasto pelo deslocamento do centroide.
    void pinch(QPointF previousCentroid, QPointF centroid, double scaleFactor);
    // Girar a vista `degrees` em torno de um ponto da vista (o ponto do quadro sob ele não se move).
    void rotateAt(double degrees, QPointF viewportPoint);
    void setRotation(double degrees);        // em torno do centro da vista
    // Se a rotação está a menos de `tolerance` graus de 0/90/180/270, encaixa nela (ao soltar o gesto). true = mudou.
    bool snapRotation(double tolerance);

    QPointF toStage(QPointF viewportPoint) const;
    QPointF toViewport(QPointF stagePoint) const;
    QTransform stageToViewport() const;
    QRectF visibleStageRect() const;         // a parte do quadro que a vista mostra
    QRectF stageRectInViewport() const;      // onde o Stage aparece na vista (contorno; com rotação, o retângulo que o envolve)
    QRectF workspaceRectInViewport() const;
    QPolygonF stagePolygonInViewport() const; // os 4 cantos do Stage na vista (exatos, mesmo girados)
    QPolygonF workspacePolygonInViewport() const;

    bool operator==(const StageView& o) const
    {
        return stage_ == o.stage_ && workspace_ == o.workspace_ && viewport_ == o.viewport_ && zoom_ == o.zoom_ &&
               center_ == o.center_ && autoFit_ == o.autoFit_ && rotation_ == o.rotation_;
    }

private:
    void constrain();
    static double normalized(double degrees);
    QPointF rotate(QPointF v) const;   // vetor do quadro (já em escala) -> vetor da vista
    QPointF unrotate(QPointF v) const; // vetor da vista -> vetor do quadro (ainda em escala)
    QPointF viewportCenter() const { return QPointF(viewport_.width() / 2, viewport_.height() / 2); }

    QSize stage_{960, 540};
    QRect workspace_{0, 0, 960, 540};
    QSizeF viewport_{960, 540};
    double zoom_ = 1.0;
    double rotation_ = 0.0;
    QPointF center_{480, 270};
    bool autoFit_ = true;
    double padding_ = 0;
};

} // namespace flippad
