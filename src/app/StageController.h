#pragma once
#include <memory>

#include <QObject>
#include <QPoint>
#include <QRect>

#include "app/EditorController.h"
#include "app/UiPreferences.h"
#include "stage/StageViewport.h"
#include "stage/WorkspaceLimits.h"

namespace flippad {

// Fachada do QML para o Stage, o Backstage e a organização do editor. Não desenha nem compõe (isso é do motor e do item
// de canvas): decide o layout (divisor Stage/timeline e tela cheia), a ferramenta de interação (lápis, borracha, mover,
// mão), os limites do Backstage, o timecode e as preferências de interface, e grava o "mover desenho" no histórico real.
//
// Layout: o Stage fica em cima e a timeline embaixo, separados por um divisor arrastável. O QML só repassa os números do
// arrasto; a fração, os limites mínimos e a persistência são calculados aqui (testáveis sem interface).
class BrushController;

class StageController : public QObject {
    Q_OBJECT
    Q_PROPERTY(flippad::StageViewport* viewport READ viewport CONSTANT)
    // "pencil" (pintar), "eraser", "smudge" (misturar), "eyedropper" (conta-gotas), "move", "hand", "select" (seleção) ou
    // "transform" (transformação da seleção; V.3 fase 5)
    Q_PROPERTY(QString tool READ tool NOTIFY toolChanged)
    // layout
    Q_PROPERTY(int stageHeight READ stageHeight NOTIFY layoutChanged)
    Q_PROPERTY(int timelineHeight READ timelineHeight NOTIFY layoutChanged)
    Q_PROPERTY(int dividerThickness READ dividerThickness CONSTANT)
    Q_PROPERTY(double dividerRatio READ dividerRatio NOTIFY layoutChanged)
    Q_PROPERTY(bool draggingDivider READ isDraggingDivider NOTIFY layoutChanged)
    Q_PROPERTY(bool fullscreen READ isFullscreen NOTIFY layoutChanged)
    // Ateliê de papel (dez/2026): a timeline RECOLHE inteira (fica só a aba para puxar, no lugar do divisor) e volta na
    // mesma altura. Arrastar o divisor até o fim recolhe; puxar a aba para cima reabre.
    Q_PROPERTY(bool timelineCollapsed READ isTimelineCollapsed WRITE setTimelineCollapsed NOTIFY layoutChanged)
    Q_PROPERTY(bool releaseCollapses READ releaseCollapses NOTIFY layoutChanged) // soltar o divisor agora a deixa recolhida
    // preferências de interface
    Q_PROPERTY(bool showTimecode READ showTimecode WRITE setShowTimecode NOTIFY prefsChanged)
    Q_PROPERTY(bool showUndoRedo READ showUndoRedo WRITE setShowUndoRedo NOTIFY prefsChanged)
    // Backstage
    Q_PROPERTY(double workspaceExpansion READ workspaceExpansion WRITE setWorkspaceExpansion NOTIFY workspaceChanged)
    Q_PROPERTY(int workspaceWidth READ workspaceWidth NOTIFY workspaceChanged)
    Q_PROPERTY(int workspaceHeight READ workspaceHeight NOTIFY workspaceChanged)
    // timecode
    Q_PROPERTY(QString timecode READ timecode NOTIFY timecodeChanged)       // HH:MM:SS:FF
    Q_PROPERTY(QString frameLabel READ frameLabel NOTIFY timecodeChanged)   // "Quadro 3 de 12"
public:
    static constexpr int kDividerThickness = 22;     // altura do divisor (área de toque confortável)
    static constexpr int kDefaultMinStage = 200;
    static constexpr int kDefaultMinTimeline = 150;

    // `prefsPath` vazio = pasta de configuração padrão. O controlador do editor precisa sobreviver a este objeto.
    explicit StageController(EditorController* editor, const QString& prefsPath = QString(), QObject* parent = nullptr);

    StageViewport* viewport() const { return viewport_.get(); }
    QString tool() const;
    Q_INVOKABLE void selectTool(const QString& tool);
    // As ferramentas de pintura (pintar/apagar/misturar) são do BrushController, quando existe um.
    void setBrushController(BrushController* brushes);

