#include "rendering/DrawingCanvasItem.h"

#include <algorithm>
#include <cmath>

#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTabletEvent>
#include <QTouchEvent>
#include <QHoverEvent>
#include <QWheelEvent>

#include "drawing/BrushDabs.h"
#include "drawing/InputNormalizer.h"
#include "drawing/Paper.h"
#include "brand/Textures.h"
#include "rendering/StagePalette.h"
#include "stage/WorkspaceLimits.h"

namespace flippad {

DrawingCanvasItem::DrawingCanvasItem(QQuickItem* parent)
    : DensePaintedItem(parent)
    , ownViewport_(std::make_unique<StageViewport>())
{
    viewport_ = ownViewport_.get();
    connectViewport();
    setAcceptedMouseButtons(Qt::LeftButton | Qt::MiddleButton);
    setAcceptTouchEvents(true);
    setAcceptHoverEvents(true); // contorno do pincel sob o cursor do mouse
    setOpaquePainting(true); // a vista cobre tudo: evita mistura desnecessária
    setRenderTarget(QQuickPaintedItem::Image);
    updateCursor();
    clock_.start();
    tapTimer_.setSingleShot(true);
    connect(&tapTimer_, &QTimer::timeout, this, [this] {
        const QString action = gestures_.poll(now());
        if (!action.isEmpty())
            viewport_->requestGestureAction(action);
        else
            schedulePendingTap();
    });
}

DrawingCanvasItem::~DrawingCanvasItem() = default;

void DrawingCanvasItem::connectViewport()
{
    connect(viewport_, &StageViewport::changed, this, [this] { repaintAll(); });
    connect(viewport_, &StageViewport::modeChanged, this, &DrawingCanvasItem::updateCursor);
    connect(viewport_, &StageViewport::movePreviewChanged, this, [this] { repaintAll(); });
    connect(viewport_, &StageViewport::editOverlayChanged, this, [this] { repaintAll(); });
    connect(viewport_, &StageViewport::editCursorChanged, this, &DrawingCanvasItem::updateCursor);
}

void DrawingCanvasItem::setViewport(StageViewport* viewport)
{
    if (!viewport)
        viewport = ownViewport_.get();
    if (viewport == viewport_.data())
        return;
    endAction(false);
    if (viewport_)
        disconnect(viewport_, nullptr, this, nullptr);
    viewport_ = viewport;
    connectViewport();
    if (engine()) {
        viewport_->setStageSize(QSize(canvasWidth(), canvasHeight()));
        viewport_->setWorkspace(engine()->workspaceRect());
    }
    if (width() >= 1 && height() >= 1)
        viewport_->setViewportSize(QSizeF(width(), height()));
    updateCursor();
    emit viewportChanged();
    repaintAll();
}

void DrawingCanvasItem::connectEngine()
{
    for (const QMetaObject::Connection& c : std::as_const(engineConnections_))
        disconnect(c);
    engineConnections_.clear();
    if (!renderer_ || !renderer_->engine())
        return;
    DrawingEngine* eng = renderer_->engine();
    engineConnections_ << connect(eng, &DrawingEngine::celImageChanged, this, &DrawingCanvasItem::onCelImageChanged);
    engineConnections_ << connect(renderer_, &FrameRenderer::previewChanged, this, [this] { repaintAll(); }); // transformar/filtrar
    engineConnections_ << connect(eng, &DrawingEngine::brushChanged, this, [this] {
        if (brushPreview_ || hovering_)
            repaintAll(); // tamanho/formato novo: o contorno e a pré-visualização acompanham
    });
    engineConnections_ << connect(eng, &DrawingEngine::workspaceChanged, this,
                                  [this](const QRect& workspace) { viewport_->setWorkspace(workspace); });
    // Qualquer mudança estrutural/de composição repinta o item inteiro (é raro e necessário);
    // o desenho ao vivo usa só a região suja (onCelImageChanged).
    AnimationDocument* doc = eng->document();
    const auto repaintView = [this] { repaintAll(); };
    engineConnections_ << connect(doc, &AnimationDocument::currentFrameChanged, this, repaintView);
    engineConnections_ << connect(doc, &AnimationDocument::currentLayerChanged, this, repaintView); // muda a camada do onion skin
    engineConnections_ << connect(doc, &AnimationDocument::celChanged, this, repaintView);
    engineConnections_ << connect(doc, &AnimationDocument::compositionChanged, this, repaintView);
    engineConnections_ << connect(doc, &AnimationDocument::frameInserted, this, repaintView);
    engineConnections_ << connect(doc, &AnimationDocument::frameRemoved, this, repaintView);
    engineConnections_ << connect(doc, &AnimationDocument::frameMoved, this, repaintView);
}

void DrawingCanvasItem::setRenderer(FrameRenderer* renderer)
{
    if (renderer == renderer_.data())
        return;
    endAction(false);
    renderer_ = renderer;
    connectEngine();
    if (engine()) {
        viewport_->setStageSize(QSize(canvasWidth(), canvasHeight()));
        viewport_->setWorkspace(engine()->workspaceRect());
    }
    emit rendererChanged();
    repaintAll();
}

int DrawingCanvasItem::canvasWidth() const
{
    return engine() ? engine()->document()->settings().canvasWidth : 0;
}

int DrawingCanvasItem::canvasHeight() const
{
    return engine() ? engine()->document()->settings().canvasHeight : 0;
}

void DrawingCanvasItem::setDrawingEnabled(bool enabled)
{
    if (enabled == drawingEnabled_)
        return;
    if (!enabled && action_ != Action::Pan)
        endAction(true); // desabilitar finaliza o traço/arrasto em andamento (navegar pela vista continua permitido)
    drawingEnabled_ = enabled;
    emit drawingEnabledChanged();
}

void DrawingCanvasItem::setBrushPreviewVisible(bool visible)
{
    if (visible == brushPreview_)
        return;
    brushPreview_ = visible;
    emit brushPreviewVisibleChanged();
    repaintAll();
}

void DrawingCanvasItem::setOnionSkinEnabled(bool enabled)
{
    if (enabled == onionSkin_)
        return;
    onionSkin_ = enabled;
    emit onionSkinEnabledChanged();
    repaintAll();
}

void DrawingCanvasItem::setOnionNextEnabled(bool enabled)
{
    if (enabled == onionNext_)
        return;
    onionNext_ = enabled;
    emit onionNextEnabledChanged();
    repaintAll();
}

void DrawingCanvasItem::setGridVisible(bool visible)
{
    if (visible == gridVisible_)
        return;
    gridVisible_ = visible;
    emit gridVisibleChanged();
    repaintAll();
}

void DrawingCanvasItem::setGridSpacing(int spacing)
{
    spacing = qMax(4, spacing);
    if (spacing == gridSpacing_)
        return;
    gridSpacing_ = spacing;
    emit gridSpacingChanged();
    repaintAll();
}

void DrawingCanvasItem::setOnionPreviousOpacity(qreal opacity)
{
    opacity = qBound<qreal>(0.0, opacity, 1.0);
    if (qFuzzyCompare(opacity, onionPrevOpacity_))
        return;
    onionPrevOpacity_ = opacity;
    emit onionOpacityChanged();
    repaintAll();
}

void DrawingCanvasItem::setOnionBefore(int count)
{
    count = qBound(0, count, kMaxOnionFrames);
    if (count == onionBefore_)
        return;
    onionBefore_ = count;
    emit onionOpacityChanged();
    if (onionSkin_)
        repaintAll();
}

void DrawingCanvasItem::setOnionAfter(int count)
{
    count = qBound(0, count, kMaxOnionFrames);
    if (count == onionAfter_)
        return;
    onionAfter_ = count;
    emit onionOpacityChanged();
    if (onionSkin_)
        repaintAll();
}

void DrawingCanvasItem::setOnionTint(bool tint)
{
    if (tint == onionTint_)
        return;
    onionTint_ = tint;
    emit onionOpacityChanged();
    if (onionSkin_)
        repaintAll();
}

void DrawingCanvasItem::setOnionNextOpacity(qreal opacity)
{
    opacity = qBound<qreal>(0.0, opacity, 1.0);
    if (qFuzzyCompare(opacity, onionNextOpacity_))
        return;
    onionNextOpacity_ = opacity;
    emit onionOpacityChanged();
    repaintAll();
}

// ----------------------------------------------------------------------------- vista

void DrawingCanvasItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry)
{
    DensePaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size() && newGeometry.width() >= 1 && newGeometry.height() >= 1) {
        viewport_->setViewportSize(newGeometry.size());
        repaintAll(); // tamanho novo = imagem nova (começa transparente): ela inteira precisa ser pintada
    }
}

