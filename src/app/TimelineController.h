#pragma once
#include <memory>

#include <QAbstractItemModel>
#include <QObject>
#include <QPointer>
#include <QSettings>
#include <QStringList>
#include <QVariantList>

#include "app/EditorController.h"
#include "app/SliderControl.h"
#include "timeline/FrameSelection.h"

namespace flippad {

class StageController;

// Timeline Flipbook (V.3 fase 4): seleção de vários quadros, operações em lote com desfazer/refazer, área de
// transferência de quadros, exposição, espelhar, camadas (duplicar, combinar, mesclagem), onion skin, modo de reprodução
// e o zoom/rolagem da timeline. Toda regra fica aqui (e nos módulos de núcleo); o QML só chama e lê.
//
// Regras:
//  - Operações de QUADRO (adicionar, excluir, duplicar, copiar, recortar, colar, mover, exposição) valem para TODAS as
//    camadas ao mesmo tempo: o quadro é a unidade do flipbook, e as camadas continuam alinhadas.
//  - Operações de CONTEÚDO (espelhar, limpar) valem para a camada atual ou para todas (`contentScope`) e nunca tocam
//    camadas bloqueadas. Um desenho exposto em vários quadros selecionados é espelhado uma vez só (continua compartilhado).
//  - Cada operação é UM passo do histórico, inclusive em lote.
class TimelineController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int selectionCount READ selectionCount NOTIFY selectionChanged)
    Q_PROPERTY(QString selectionLabel READ selectionLabel NOTIFY selectionChanged)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY clipboardChanged)
    Q_PROPERTY(int clipboardCount READ clipboardCount NOTIFY clipboardChanged)
    Q_PROPERTY(int currentHold READ currentHold NOTIFY framesChanged)
    Q_PROPERTY(int totalTicks READ totalTicks NOTIFY framesChanged)
    Q_PROPERTY(double cellWidth READ cellWidth WRITE setCellWidth NOTIFY zoomChanged) // pixels por tick de FPS
    // altura das linhas de camadas (V.3 fase 6): 0 = automática (cabem na timeline); senão de kMinRow a kMaxRow
    Q_PROPERTY(double rowHeight READ rowHeight WRITE setRowHeight NOTIFY rowsChanged)
    Q_PROPERTY(double contentWidth READ contentWidth NOTIFY zoomChanged)
    Q_PROPERTY(QString playbackMode READ playbackMode WRITE setPlaybackMode NOTIFY playbackModeChanged)
    Q_PROPERTY(int onionBefore READ onionBefore WRITE setOnionBefore NOTIFY onionChanged)
    Q_PROPERTY(int onionAfter READ onionAfter WRITE setOnionAfter NOTIFY onionChanged)
    Q_PROPERTY(bool onionTint READ onionTint WRITE setOnionTint NOTIFY onionChanged)
    Q_PROPERTY(double onionOpacity READ onionOpacity NOTIFY onionChanged)
    Q_PROPERTY(QObject* onionOpacityControl READ onionOpacityControl CONSTANT)
    Q_PROPERTY(QString contentScope READ contentScope WRITE setContentScope NOTIFY scopeChanged) // "layer" ou "all"
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QStringList blendModes READ blendModes CONSTANT)
    Q_PROPERTY(QStringList blendLabels READ blendLabels NOTIFY languageChanged)
    Q_PROPERTY(QString currentLayerBlend READ currentLayerBlend NOTIFY layersChanged)
    Q_PROPERTY(QString currentLayerName READ currentLayerName NOTIFY layersChanged) // modo Flipbook (fase 6)
    Q_PROPERTY(bool canMergeDown READ canMergeDown NOTIFY layersChanged)
    // a timeline desenhada: uma linha por tick (TickModel); troca junto com o projeto
    Q_PROPERTY(QAbstractItemModel* ticks READ ticks NOTIFY sessionModelsChanged)
