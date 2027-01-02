#include "app/StageController.h"

#include <cmath>

#include "app/BrushController.h"
#include "domain/Language.h"
#include "history/Commands.h"
#include "stage/Timecode.h"

namespace flippad {

StageController::StageController(EditorController* editor, const QString& prefsPath, QObject* parent)
    : QObject(parent)
    , editor_(editor)
    , prefs_(prefsPath)
    , viewport_(std::make_unique<StageViewport>())
    , ratio_(prefs_.dividerRatio())
{
    onLanguageChange(this, &StageController::timecodeChanged);
    viewport_->setFitPadding(18);
    connect(editor_, &EditorController::sessionChanged, this, &StageController::onSessionChanged);
    connect(editor_, &EditorController::frameStateChanged, this, &StageController::updateTimecode);
    connect(editor_, &EditorController::fpsChanged, this, &StageController::updateTimecode);
    connect(editor_, &EditorController::brushChanged, this, &StageController::toolChanged);
    // "mover" confirmado no Stage (soltar o dedo/caneta/mouse) vira um comando no histórico
    connect(viewport_.get(), &StageViewport::moveCommitted, this, [this](QPoint d) { moveCurrentDrawingBy(d.x(), d.y()); });
    connect(viewport_.get(), &StageViewport::modeChanged, this, &StageController::toolChanged);
    // gestos de desfazer/refazer (toques de 2/3 dedos, configuráveis): o mesmo histórico dos botões
    connect(viewport_.get(), &StageViewport::gestureAction, this, [this](const QString& action) {
        if (action == QLatin1String("undo"))
            editor_->undo();
        else if (action == QLatin1String("redo"))
            editor_->redo();
    });
    onSessionChanged();
}

// ------------------------------------------------------------------------------------------- ferramentas
QString StageController::tool() const
{
    switch (viewport_->mode()) {
    case StageViewport::Move:
        return QStringLiteral("move");
    case StageViewport::Pan:
        return QStringLiteral("hand");
    case StageViewport::Pick:
        return pickTool_;
    case StageViewport::Edit:
        return editTool_;
    default:
        if (brushes_)
            return brushes_->toolName();
        return editor_->isEraser() ? QStringLiteral("eraser") : QStringLiteral("pencil");
    }
}

void StageController::setBrushController(BrushController* brushes)
{
    if (brushes_)
        disconnect(brushes_, nullptr, this, nullptr);
    brushes_ = brushes;
    if (brushes_)
        connect(brushes_, &BrushController::toolChanged, this, &StageController::toolChanged);
    emit toolChanged();
}

void StageController::selectTool(const QString& tool)
{
    if (tool == QLatin1String("pencil") || tool == QLatin1String("paint") || tool == QLatin1String("eraser") ||
        tool == QLatin1String("erase") || tool == QLatin1String("smudge")) {
        if (brushes_) {
            brushes_->setActiveTool(tool);
        } else if (tool == QLatin1String("smudge")) {
            return; // sem o controlador de pincéis não há mistura
        } else {
            editor_->setEraser(tool == QLatin1String("eraser") || tool == QLatin1String("erase"));
        }
        viewport_->setMode(StageViewport::Draw);
    } else if (tool == QLatin1String("move")) {
        viewport_->setMode(StageViewport::Move);
    } else if (tool == QLatin1String("hand")) {
        viewport_->setMode(StageViewport::Pan);
    } else if (tool == QLatin1String("eyedropper") || tool == QLatin1String("bucket")) {
        pickTool_ = tool; // balde = o mesmo toque do conta-gotas, mas solta a cor em vez de pegar
        viewport_->setMode(StageViewport::Pick);
    } else if (tool == QLatin1String("select") || tool == QLatin1String("transform") || tool == QLatin1String("text")) {
        editTool_ = tool; // V.3 fase 5: o SelectionController reage à troca (começa/cancela a transformação); fase 7: texto
        viewport_->setMode(StageViewport::Edit);
    } else {
        return; // nome desconhecido: nada muda
    }
    emit toolChanged();
}

// ------------------------------------------------------------------------------------------- layout
int StageController::stageHeight() const
{
    if (fullscreen_)
        return availableHeight_; // o Stage ocupa tudo: divisor e timeline ficam ocultos
    const int usable = usableHeight();
    if (usable <= 0)
        return 0;
    if (collapsed_ && !dragging_)
        return usable; // timeline recolhida: só a aba (o divisor) fica embaixo
    if (dragging_ && dragFromCollapsed_) // puxando a aba de volta: o Stage acompanha o dedo até abrir
        return qBound(qMin(minStage_, usable), int(std::lround(dragWanted_)), usable);
    if (usable < minStage_ + minTimeline_) // não cabem os dois mínimos: divide na proporção dos mínimos
        return int(std::lround(double(usable) * minStage_ / double(minStage_ + minTimeline_)));
    return qBound(minStage_, int(std::lround(ratio_ * usable)), usable - minTimeline_);
}

int StageController::timelineHeight() const
{
    return fullscreen_ ? 0 : qMax(0, usableHeight() - stageHeight());
}

void StageController::setTimelineCollapsed(bool collapsed)
{
    if (collapsed == collapsed_)
        return;
    if (dragging_)
        endDividerDrag();
    collapsed_ = collapsed; // a fração (ratio_) fica guardada: reabrir volta à mesma altura
    emit layoutChanged();
}

void StageController::setDividerRatio(double ratio, bool remember)
{
    if (!std::isfinite(ratio))
        return;
    ratio = qBound(UiPreferences::kMinDivider, ratio, UiPreferences::kMaxDivider);
    if (remember) {
        prefs_.setDividerRatio(ratio);
        prefs_.sync();
    }
    if (qFuzzyCompare(ratio, ratio_))
        return;
    ratio_ = ratio;
    emit layoutChanged();
}

void StageController::setAvailableHeight(int height)
{
    height = qMax(0, height);
    if (height == availableHeight_)
        return;
    availableHeight_ = height;
    emit layoutChanged();
}

void StageController::setMinimumHeights(int stage, int timeline)
{
    stage = qMax(40, stage);
    timeline = qMax(40, timeline);
    if (stage == minStage_ && timeline == minTimeline_)
        return;
    minStage_ = stage;
    minTimeline_ = timeline;
    emit layoutChanged();
}

void StageController::beginDividerDrag()
{
    if (fullscreen_)
        return;
    dragFromCollapsed_ = collapsed_;
    dragStartHeight_ = collapsed_ ? usableHeight() : stageHeight();
    dragStartRatio_ = ratio_;
    dragWanted_ = dragStartHeight_;
    dragging_ = true;
    emit layoutChanged();
}

void StageController::dragDividerBy(double deltaY)
{
    if (!dragging_ || usableHeight() <= 0 || !std::isfinite(deltaY))
        return;
    const int usable = usableHeight();
    const bool armedBefore = releaseCollapses();
    dragWanted_ = dragStartHeight_ + deltaY;
    if (dragFromCollapsed_) { // puxando a aba: a timeline sobe junto; a fração só muda depois de passar do mínimo
        if (dragWanted_ <= usable - minTimeline_)
            ratio_ = qBound(UiPreferences::kMinDivider, dragWanted_ / usable, UiPreferences::kMaxDivider);
        emit layoutChanged();
        return;
    }
    const int lo = qMin(minStage_, usable), hi = qMax(lo, usable - minTimeline_);
    const int wanted = qBound(lo, int(std::lround(dragWanted_)), hi);
    const double ratio = qBound(UiPreferences::kMinDivider, double(wanted) / usable, UiPreferences::kMaxDivider);
    if (qFuzzyCompare(ratio, ratio_) && armedBefore == releaseCollapses())
        return;
    ratio_ = ratio;
    emit layoutChanged();
}

bool StageController::releaseCollapses() const
{
    if (!dragging_)
        return false;
    const int usable = usableHeight();
    return dragFromCollapsed_ ? dragWanted_ > usable - minTimeline_ / 2.0 // a aba não subiu o bastante
                              : dragWanted_ > usable - minTimeline_ + kCollapseDrag; // passou do fim da timeline
}

void StageController::endDividerDrag()
{
    if (!dragging_)
        return;
    const bool collapse = releaseCollapses();
    if (collapse && !dragFromCollapsed_)
        ratio_ = dragStartRatio_; // recolheu: reabrir volta à altura de antes do arrasto
    dragging_ = false;
    collapsed_ = collapse;
    dragFromCollapsed_ = false;
    prefs_.setDividerRatio(ratio_); // a posição escolhida vale para a próxima vez
    prefs_.sync();
    emit layoutChanged();
}

void StageController::resetDivider()
{
    collapsed_ = false;
    ratio_ = UiPreferences::kDefaultDivider;
    prefs_.setDividerRatio(ratio_);
    prefs_.sync();
    emit layoutChanged();
}

void StageController::toggleFullscreen()
{
    setFullscreen(!fullscreen_);
}

void StageController::setFullscreen(bool fullscreen)
{
    if (fullscreen == fullscreen_)
        return;
    if (dragging_)
        endDividerDrag();
    // Só o layout muda: o quadro e a camada selecionados, a ferramenta e a vista (zoom/posição) ficam como estão. Uma
    // vista "ajustada" se reajusta ao novo tamanho; uma vista manual mantém o zoom e o centro.
    fullscreen_ = fullscreen;
    emit layoutChanged();
}

// ------------------------------------------------------------------------------------------- preferências
void StageController::setShowTimecode(bool show)
{
    if (show == prefs_.showTimecode())
        return;
    prefs_.setShowTimecode(show);
    prefs_.sync();
    emit prefsChanged();
}

void StageController::setShowUndoRedo(bool show)
{
    if (show == prefs_.showUndoRedo())
        return;
    prefs_.setShowUndoRedo(show);
    prefs_.sync();
    emit prefsChanged();
}

// ------------------------------------------------------------------------------------------- Backstage
WorkspaceLimits StageController::limits() const
{
    WorkspaceLimits l;
    l.expansion = prefs_.workspaceExpansion();
    return l;
}

void StageController::setWorkspaceExpansion(double expansion)
{
    if (!std::isfinite(expansion))
        return;
    expansion = qBound(0.0, expansion, WorkspaceLimits::kMaxExpansion);
    if (qFuzzyCompare(expansion + 1, prefs_.workspaceExpansion() + 1))
        return;
    prefs_.setWorkspaceExpansion(expansion);
    prefs_.sync();
    applyWorkspace();
}

void StageController::applyWorkspace()
{
    const AnimationSettings& s = editor_->document()->settings();
    const QSize stage(s.canvasWidth, s.canvasHeight);
    workspace_ = limits().workspaceFor(stage);
    // Reduzir o limite NUNCA apaga desenho: o que ficar fora da nova área continua no projeto (só deixa de ser visível
    // e editável até o limite voltar a crescer).
    editor_->engine()->setWorkspaceRect(workspace_);
    viewport_->setStageSize(stage);
    viewport_->setWorkspace(workspace_);
    emit workspaceChanged();
}

// ------------------------------------------------------------------------------------------- sessão e timecode
void StageController::onSessionChanged()
{
    viewport_->cancelMove();
    applyWorkspace();
    viewport_->fit(); // projeto novo: começa vendo o Stage inteiro
    updateTimecode();
    emit toolChanged();
}

void StageController::updateTimecode()
{
    const AnimationDocument& doc = *editor_->document();
    const QString tc = timecodeOfFrame(doc, doc.currentIndex()).toString();
    const QString label = tr("Quadro %1 de %2").arg(doc.currentIndex() + 1).arg(doc.frameCount());
    if (tc == timecode_ && label == frameLabel_)
        return;
    timecode_ = tc;
    frameLabel_ = label;
    emit timecodeChanged();
}

// ------------------------------------------------------------------------------------------- mover desenho
bool StageController::moveCurrentDrawingBy(int dx, int dy)
{
    if (editor_->isBusy() || editor_->isPlaying())
        return false;
    DrawingEngine* engine = editor_->engine();
    if (!engine->canDraw()) // camada bloqueada ou oculta
        return false;
    engine->endStroke();
    AnimationDocument* doc = editor_->document();
    const FrameId frame = doc->currentFrameId();
    const LayerId layer = doc->currentLayerId();
    const CelPtr before = doc->cel(frame, layer);
    if (!before)
        return false; // célula vazia
    const QPoint delta = WorkspaceLimits::clampMove(before->bounds(), workspace_, QPoint(dx, dy));
    if (delta.isNull())
        return false;
    const CelPtr after = before->translated(doc->allocateContentId(), QPointF(delta), [doc] { return doc->allocateStrokeId(); });
    editor_->undoStack()->push(std::make_unique<SetCelCommand>(doc, frame, layer, before, after, later("Mover desenho")));
    return true;
}

} // namespace flippad