// O QQuickPaintedItem guarda "repintar tudo" como um retângulo NULO, e um update(rect) parcial no mesmo quadro troca
// esse nulo pelo retângulo pequeno (qquickpainteditem.cpp, Qt 6.4/6.5). Como o Qt reenvia o "hover" a cada quadro em
// que algo mudou, o contorno do pincel sob o mouse pedia um repinte parcial logo depois do zoom: só a região do
// contorno era pintada e o resto da vista ficava com a imagem anterior (rastros e quadros fantasmas ao dar zoom, mover a
// vista, mudar o Backstage ou redimensionar). Pedir o retângulo INTEIRO resolve na origem: a união com qualquer pedido
// parcial continua sendo a vista toda.
void DrawingCanvasItem::repaintAll()
{
    QQuickPaintedItem::update(boundingRect().toAlignedRect());
}

void DrawingCanvasItem::updateCursor()
{
    switch (viewport_ ? viewport_->mode() : StageViewport::Draw) {
    case StageViewport::Pan:
        setCursor(action_ == Action::Pan ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
        break;
    case StageViewport::Pick:
        setCursor(Qt::PointingHandCursor);
        break;
    case StageViewport::Move:
        setCursor(Qt::SizeAllCursor);
        break;
    case StageViewport::Edit:
        setCursor(Qt::CursorShape(viewport_->editCursor()));
        break;
    default:
        setCursor(Qt::CrossCursor);
        break;
    }
}

QPointF DrawingCanvasItem::toCanvas(const QPointF& itemPos) const
{
    return viewport_->view().toStage(itemPos);
}

QPointF DrawingCanvasItem::toItem(const QPointF& canvasPos) const
{
    return viewport_->view().toViewport(canvasPos);
}

CompositeOptions DrawingCanvasItem::compositeOptions() const
{
    CompositeOptions options;
    options.paper = true;
    options.gridVisible = gridVisible_;
    options.gridSpacing = gridSpacing_;
    options.onionSkin = onionSkin_;
    options.onionNext = onionNext_;
    options.previousOpacity = onionPrevOpacity_;
    options.nextOpacity = onionNextOpacity_;
    options.onionBefore = onionBefore_;
    options.onionAfter = onionAfter_;
    options.onionTint = onionTint_;
    if (viewport_->isMoving() && engine()) {
        options.previewLayer = engine()->document()->currentLayerId();
        options.previewOffset = viewport_->movePreview();
    }
    return options;
}

void DrawingCanvasItem::paint(QPainter* painter)
{
    const StageView& view = viewport_->view();
    const QRectF itemRect(0, 0, width(), height());
    const QTransform toView = view.stageToViewport();
    const QPolygonF workspace = view.workspacePolygonInViewport();
    const QPolygonF stage = view.stagePolygonInViewport();
    const bool turned = view.rotation() != 0.0;

    // as texturas acompanham a vista (arrastar o Stage arrasta a mesa e o papel junto), sem escalar com o zoom
    QTransform textureAnchor;
    textureAnchor.translate(toView.map(QPointF(0, 0)).x(), toView.map(QPointF(0, 0)).y());
    textureAnchor.rotate(view.rotation());
    // 1. além do limite da área de trabalho: o papelão kraft da mesa (não dá para desenhar aqui)
    QBrush table(brand::sharedTexture(QStringLiteral("papel"), tableLightColor(), tableLightColor(), 1.0));
    table.setTransform(textureAnchor);
    painter->fillRect(itemRect, table);
    // 2. Backstage: a folha de papel de rascunho sobre a mesa (com a vista girada, um polígono)
    painter->setRenderHint(QPainter::Antialiasing, turned);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0x3A, 0x26, 0x10, 34)); // a folha também faz uma sombrinha na mesa
    painter->drawPolygon(workspace.translated(0, 3));
    QBrush sheet(brand::sharedTexture(QStringLiteral("papel"), backstageColor(), backstageColor(), 1.0));
    sheet.setTransform(textureAnchor);
    painter->setBrush(sheet);
    painter->drawPolygon(workspace);
    // 3. Stage (papel, grade) + onion skin + camadas, inclusive o que está no Backstage
    if (renderer_) {
        painter->save();
        painter->setTransform(toView, true);
        if (turned)
            painter->setRenderHint(QPainter::SmoothPixmapTransform, true); // girado: amostragem suave
        QRectF clip = painter->clipBoundingRect();
        const QRectF visible = view.visibleStageRect();
        clip = clip.isEmpty() ? visible : clip.intersected(visible);
        renderer_->paintStage(*painter, compositeOptions(), clip);
        painter->restore();
    } else {
        painter->setBrush(paperColor());
        painter->drawPolygon(stage);
    }
    // 4. véu sobre o Backstage (só o que está fora do Stage): o que fica aqui não será exportado
    QPainterPath veil;
    veil.addPolygon(workspace);
    veil.closeSubpath();
    QPainterPath hole;
    hole.addPolygon(stage);
    hole.closeSubpath();
    painter->fillPath(veil.subtracted(hole), backstageVeilColor());
    // 5. limite da área de trabalho e a moldura do Stage
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setBrush(Qt::NoBrush);
    if (view.workspace() != QRect(QPoint(0, 0), view.stageSize())) {
        painter->setPen(QPen(workspaceEdgeColor(), 1.5, Qt::DashLine));
        painter->drawPolygon(workspace);
    }
    paintStageFrame(painter, toView, view);
    paintEditOverlay(painter);
    paintBrushOverlay(painter);
}