public:
    static constexpr double kMinCellWidth = 6;
    static constexpr double kMaxCellWidth = 160;
    static constexpr double kDefaultCellWidth = 56;
    static constexpr double kMinRow = 18;
    static constexpr double kMaxRow = 96;

    TimelineController(EditorController* editor, const QString& settingsPath = QString(), QObject* parent = nullptr);
    ~TimelineController() override;

    FrameSelection* selection() const { return selection_.get(); }
    QAbstractItemModel* ticks() const;
    int selectionCount() const { return selection_ ? selection_->count() : 0; }
    QString selectionLabel() const;
    bool canPaste() const { return !clipboard_.isEmpty(); }
    int clipboardCount() const { return int(clipboard_.size()); }
    int currentHold() const;
    int totalTicks() const;
    double cellWidth() const { return cellWidth_; }
    void setCellWidth(double width);
    double contentWidth() const { return totalTicks() * cellWidth_; }
    QString playbackMode() const;
    void setPlaybackMode(const QString& mode);
    int onionBefore() const { return onionBefore_; }
    void setOnionBefore(int count);
    int onionAfter() const { return onionAfter_; }
    void setOnionAfter(int count);
    bool onionTint() const { return onionTint_; }
    void setOnionTint(bool tint);
    double onionOpacity() const { return onionOpacity_->value(); }
    QObject* onionOpacityControl() const { return onionOpacity_.get(); }
    QString contentScope() const { return scopeAll_ ? QStringLiteral("all") : QStringLiteral("layer"); }
    void setContentScope(const QString& scope);
    QString status() const { return status_; }
    QStringList blendModes() const;
    QStringList blendLabels() const;
    QString currentLayerBlend() const;
    QString currentLayerName() const;
    bool canMergeDown() const;

    // --- seleção (modifiers: 0 = nenhum, 1 = Shift (intervalo), 2 = Ctrl (alternar)) ------------------------------
    Q_INVOKABLE void clickFrame(int index, int modifiers = 0);
    // Toque numa célula: escolhe a camada da linha (`row` 0 = a camada do TOPO) e o quadro.
    Q_INVOKABLE void clickCell(int frameIndex, int row, int modifiers = 0);
    Q_INVOKABLE void dragSelectTo(int index);     // arrastar sobre a sequência: da âncora até aqui
    Q_INVOKABLE void selectRange(int first, int last);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void extendSelection(int delta);  // Shift + ← / →
    Q_INVOKABLE void scrubTo(int index);          // playhead: muda o quadro atual (a seleção acompanha)
    Q_INVOKABLE bool isSelected(int index) const;

    // --- operações com quadros (seleção inteira, todas as camadas) -----------------------------------------------
    Q_INVOKABLE void addFrame();                  // quadro vazio depois da seleção
    Q_INVOKABLE void duplicateSelection();        // cópias logo depois de cada trecho selecionado
    Q_INVOKABLE void deleteSelection();
    Q_INVOKABLE void copySelection();
    Q_INVOKABLE void cutSelection();
    Q_INVOKABLE void paste();                     // depois da seleção
    Q_INVOKABLE void moveSelectionTo(int gap);    // gap 0..frameCount: entra antes do quadro `gap` (posição original)
    Q_INVOKABLE void moveSelectionBy(int delta);  // -1 / +1
    Q_INVOKABLE void setSelectionHold(int hold);
    Q_INVOKABLE void changeSelectionHold(int delta);
    // Arrastar a borda de exposição de um quadro: todos os passos do mesmo arraste viram um só no histórico.
    Q_INVOKABLE void dragHold(int index, int hold);
    Q_INVOKABLE void endHoldDrag();
    // --- conteúdo (camada atual ou todas, sem camadas bloqueadas) --------------------------------------------------
    Q_INVOKABLE void mirrorSelection(bool horizontal);
    Q_INVOKABLE void clearSelection();

    // --- camadas -----------------------------------------------------------------------------------------------
    Q_INVOKABLE void duplicateLayer(qulonglong layerId);
    Q_INVOKABLE bool mergeLayerDown(qulonglong layerId);
    Q_INVOKABLE void setLayerBlend(qulonglong layerId, const QString& blend);

    // --- gestos e navegação (V.3 fase 6) ------------------------------------------------------------------------------
    double rowHeight() const { return rowHeight_; }
    void setRowHeight(double height);
    // Escala vertical das linhas: multiplica a altura atual (`current` = a que está na tela, inclusive a automática).
    Q_INVOKABLE void scaleRows(double factor, double current);
    Q_INVOKABLE void autoRows() { setRowHeight(0); }
    // Zoom temporal mantendo parado o tick sob `viewX` (pixels da vista); devolve o novo contentX (já limitado).
    Q_INVOKABLE double zoomAtX(double factor, double viewX, double contentX, double viewWidth);
    // Duplo toque na timeline: amplia 2x a região tocada; já no máximo, volta a ver tudo. Devolve o novo contentX.
    Q_INVOKABLE double doubleTapZoom(double viewX, double contentX, double viewWidth);
    // Folhear (arrastar na tira/contador): quadro para um arraste de `dx` pixels a partir de `startIndex`.
    Q_INVOKABLE int scrubIndex(int startIndex, double dx, double pixelsPerFrame) const;
    Q_INVOKABLE void playFromStart(); // reprodução rápida desde o primeiro quadro

    // --- vista ------------------------------------------------------------------------------------------------------
    Q_INVOKABLE void zoomBy(double factor);
    Q_INVOKABLE void fitAll(double viewWidth);
    Q_INVOKABLE double frameX(int index) const;   // início do quadro, em pixels da timeline
    Q_INVOKABLE double frameWidth(int index) const;
    Q_INVOKABLE int frameAtX(double x) const;
    Q_INVOKABLE int gapAtX(double x) const;       // posição de soltar (0..frameCount) mais perto de x
    // contentX que deixa o quadro centralizado numa vista de `viewWidth` pixels (limitado ao conteúdo)
    Q_INVOKABLE double centeredContentX(int index, double viewWidth) const;

