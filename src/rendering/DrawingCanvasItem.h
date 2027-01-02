#pragma once
#include <functional>
#include <memory>

#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <QQuickPaintedItem>
#include <QQuickWindow>

#include "rendering/FrameRenderer.h"
#include "stage/CanvasGestures.h"
#include "stage/StageViewport.h"
#include "rendering/PaintDensity.h"

namespace flippad {

// Item de Qt Quick que mostra o STAGE e o BACKSTAGE e traduz a entrada (mouse, toque e caneta) para o motor. Não
// rasteriza nem compõe nada: quem desenha é o DrawingEngine e quem compõe as camadas é o FrameRenderer.
//
// O item é a "janela" para a área de trabalho: um StageViewport (zoom + pan) define quais pixels do quadro aparecem.
// Sem um viewport externo o item cria o seu próprio, ajustado ao tamanho do item (o Stage preenche o item).
//   - Fora da área de trabalho: hachura. Backstage: creme com um véu sobre o desenho (não será exportado).
//   - Stage: papel, grade, onion skin e camadas; uma moldura azul marca os limites da animação.
//   - Entrada: modo Draw (pincel/borracha), Move (mover o desenho da célula atual, inclusive para fora/dentro do Stage),
//     Pan (mão), Pick (conta-gotas) e Edit (selecionar/transformar: só repassa o ponteiro e pinta a sobreposição).
//   - Gestos (V.3 fase 6): o toque passa pelo CanvasGestures (um dedo = ferramenta ou pan; dois ou mais = pan, pinça,
//     rotação, toques de desfazer/refazer, pinça rápida = ajustar), com rejeição de palma pela caneta; trackpad por
//     gestos nativos (zoom, rotação, ajuste inteligente, pan); roda = zoom, Alt + roda = girar a vista. Botão do meio = pan; roda = zoom no cursor; dois dedos = pinça (zoom) + arrasto (pan).
//
// Decisão técnica (mantida): QQuickPaintedItem com alvo "Image" é a opção pública mais simples do Qt 6 para exibir uma
// composição de QImage. A atualização usa só a região suja (update(rect)). Migrar para QSGTexture/QQuickRhiItem só
// trocaria ESTE arquivo e só será feito se as medições mostrarem gargalo.
class DrawingCanvasItem : public DensePaintedItem {
    Q_OBJECT
    Q_PROPERTY(flippad::FrameRenderer* renderer READ renderer WRITE setRenderer NOTIFY rendererChanged)
    Q_PROPERTY(flippad::StageViewport* viewport READ viewport WRITE setViewport NOTIFY viewportChanged)
    Q_PROPERTY(bool drawingEnabled READ drawingEnabled WRITE setDrawingEnabled NOTIFY drawingEnabledChanged)
    Q_PROPERTY(bool onionSkinEnabled READ onionSkinEnabled WRITE setOnionSkinEnabled NOTIFY onionSkinEnabledChanged)
    Q_PROPERTY(bool onionNextEnabled READ onionNextEnabled WRITE setOnionNextEnabled NOTIFY onionNextEnabledChanged)
    Q_PROPERTY(bool gridVisible READ gridVisible WRITE setGridVisible NOTIFY gridVisibleChanged)
    Q_PROPERTY(int gridSpacing READ gridSpacing WRITE setGridSpacing NOTIFY gridSpacingChanged)
    Q_PROPERTY(qreal onionPreviousOpacity READ onionPreviousOpacity WRITE setOnionPreviousOpacity NOTIFY onionOpacityChanged)
    Q_PROPERTY(qreal onionNextOpacity READ onionNextOpacity WRITE setOnionNextOpacity NOTIFY onionOpacityChanged)
    // quantos quadros anteriores/seguintes e coloração de referência (V.3 fase 4)
    Q_PROPERTY(int onionBefore READ onionBefore WRITE setOnionBefore NOTIFY onionOpacityChanged)
    Q_PROPERTY(int onionAfter READ onionAfter WRITE setOnionAfter NOTIFY onionOpacityChanged)
    Q_PROPERTY(bool onionTint READ onionTint WRITE setOnionTint NOTIFY onionOpacityChanged)
    Q_PROPERTY(int canvasWidth READ canvasWidth NOTIFY rendererChanged)
    Q_PROPERTY(int canvasHeight READ canvasHeight NOTIFY rendererChanged)
    // Pré-visualização do pincel no centro da vista (enquanto o tamanho/opacidade é ajustado) e contorno sob o cursor.
    Q_PROPERTY(bool brushPreviewVisible READ brushPreviewVisible WRITE setBrushPreviewVisible NOTIFY brushPreviewVisibleChanged)
public:
    explicit DrawingCanvasItem(QQuickItem* parent = nullptr);
    ~DrawingCanvasItem() override;
    FrameRenderer* renderer() const { return renderer_; }
    void setRenderer(FrameRenderer* renderer);
    StageViewport* viewport() const { return viewport_; }
    void setViewport(StageViewport* viewport); // nulo = volta ao viewport próprio do item
    bool drawingEnabled() const { return drawingEnabled_; }
    void setDrawingEnabled(bool enabled);
    bool onionSkinEnabled() const { return onionSkin_; }
    void setOnionSkinEnabled(bool enabled);
    bool onionNextEnabled() const { return onionNext_; }
    void setOnionNextEnabled(bool enabled);
    bool gridVisible() const { return gridVisible_; }
    void setGridVisible(bool visible);
    int gridSpacing() const { return gridSpacing_; }
    void setGridSpacing(int spacing);
    qreal onionPreviousOpacity() const { return onionPrevOpacity_; }
    void setOnionPreviousOpacity(qreal opacity);
    qreal onionNextOpacity() const { return onionNextOpacity_; }
    int onionBefore() const { return onionBefore_; }
    void setOnionBefore(int count);
    int onionAfter() const { return onionAfter_; }
    void setOnionAfter(int count);
    bool onionTint() const { return onionTint_; }
    void setOnionTint(bool tint);
    bool brushPreviewVisible() const { return brushPreview_; }
    void setBrushPreviewVisible(bool visible);
    void setOnionNextOpacity(qreal opacity);
    int canvasWidth() const;
    int canvasHeight() const;
    // Ponto do item -> ponto do quadro (e o inverso), pela vista atual. Para a entrada, os testes e a interface.
    Q_INVOKABLE QPointF toCanvas(const QPointF& itemPos) const;
    Q_INVOKABLE QPointF toItem(const QPointF& canvasPos) const;
    void paint(QPainter* painter) override;
signals:
    void rendererChanged();
    void viewportChanged();
    void drawingEnabledChanged();
    void onionSkinEnabledChanged();
    void onionNextEnabledChanged();
    void gridVisibleChanged();
    void gridSpacingChanged();
    void onionOpacityChanged();
    void brushPreviewVisibleChanged();
protected:
    // Eventos de caneta (QTabletEvent): ver DrawingCanvasItem::eventFilter.
    bool eventFilter(QObject* watched, QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseUngrabEvent() override;
    void wheelEvent(QWheelEvent* event) override;
    void hoverMoveEvent(QHoverEvent* event) override;
    void hoverLeaveEvent(QHoverEvent* event) override;
    void touchEvent(QTouchEvent* event) override;
    void touchUngrabEvent() override;
    bool event(QEvent* event) override; // gestos nativos de trackpad (macOS, Windows, Wayland/X11 com libinput)
    void itemChange(ItemChange change, const ItemChangeData& value) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
private:
    enum class Source { None, Mouse, Touch, Tablet };
    enum class Action { None, Draw, Move, Pan, Pick, Edit }; // o que a fonte de entrada ativa está fazendo
    using SampleFn = std::function<InputSample(const QPointF& canvasPos)>;
    DrawingEngine* engine() const { return renderer_ ? renderer_->engine() : nullptr; }
    bool beginAction(Source source, const QPointF& itemPos, const SampleFn& sample);
    void continueAction(const QPointF& itemPos, const SampleFn& sample);
    void endAction(bool commit); // termina a ação em andamento e libera a fonte de entrada (idempotente)
    void updateMove(const QPointF& itemPos);
    bool handleTablet(QTabletEvent* event);
    void connectEngine();
    void connectViewport();
    void onCelImageChanged(quint64 frameId, quint64 layerId, const QRect& dirty);
    // repinte da vista inteira; pedidos parciais (contorno do pincel, traço ao vivo) continuam com update(rect)
    void repaintAll();
    void onWindowActiveChanged();
    void updateCursor();
    CompositeOptions compositeOptions() const;
    void paintBrushOverlay(QPainter* painter);
    void paintStageFrame(QPainter* painter, const QTransform& toView, const StageView& view);
    void paintEditOverlay(QPainter* painter); // seleção, rascunho e caixa de transformação (V.3 fase 5)
    QRectF brushOutlineRect(QPointF itemPos) const;
    qint64 now() const { return clock_.elapsed(); }
    void applyGesture(const CanvasGestures::Step& step, const QTouchEvent* event);
    void schedulePendingTap();
    bool handleNativeGesture(QNativeGestureEvent* event);

    QPointer<FrameRenderer> renderer_;
    QPointer<QQuickWindow> trackedWindow_;
    std::unique_ptr<StageViewport> ownViewport_; // usado quando ninguém liga um viewport externo
    QPointer<StageViewport> viewport_;
    QList<QMetaObject::Connection> engineConnections_;
    bool drawingEnabled_ = true;
    bool onionSkin_ = false;
    bool onionNext_ = true;
    bool gridVisible_ = false;
    int gridSpacing_ = 30;
    qreal onionPrevOpacity_ = 0.30;
    qreal onionNextOpacity_ = 0.18;
    int onionBefore_ = 1;
    int onionAfter_ = 1;
    bool onionTint_ = false;
    Source source_ = Source::None;
    Action action_ = Action::None;
    int touchId_ = -1;
    QPointF lastPanPos_;      // em coordenadas do item
    QPointF moveStartStage_;  // ponto do quadro onde o "mover" começou
    QPointF lastPickStage_;   // último ponto do conta-gotas
    Qt::KeyboardModifiers modifiers_; // teclas no último evento de mouse/caneta (Shift/Alt na seleção e na transformação)
    bool brushPreview_ = false;
    bool hovering_ = false;
    QPointF hoverPos_;
    // gestos (V.3 fase 6)
    CanvasGestures gestures_;
    QElapsedTimer clock_;
    QTimer tapTimer_;               // duplo toque de dois dedos: decide se foi um ou dois toques
    double nativeRotation_ = 0;     // giro acumulado de um gesto nativo antes de destravar
    bool nativeRotating_ = false;
};

} // namespace flippad