void DrawingCanvasItem::paintStageFrame(QPainter* painter, const QTransform& toView, const StageView& view)
{
    // A moldura fica TODA do lado de fora do Stage: o que se vê dentro dela é exatamente o que a exportação grava.
    // Largura fixa na tela (kFrameWidthPx): papelão kraft com sombra macia no papel, luz na borda de fora e o corte em
    // bisel por dentro (mais escuro), como uma moldura de papelão grosso.
    const double z = std::max(1e-6, view.zoom());
    const QRectF stageRect(QPointF(0, 0), QSizeF(view.stageSize()));
    const double f = kFrameWidthPx / z;
    const QPolygonF inner = toView.map(QPolygonF(stageRect));
    const QPolygonF outer = toView.map(QPolygonF(stageRect.adjusted(-f, -f, f, f)));
    QPainterPath outerPath;
    outerPath.addPolygon(outer);
    outerPath.closeSubpath();
    QPainterPath innerPath;
    innerPath.addPolygon(inner);
    innerPath.closeSubpath();
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    // sombra: duas camadas deslocadas para baixo (uma mais larga e fraca)
    QPainterPath soft;
    soft.addPolygon(toView.map(QPolygonF(stageRect.adjusted(-f - 3 / z, -f - 1 / z, f + 3 / z, f + 5 / z))));
    // (nunca por cima do Stage: a sombra é recortada pelo quadro, que precisa continuar com as cores exatas)
    painter->fillPath(soft.translated(0, 4).subtracted(innerPath),
                      QColor(frameShadowColor().red(), frameShadowColor().green(), frameShadowColor().blue(), 22));
    painter->fillPath(outerPath.translated(0, 3).subtracted(innerPath), frameShadowColor());
    // madeira da moldura
    QTransform grain;
    grain.translate(outer.value(0).x(), outer.value(0).y());
    grain.rotate(view.rotation());
    QBrush kraft(brand::sharedTexture(QStringLiteral("papel"), frameLightColor(), frameLightColor(), 1.0));
    kraft.setTransform(grain);
    painter->fillPath(outerPath.subtracted(innerPath), kraft);
    // o bisel: a faixa de dentro (o corte do papelão descendo até o desenho) é mais escura
    const double b = 3.2 / z;
    QPainterPath bevel;
    bevel.addPolygon(toView.map(QPolygonF(stageRect.adjusted(-b, -b, b, b))));
    bevel.closeSubpath();
    painter->fillPath(bevel.subtracted(innerPath), QColor(frameDarkColor().red(), frameDarkColor().green(), frameDarkColor().blue(), 200));
    // luz na borda de fora e o fio do corte rente ao quadro (1 px para fora: nenhum pixel do Stage é coberto)
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(QColor(0x9E, 0x7B, 0x55, 170), 1.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    painter->drawPolygon(outer);
    painter->setPen(QPen(QColor(255, 246, 228, 150), 1.0));
    painter->drawPolygon(toView.map(QPolygonF(stageRect.adjusted(-f + 1.3 / z, -f + 1.3 / z, f - 1.3 / z, f - 1.3 / z))));
    painter->setPen(QPen(frameEdgeColor(), 1.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    painter->drawPolygon(toView.map(QPolygonF(stageRect.adjusted(-0.7 / z, -0.7 / z, 0.7 / z, 0.7 / z))));
    painter->restore();
}

void DrawingCanvasItem::paintEditOverlay(QPainter* painter)
{
    const StageViewport::EditOverlay& o = viewport_->editOverlay();
    const QTransform toView = viewport_->view().stageToViewport();
    if (!viewport_->placementImage().isNull()) { // V.3 fase 7: imagem sendo colocada numa camada nova
        painter->save();
        painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter->setTransform(viewport_->placementTransform() * toView, true);
        painter->drawImage(QPointF(0, 0), viewport_->placementImage());
        painter->restore();
    }
    if (viewport_->guide().size() == 4) { // V.3 fase 7: caixa do texto em edição
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setBrush(Qt::NoBrush);
        const QPolygonF q = toView.map(viewport_->guide());
        painter->setPen(QPen(QColor(255, 255, 255, 230), 3));
        painter->drawPolygon(q);
        QPen dash(QColor(43, 108, 176), 1.5, Qt::CustomDashLine);
        dash.setDashPattern({4, 3});
        painter->setPen(dash);
        painter->drawPolygon(q);
        painter->restore();
    }
    if (o.selection.isEmpty() && o.draft.isEmpty() && !o.box)
        return;
    painter->save();
    painter->setBrush(Qt::NoBrush);
    // contorno "formigas": branco por baixo, tracejado escuro por cima (visível sobre qualquer desenho)
    const auto ants = [&](const QPainterPath& path) {
        const QPainterPath v = toView.map(path);
        painter->setRenderHint(QPainter::Antialiasing, false);
        painter->setPen(QPen(QColor(255, 255, 255, 230), 1));
        painter->drawPath(v);
        QPen dash(QColor(20, 30, 50, 230), 1, Qt::CustomDashLine);
        dash.setDashPattern({4, 4});
        painter->setPen(dash);
        painter->drawPath(v);
    };
    if (!o.selection.isEmpty())
        ants(o.selection);
    if (!o.draft.isEmpty()) {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->fillPath(toView.map(o.draft), QColor(43, 108, 176, 40));
        painter->restore();
        ants(o.draft);
    }
    if (o.box && o.quad.size() == 4) {
        painter->setRenderHint(QPainter::Antialiasing, true);
        const QPolygonF q = toView.map(o.quad);
        const QPointF center = (q[0] + q[2]) / 2;
        const QPointF topMid = (q[0] + q[1]) / 2;
        QPointF dir = topMid - center;
        const double len = std::hypot(dir.x(), dir.y());
        dir = len > 1e-9 ? dir / len : QPointF(0, -1);
        const QPointF rotate = topMid + dir * StageViewport::kRotateOffset;
        const QColor blue(43, 108, 176);
        painter->setPen(QPen(QColor(255, 255, 255, 220), 3));
        painter->drawPolygon(q);
        painter->drawLine(topMid, rotate);
        painter->setPen(QPen(blue, 1.5));
        painter->drawPolygon(q);
        painter->drawLine(topMid, rotate);
        const double h = 5;
        painter->setBrush(Qt::white);
        for (int i = 0; i < 4; ++i)
            for (const QPointF& p : {q[i], (q[i] + q[(i + 1) % 4]) / 2})
                painter->drawRect(QRectF(p.x() - h, p.y() - h, 2 * h, 2 * h));
        painter->setBrush(blue);
        painter->drawEllipse(rotate, 6, 6);
        // pivô: alvo
        const QPointF a = toView.map(o.anchor);
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(QColor(255, 255, 255, 230), 3));
        painter->drawEllipse(a, 6, 6);
        painter->setPen(QPen(QColor(230, 110, 0), 1.5));
        painter->drawEllipse(a, 6, 6);
        painter->drawLine(a + QPointF(-10, 0), a + QPointF(10, 0));
        painter->drawLine(a + QPointF(0, -10), a + QPointF(0, 10));
    }
    painter->restore();
}

QRectF DrawingCanvasItem::brushOutlineRect(QPointF itemPos) const
{
    if (!engine())
        return {};
    const double r = engine()->brush().maxRadius() / (1.0 + qMax(0.f, engine()->brush().tiltSize)) * viewport_->zoom() + 3;
    return QRectF(itemPos.x() - r, itemPos.y() - r, 2 * r, 2 * r);
}

void DrawingCanvasItem::paintBrushOverlay(QPainter* painter)
{
    if (!engine() || viewport_->mode() != StageViewport::Draw)
        return;
    const BrushSettings& b = engine()->brush();
    const double zoom = viewport_->zoom();
    const auto outline = [&](QPointF center) {
        painter->save();
        painter->translate(center);
        painter->rotate((b.engine == BrushEngine::Dab ? b.angle : 0.0) + viewport_->rotation()); // a ponta gira com a vista
        const double r = qMax(1.0, b.width * 0.5 * zoom);
        const double ry = b.engine == BrushEngine::Dab ? qMax(1.0, r * b.roundness) : r;
        painter->setBrush(Qt::NoBrush);
        for (const auto& pen : {QPen(QColor(255, 255, 255, 200), 3), QPen(QColor(30, 40, 60, 220), 1)}) {
            painter->setPen(pen);
            if (b.engine == BrushEngine::Dab && b.shape == BrushShape::Square)
                painter->drawRect(QRectF(-r, -ry, 2 * r, 2 * ry));
            else
                painter->drawEllipse(QPointF(0, 0), r, ry);
        }
        painter->restore();
    };
    painter->setRenderHint(QPainter::Antialiasing, true);
    if (brushPreview_) { // pré-visualização: um carimbo de verdade, na cor e opacidade atuais, no centro da vista
        const QPointF center(width() / 2, height() / 2);
        if (b.engine == BrushEngine::Dab && b.tool != ToolType::Smudge) {
            const int side = int(std::ceil(b.maxRadius() * 2 + 4));
            QImage mask(side, side, QImage::Format_Alpha8);
            mask.fill(0);
            Dab d = DabWalker(b).makeDab(side / 2.0, side / 2.0, 1.f, 0.f, 0.f);
            dabs::stamp(mask, QPoint(0, 0), b, d);
            QImage dab(side, side, QImage::Format_ARGB32_Premultiplied);
            dab.fill(Qt::transparent);
            BrushSettings ink = b;
            ink.tool = ToolType::Brush;
            if (b.tool == ToolType::Eraser)
                ink.color = QColor(120, 120, 120);
            dabs::composite(dab, QPoint(0, 0), dab, QPoint(0, 0), mask, QPoint(0, 0), QRect(0, 0, side, side), ink);
            painter->save();
            painter->translate(center);
            painter->rotate(viewport_->rotation());
            painter->scale(zoom, zoom);
            painter->setRenderHint(QPainter::SmoothPixmapTransform, zoom < 1);
            painter->drawImage(QPointF(-side / 2.0, -side / 2.0), dab);
            painter->restore();
        } else {
            QColor fill = b.color;
            fill.setAlphaF(fill.alphaF() * b.opacity);
            painter->setPen(Qt::NoPen);
            painter->setBrush(fill);
            const double r = qMax(1.0, b.width * 0.5 * zoom);
            painter->drawEllipse(center, r, r);
        }
        outline(center);
    }
    if (hovering_ && source_ != Source::Touch)
        outline(hoverPos_);
}

void DrawingCanvasItem::hoverMoveEvent(QHoverEvent* event)
{
    if (viewport_->mode() == StageViewport::Edit && source_ == Source::None)
        viewport_->editHover(toCanvas(event->position())); // o controlador escolhe o cursor da alça sob o ponteiro
    const QRectF before = brushOutlineRect(hoverPos_);
    hovering_ = true;
    hoverPos_ = event->position();
    update(before.united(brushOutlineRect(hoverPos_)).toAlignedRect().adjusted(-2, -2, 2, 2));
}

void DrawingCanvasItem::hoverLeaveEvent(QHoverEvent*)
{
    if (!hovering_)
        return;
    hovering_ = false;
    update(brushOutlineRect(hoverPos_).toAlignedRect().adjusted(-2, -2, 2, 2));
}

void DrawingCanvasItem::onCelImageChanged(quint64 frameId, quint64 layerId, const QRect& dirty)
{
    if (!engine())
        return;
    const AnimationDocument* doc = engine()->document();
    if (frameId != doc->currentFrameId())
        return;
    if (dirty.isEmpty()) {
        repaintAll();
        return;
    }
    // Atualiza só a região suja (do quadro para o item). Como as camadas de cima precisam ser recompostas nessa
    // região, o FrameRenderer repinta TODAS as camadas nela.
    // com efeitos na camada (desfoque, lente...), a mudança aparece também em volta: repinta o alcance deles
    const QRect affected = renderer_ ? renderer_->affectedRect(LayerId(layerId), dirty) : dirty;
    update(viewport_->view().stageToViewport().mapRect(QRectF(affected)).adjusted(-2, -2, 2, 2).toAlignedRect());
}

// ----------------------------------------------------------------------------- entrada

bool DrawingCanvasItem::beginAction(Source source, const QPointF& itemPos, const SampleFn& sample)
{
    if (source_ != Source::None)
        return false;
    switch (viewport_->mode()) {
    case StageViewport::Pan:
        source_ = source;
        action_ = Action::Pan;
        lastPanPos_ = itemPos;
        updateCursor();
        return true;
    case StageViewport::Pick:
        source_ = source;
        action_ = Action::Pick;
        lastPickStage_ = toCanvas(itemPos);
        viewport_->requestPick(lastPickStage_, false);
        return true;
    case StageViewport::Move:
        if (!engine() || !drawingEnabled_ || !engine()->canDraw())
            return false; // camada bloqueada/oculta, reprodução ou entrada desabilitada
        source_ = source;
        action_ = Action::Move;
        moveStartStage_ = toCanvas(itemPos);
        return true;
    case StageViewport::Edit:
        if (!drawingEnabled_)
            return false;
        source_ = source;
        action_ = Action::Edit;
        viewport_->editPointer(StageViewport::EditPress, toCanvas(itemPos), int(modifiers_));
        return true;
    default:
        if (!engine() || !drawingEnabled_)
            return false;
        if (!engine()->beginStroke(sample(toCanvas(itemPos))))
            return false; // camada bloqueada/oculta ou entrada desabilitada
        source_ = source;
        action_ = Action::Draw;
        return true;
    }
}

void DrawingCanvasItem::continueAction(const QPointF& itemPos, const SampleFn& sample)
{
    switch (action_) {
    case Action::Draw:
        if (engine())
            engine()->addSample(sample(toCanvas(itemPos)));
        break;
    case Action::Move:
        updateMove(itemPos);
        break;
    case Action::Pan:
        viewport_->panBy(itemPos - lastPanPos_);
        lastPanPos_ = itemPos;
        break;
    case Action::Pick:
        lastPickStage_ = toCanvas(itemPos);
        viewport_->requestPick(lastPickStage_, false);
        break;
    case Action::Edit:
        viewport_->editPointer(StageViewport::EditDrag, toCanvas(itemPos), int(modifiers_));
        break;
    case Action::None:
        break;
    }
}

void DrawingCanvasItem::updateMove(const QPointF& itemPos)
{
    if (!engine())
        return;
    const AnimationDocument* doc = engine()->document();
    const CelPtr cel = doc->cel(doc->currentFrameId(), doc->currentLayerId());
    if (!cel)
        return; // célula vazia: não há o que mover
    const QPointF d = toCanvas(itemPos) - moveStartStage_;
    // O deslocamento é em pixels inteiros do quadro (o conteúdo continua nítido) e o desenho não passa do limite da
    // área de trabalho (o que também limita a memória).
    const QPoint offset = WorkspaceLimits::clampMove(cel->bounds(), engine()->workspaceRect(), QPoint(qRound(d.x()), qRound(d.y())));
    viewport_->setMovePreview(offset);
}

void DrawingCanvasItem::endAction(bool commit)
{
    const Action action = action_;
    action_ = Action::None;
    source_ = Source::None;
    touchId_ = -1;
    switch (action) {
    case Action::Draw:
        if (engine()) {
            if (commit)
                engine()->endStroke();
            else
                engine()->cancelStroke();
        }
        break;
    case Action::Move:
        if (commit)
            viewport_->commitMove();
        else
            viewport_->cancelMove();
        break;
    case Action::Pan:
        updateCursor();
        break;
    case Action::Pick:
        if (commit)
            viewport_->requestPick(lastPickStage_, true); // soltar confirma a cor e volta à ferramenta anterior
        break;
    case Action::Edit:
        viewport_->editPointer(commit ? StageViewport::EditRelease : StageViewport::EditCancel, QPointF(), int(modifiers_));
        break;
    case Action::None:
        break;
    }
}

void DrawingCanvasItem::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::MiddleButton) { // botão do meio: arrastar a vista em qualquer modo
        if (source_ != Source::None) {
            event->ignore();
            return;
        }
        source_ = Source::Mouse;
        action_ = Action::Pan;
        lastPanPos_ = event->position();
        updateCursor();
        event->accept();
        return;
    }
    if (event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }
    modifiers_ = event->modifiers();
    const bool started = beginAction(Source::Mouse, event->position(),
                                     [event](const QPointF& canvas) { return InputNormalizer::fromMouse(*event, canvas); });
    event->setAccepted(started);
}