signals:
    void languageChanged(); // os textos das propriedades foram traduzidos de novo
    void selectionChanged();
    void clipboardChanged();
    void framesChanged();
    void zoomChanged();
    void playbackModeChanged();
    void onionChanged();
    void scopeChanged();
    void statusChanged();
    void layersChanged();
    void sessionModelsChanged();
    void rowsChanged();

private:
    AnimationDocument* doc() const { return editor_->document(); }
    void onSessionChanged();
    void setStatus(const QString& text);
    // Aplica a nova lista de quadros como UM passo do histórico (nada acontece se nada mudou).
    bool commit(const QString& text, const QList<AnimationFrame>& after, FrameId currentAfter, const QList<FrameId>& selectAfter,
                int mergeId = 0);
    QList<LayerId> contentLayers(QString* refusal) const;
    CelPtr mergedCel(FrameId frame, const Layer& lower, const Layer& upper, bool vector);
    void saveOnion();
    void removeSelection(const QString& text);

    EditorController* editor_;
    std::unique_ptr<FrameSelection> selection_;
    std::unique_ptr<QAbstractItemModel> ticks_;
    QList<QMetaObject::Connection> sessionConnections_;
    QList<AnimationFrame> clipboard_;
    QSettings settings_;
    double cellWidth_ = kDefaultCellWidth;
    double rowHeight_ = 0;
    int onionBefore_ = 1;
    int onionAfter_ = 1;
    bool onionTint_ = false;
    std::unique_ptr<SliderControl> onionOpacity_;
    bool scopeAll_ = false;
    QString status_;
    int holdDragId_ = 0;
    int holdDragCounter_ = 9000;
};

} // namespace flippad