    // --- divisor e tela cheia -----------------------------------------------------------------------
    int stageHeight() const;
    int timelineHeight() const;
    int dividerThickness() const { return kDividerThickness; }
    double dividerRatio() const { return ratio_; }
    bool isDraggingDivider() const { return dragging_; }
    bool isFullscreen() const { return fullscreen_; }
    // O QML informa a altura total da área de trabalho (Stage + divisor + timeline) e os mínimos de cada região.
    Q_INVOKABLE void setAvailableHeight(int height);
    Q_INVOKABLE void setMinimumHeights(int stage, int timeline);
    Q_INVOKABLE void beginDividerDrag();
    Q_INVOKABLE void dragDividerBy(double deltaY); // deslocamento desde o início do arrasto, em pixels
    Q_INVOKABLE void endDividerDrag();
    Q_INVOKABLE void resetDivider();
    Q_INVOKABLE void toggleFullscreen();
    Q_INVOKABLE void setFullscreen(bool fullscreen);
    bool isTimelineCollapsed() const { return collapsed_; }
    Q_INVOKABLE void setTimelineCollapsed(bool collapsed);
    Q_INVOKABLE void toggleTimeline() { setTimelineCollapsed(!collapsed_); }
    // muda a fração do Stage (modos do ateliê); `remember` grava como a posição escolhida
    Q_INVOKABLE void setDividerRatio(double ratio, bool remember = true);
    static constexpr int kCollapseDrag = 70; // passar do mínimo da timeline por tanto (px) e soltar recolhe
    bool releaseCollapses() const;

    // --- preferências ----------------------------------------------------------------------------------
    bool showTimecode() const { return prefs_.showTimecode(); }
    void setShowTimecode(bool show);
    bool showUndoRedo() const { return prefs_.showUndoRedo(); }
    void setShowUndoRedo(bool show);
    UiPreferences& preferences() { return prefs_; }

    // --- Backstage -------------------------------------------------------------------------------------
    double workspaceExpansion() const { return prefs_.workspaceExpansion(); }
    void setWorkspaceExpansion(double expansion);
    int workspaceWidth() const { return workspace_.width(); }
    int workspaceHeight() const { return workspace_.height(); }
    QRect workspaceRect() const { return workspace_; }
    WorkspaceLimits limits() const;

    // --- timecode --------------------------------------------------------------------------------------
    QString timecode() const { return timecode_; }
    QString frameLabel() const { return frameLabel_; }

    // Desloca o desenho da célula atual (camada ativa, quadro atual) em pixels do quadro, limitado à área de
    // trabalho, e grava a troca no histórico (desfazer/refazer). É o que o "mover" confirma ao soltar.
    Q_INVOKABLE bool moveCurrentDrawingBy(int dx, int dy);

signals:
    void toolChanged();
    void layoutChanged();
    void prefsChanged();
    void workspaceChanged();
    void timecodeChanged();

private:
    void onSessionChanged();
    void applyWorkspace();
    void updateTimecode();
    int usableHeight() const { return qMax(0, availableHeight_ - kDividerThickness); }

    EditorController* editor_;
    BrushController* brushes_ = nullptr;
    UiPreferences prefs_;
    std::unique_ptr<StageViewport> viewport_;
    QRect workspace_;
    QString timecode_;
    QString frameLabel_;
    int availableHeight_ = 0;
    int minStage_ = kDefaultMinStage;
    int minTimeline_ = kDefaultMinTimeline;
    double ratio_;
    bool dragging_ = false;
    int dragStartHeight_ = 0;
    bool fullscreen_ = false;
    bool collapsed_ = false;
    bool dragFromCollapsed_ = false;
    double dragStartRatio_ = 0;
    double dragWanted_ = 0; // altura que o arrasto pede (pode passar dos limites: decide recolher/abrir ao soltar)
    QString editTool_ = QStringLiteral("select");
    QString pickTool_ = QStringLiteral("eyedropper"); // Mega Update, Parte 2: o toque no Stage também serve ao balde
};

} // namespace flippad