void DrawingCanvasItem::mouseMoveEvent(QMouseEvent* event)
{
    if (source_ != Source::Mouse) {
        event->ignore();
        return;
    }
    event->accept();
    modifiers_ = event->modifiers();
    continueAction(event->position(), [event](const QPointF& canvas) { return InputNormalizer::fromMouse(*event, canvas); });
}

void DrawingCanvasItem::mouseReleaseEvent(QMouseEvent* event)
{
    if (source_ != Source::Mouse) {
        event->ignore();
        return;
    }
    event->accept();
    continueAction(event->position(), [event](const QPointF& canvas) { return InputNormalizer::fromMouse(*event, canvas); });
    endAction(true);
}

void DrawingCanvasItem::mouseUngrabEvent()
{
    if (source_ == Source::Mouse)
        endAction(true); // perdeu a captura no meio do traço: o traço termina aqui
}

void DrawingCanvasItem::wheelEvent(QWheelEvent* event)
{
    // Roda do mouse (passos de 15°) ou toque de dois dedos no touchpad (pixels): zoom em torno do cursor.
    const GestureSettings& g = viewport_->gestureSettings();
    if (event->modifiers() & Qt::AltModifier) { // Alt + roda: girar a vista (alguns sistemas trocam o eixo com Alt)
        const QPoint d = event->angleDelta();
        const int steps = d.y() != 0 ? d.y() : d.x();
        if (steps == 0 || !g.rotate) {
            event->ignore();
            return;
        }
        viewport_->rotateAt(steps / 120.0 * 5.0, event->position());
        event->accept();
        return;
    }
    double factor = 1.0;
    if (!event->pixelDelta().isNull())
        factor = std::pow(1.0025, event->pixelDelta().y());
    else if (event->angleDelta().y() != 0)
        factor = std::pow(1.15, event->angleDelta().y() / 120.0);
    if (factor == 1.0) {
        event->ignore();
        return;
    }
    viewport_->zoomAt(std::pow(factor, std::clamp(g.zoomSensitivity, 0.25, 4.0)), event->position());
    event->accept();
}

