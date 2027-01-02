#pragma once
#include <cmath>

#include <QImage>
#include <QObject>
#include <QPainterPath>
#include <QPoint>
#include <QPolygonF>

#include "stage/CanvasGestures.h"
#include "stage/StageView.h"

namespace flippad {

// A vista do Stage como objeto observável: guarda um StageView e avisa quando muda. É o elo entre o item de canvas (que
// pinta e recebe gestos), o StageController (que decide e persiste) e o QML (que só mostra o zoom e liga os botões).
// Também guarda o modo de interação e a pré-visualização do "mover desenho".
//
// V.3 fase 5 — modo Edit (selecionar/transformar): o canvas só repassa o ponteiro em coordenadas do quadro (editPointer)
// e pinta o que o controlador de seleção descreve em EditOverlay (contorno da seleção, rascunho do laço/retângulo/elipse
// e a caixa de transformação com alças e pivô). Assim o canvas não conhece regras de seleção.
class StageViewport : public QObject {
    Q_OBJECT
    Q_PROPERTY(double zoom READ zoom NOTIFY changed)
    Q_PROPERTY(double rotation READ rotation NOTIFY changed)       // graus (V.3 fase 6)
    Q_PROPERTY(int rotationDegrees READ rotationDegrees NOTIFY changed)
    Q_PROPERTY(int zoomPercent READ zoomPercent NOTIFY changed)
    Q_PROPERTY(bool autoFit READ autoFit NOTIFY changed)
    Q_PROPERTY(bool canZoomIn READ canZoomIn NOTIFY changed)
    Q_PROPERTY(bool canZoomOut READ canZoomOut NOTIFY changed)
    Q_PROPERTY(Mode mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(bool moving READ isMoving NOTIFY movePreviewChanged)
public:
    enum Mode { Draw, Move, Pan, Pick, Edit }; // Pick = conta-gotas; Edit = selecionar/transformar
    Q_ENUM(Mode)
    enum EditPhase { EditPress, EditDrag, EditRelease, EditCancel };
    Q_ENUM(EditPhase)

    // O que o modo Edit mostra por cima do desenho (tudo em coordenadas do quadro).
    struct EditOverlay {
        QPainterPath selection; // contorno da seleção (já na posição da transformação em andamento)
        QPainterPath draft;     // laço / retângulo / elipse sendo desenhado
        bool box = false;       // caixa de transformação visível
        QPolygonF quad;         // cantos da caixa: topo-esq., topo-dir., baixo-dir., baixo-esq.
        QPointF anchor;         // pivô
        bool operator==(const EditOverlay& o) const
        {
            return selection == o.selection && draft == o.draft && box == o.box && quad == o.quad && anchor == o.anchor;
        }
    };
    static constexpr double kHandleRadius = 9;   // raio de toque das alças, em pixels da TELA
    static constexpr double kRotateOffset = 26;  // distância da alça de girar até a caixa, em pixels da tela

    static constexpr double kZoomStep = 1.25;

    explicit StageViewport(QObject* parent = nullptr);

    const StageView& view() const { return view_; }
    double zoom() const { return view_.zoom(); }
    int zoomPercent() const { return int(view_.zoom() * 100.0 + 0.5); }
    double rotation() const { return view_.rotation(); }
    int rotationDegrees() const { return int(std::lround(view_.rotation())); }
    bool autoFit() const { return view_.autoFit(); }
    bool canZoomIn() const { return view_.zoom() < StageView::kMaxZoom - 1e-9; }
    bool canZoomOut() const { return view_.zoom() > StageView::kMinZoom + 1e-9; }
    Mode mode() const { return mode_; }
    void setMode(Mode mode);

    void setStageSize(QSize size);
    void setWorkspace(QRect workspace);
    void setViewportSize(QSizeF size);
    void setFitPadding(double pixels);

    // Operações de vista (todas emitem changed()).
    Q_INVOKABLE void fit();
    Q_INVOKABLE void actualSize();
    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();
    void zoomAt(double factor, QPointF viewportPoint);
    void panBy(QPointF viewportDelta);
    void pinch(QPointF previousCentroid, QPointF centroid, double scaleFactor);
    void setView(double zoom, QPointF center);
    // Rotação da vista (V.3 fase 6): girar em torno de um ponto da vista, voltar a 0° e encaixar em múltiplos de 90°.
    void rotateAt(double degrees, QPointF viewportPoint);
    Q_INVOKABLE void resetRotation();
    Q_INVOKABLE void rotateBy(double degrees); // em torno do centro (teclado, botões)
    void snapRotation(double tolerance = 8.0);

    // Gestos (V.3 fase 6): preferências lidas pelo canvas; ações discretas reconhecidas por ele ("undo", "redo") saem
    // por gestureAction() para o controlador do Stage executar.
    const GestureSettings& gestureSettings() const { return gestures_; }
    void setGestureSettings(const GestureSettings& settings);
    void requestGestureAction(const QString& action) { emit gestureAction(action); }

    // "Mover desenho": a pré-visualização é só visual (nada é gravado até soltar); soltar emite moveCommitted.
    QPoint movePreview() const { return movePreview_; }
    bool isMoving() const { return moving_; }
    void setMovePreview(QPoint offset);
    void commitMove();
    void cancelMove();
    // Conta-gotas: o canvas pede a cor de um ponto do quadro (ao tocar, ao arrastar e ao soltar = `finished`).
    void requestPick(QPointF stagePoint, bool finished) { emit pickRequested(stagePoint, finished); }
    // Modo Edit: o canvas repassa a entrada (modifiers = Qt::KeyboardModifiers) e pinta a sobreposição.
    void editPointer(EditPhase phase, QPointF stagePoint, int modifiers) { emit editPointerEvent(int(phase), stagePoint, modifiers); }
    void editHover(QPointF stagePoint) { emit editHoverEvent(stagePoint); }
    const EditOverlay& editOverlay() const { return overlay_; }
    void setEditOverlay(const EditOverlay& overlay);
    // V.3 fase 7: contorno-guia (caixa do texto em edição) e prévia de uma imagem sendo colocada numa camada que ainda
    // não existe (a imagem é pintada por cima do quadro, com a transformação dada, até confirmar).
    const QPolygonF& guide() const { return guide_; }
    void setGuide(const QPolygonF& quad);
    const QImage& placementImage() const { return placementImage_; }
    const QTransform& placementTransform() const { return placementTransform_; }
    void setPlacementPreview(const QImage& image, const QTransform& transform);
    int editCursor() const { return editCursor_; } // Qt::CursorShape
    void setEditCursor(int shape);

signals:
    void changed();
    void modeChanged();
    void movePreviewChanged();
    void moveCommitted(QPoint delta); // deslocamento em pixels do quadro
    void pickRequested(QPointF stagePoint, bool finished);
    void editPointerEvent(int phase, QPointF stagePoint, int modifiers);
    void editHoverEvent(QPointF stagePoint);
    void editOverlayChanged();
    void editCursorChanged();
    void gestureSettingsChanged();
    void gestureAction(const QString& action); // "undo" / "redo" vindos de um gesto

private:
    StageView view_;
    Mode mode_ = Draw;
    QPoint movePreview_;
    bool moving_ = false;
    EditOverlay overlay_;
    QPolygonF guide_;
    QImage placementImage_;
    QTransform placementTransform_;
    int editCursor_ = 2; // Qt::CrossCursor
    GestureSettings gestures_;
};

} // namespace flippad