void DrawingCanvasItem::touchEvent(QTouchEvent* event)
{
    gestures_.setSettings(viewport_->gestureSettings());
    if (event->type() == QEvent::TouchCancel) {
        applyGesture(gestures_.cancel(), event);
        event->accept();
        return;
    }
    QList<CanvasGestures::Point> active; // dedos que continuam na tela
    for (const QEventPoint& point : event->points())
        if (point.state() != QEventPoint::State::Released)
            active.append({point.id(), point.position()});
    applyGesture(gestures_.update(active, now()), event);
    event->accept(); // o toque é todo do canvas (ferramenta, vista ou gesto)
}

void DrawingCanvasItem::applyGesture(const CanvasGestures::Step& step, const QTouchEvent* event)
{
    const QEventPoint* point = nullptr; // o dedo da ferramenta neste evento
    if (event && step.toolId >= 0)
        for (const QEventPoint& p : event->points())
            if (p.id() == step.toolId)
                point = &p;
    const auto sampleFor = [](const QEventPoint* p) {
        return [p](const QPointF& canvas) { return InputNormalizer::fromTouch(*p, canvas); };
    };
    if (step.toolEnd && source_ == Source::Touch) {
        if (step.toolCommit && point)
            continueAction(point->position(), sampleFor(point));
        endAction(step.toolCommit); // descartar = o traço do primeiro dedo era o começo de um gesto (ou uma palma)
    }
    if (step.toolBegin && point && source_ == Source::None) {
        if (beginAction(Source::Touch, point->position(), sampleFor(point)))
            touchId_ = point->id();
    }
    if (step.toolMove && point && source_ == Source::Touch && touchId_ == point->id())
        continueAction(point->position(), sampleFor(point));
    if (step.view) {
        if (step.scale != 1.0)
            viewport_->zoomAt(step.scale, step.pivot);
        if (step.rotation != 0.0)
            viewport_->rotateAt(step.rotation, step.pivot);
        if (!step.pan.isNull())
            viewport_->panBy(step.pan);
    }
    if (step.snapRotation)
        viewport_->snapRotation();
    if (step.action == QLatin1String("fit"))
        viewport_->fit();
    else if (!step.action.isEmpty())
        viewport_->requestGestureAction(step.action);
    schedulePendingTap();
}

void DrawingCanvasItem::schedulePendingTap()
{
    const qint64 deadline = gestures_.pendingDeadline();
    if (deadline < 0) {
        tapTimer_.stop();
        return;
    }
    tapTimer_.start(int(std::max<qint64>(1, deadline - now() + 1)));
}

bool DrawingCanvasItem::event(QEvent* event)
{
    if (event->type() == QEvent::NativeGesture && handleNativeGesture(static_cast<QNativeGestureEvent*>(event)))
        return true;
    return QQuickPaintedItem::event(event);
}

bool DrawingCanvasItem::handleNativeGesture(QNativeGestureEvent* event)
{
    const GestureSettings& g = viewport_->gestureSettings();
    const QPointF pos = event->position();
    switch (event->gestureType()) {
    case Qt::BeginNativeGesture:
        nativeRotation_ = 0;
        nativeRotating_ = false;
        break;
    case Qt::ZoomNativeGesture: // valor = variação relativa (0,1 = 10% maior)
        if (g.pinchZoom && event->value() > -1.0)
            viewport_->zoomAt(std::pow(1.0 + event->value(), std::clamp(g.zoomSensitivity, 0.25, 4.0)), pos);
        break;
    case Qt::RotateNativeGesture: // valor = graus desde o último evento
        if (g.rotate) {
            if (!nativeRotating_) {
                nativeRotation_ += event->value();
                nativeRotating_ = std::abs(nativeRotation_) >= g.rotateThreshold;
            } else {
                viewport_->rotateAt(event->value(), pos);
            }
        }
        break;
    case Qt::SmartZoomNativeGesture: // toque duplo de dois dedos no trackpad
        if (g.quickFit)
            viewport_->fit();
        break;
    case Qt::PanNativeGesture:
        if (g.twoFingerPan)
            viewport_->panBy(-event->delta());
        break;
    case Qt::EndNativeGesture:
        if (nativeRotating_ && g.rotateSnap)
            viewport_->snapRotation();
        nativeRotating_ = false;
        break;
    default:
        return false;
    }
    event->accept();
    return true;
}

void DrawingCanvasItem::touchUngrabEvent()
{
    if (source_ == Source::Touch)
        endAction(true);
}

// O Qt Quick 6.4 não entrega QTabletEvent a um QQuickItem personalizado (só aos pointer handlers
// do QML) e converteria a caneta em mouse, perdendo pressão e a ponta "borracha". O caminho
// público para receber o evento original é um filtro de eventos na janela: ele vê o QTabletEvent
// antes do Qt Quick. Só consumimos eventos que começam sobre este item (ou que continuam um traço
// de caneta já iniciado nele); o resto segue o caminho normal.
bool DrawingCanvasItem::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == trackedWindow_.data()) {
        switch (event->type()) {
        case QEvent::TabletPress:
        case QEvent::TabletMove:
        case QEvent::TabletRelease:
            if (handleTablet(static_cast<QTabletEvent*>(event)))
                return true;
            break;
        default:
            break;
        }
    }
    return QQuickPaintedItem::eventFilter(watched, event);
}

bool DrawingCanvasItem::handleTablet(QTabletEvent* event)
{
    if (!engine())
        return false;
    const QPointF itemPos = mapFromScene(event->position());
    const SampleFn sample = [event](const QPointF& canvas) { return InputNormalizer::fromTablet(*event, canvas); };
    modifiers_ = event->modifiers();
    switch (event->type()) {
    case QEvent::TabletPress:
        if (!isVisible() || !isEnabled() || !contains(itemPos))
            return false;
        // a caneta encostou: um traço de dedo em andamento era a palma (descartado) e os dedos passam a ser ignorados
        gestures_.setSettings(viewport_->gestureSettings());
        applyGesture(gestures_.stylusDown(now()), nullptr);
        if (source_ != Source::None)
            return false;
        if (!drawingEnabled_ && viewport_->mode() != StageViewport::Pan)
            return false;
        beginAction(Source::Tablet, itemPos, sample); // se não puder (camada bloqueada...), o evento é consumido mesmo assim
        event->accept();
        return true;
    case QEvent::TabletMove:
        if (source_ != Source::Tablet)
            return false;
        continueAction(itemPos, sample);
        event->accept();
        return true;
    case QEvent::TabletRelease:
        gestures_.stylusUp(now());
        if (source_ != Source::Tablet)
            return false;
        endAction(true); // a amostra de soltar tem pressão 0: não vira ponto do traço
        event->accept();
        return true;
    default:
        return false;
    }
}

// QQuickItem do Qt 6.4 não tem um gancho "a janela perdeu o foco": observamos o sinal
// QWindow::activeChanged da janela em que o item está.
void DrawingCanvasItem::onWindowActiveChanged()
{
    if (trackedWindow_ && !trackedWindow_->isActive())
        endAction(true);
}

void DrawingCanvasItem::itemChange(ItemChange change, const ItemChangeData& value)
{
    if ((change == ItemVisibleHasChanged || change == ItemEnabledHasChanged) && !value.boolValue)
        endAction(true);
    if (change == ItemSceneChange) {
        if (trackedWindow_) {
            disconnect(trackedWindow_, &QWindow::activeChanged, this, &DrawingCanvasItem::onWindowActiveChanged);
            trackedWindow_->removeEventFilter(this);
        }
        trackedWindow_ = value.window;
        if (trackedWindow_) {
            connect(trackedWindow_, &QWindow::activeChanged, this, &DrawingCanvasItem::onWindowActiveChanged);
            trackedWindow_->installEventFilter(this);
        }
    }
    QQuickPaintedItem::itemChange(change, value);
}

} // namespace flippad
