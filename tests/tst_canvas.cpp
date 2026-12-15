#include <QPointingDevice>
#include <QtQuick/QQuickWindow>
#include <memory>
#include <QtTest>

#include "drawing/Paper.h"
#include "rendering/DrawingCanvasItem.h"
#include "stage/WorkspaceLimits.h"

using namespace flippad;

namespace {

AnimationSettings smallCanvas()
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 100;
    return s;
}

// Janela Qt Quick real (software, offscreen) com um DrawingCanvasItem de 400x200 (o dobro do canvas).
struct CanvasRig {
    AnimationDocument doc{smallCanvas(), 3};
    DrawingEngine engine{&doc};
    FrameRenderer renderer{&engine};
    QQuickWindow window;
    // setParentItem NÃO passa a posse do QObject para a janela: sem dono, o item vazava (achado pelo LeakSanitizer).
    // Declarado depois da janela, é destruído antes dela.
    std::unique_ptr<DrawingCanvasItem> itemOwner{new DrawingCanvasItem};
    DrawingCanvasItem* item = itemOwner.get();
    int finished = 0;

    CanvasRig()
    {
        QObject::connect(&engine, &DrawingEngine::strokeFinished, &doc,
                         [this](quint64 f, quint64 l, const CelPtr&, const CelPtr& after) {
                             ++finished;
                             doc.setCel(f, l, after);
                         });
        item->setParentItem(window.contentItem());
        item->setSize(QSizeF(400, 200));
        item->setRenderer(&renderer);
        engine.setWidth(8);
        window.resize(400, 200);
        window.show();
        static_cast<void>(QTest::qWaitForWindowExposed(&window));
    }

    // Liga o Backstage: a área de trabalho passa a ter margem (expansion = múltiplos do Stage por lado).
    void useBackstage(double expansion)
    {
        WorkspaceLimits limits;
        limits.expansion = expansion;
        engine.setWorkspaceRect(limits.workspaceFor(QSize(200, 100)));
    }
    StageViewport* viewport() const { return item->viewport(); }
    QImage grab() { return window.grabWindow(); }
    CelPtr cel() const { return doc.cel(doc.currentFrameId(), doc.currentLayerId()); }
    int strokeCount() const { return cel() ? int(cel()->strokeCount()) : 0; }

    void mouseStroke(QPoint a, QPoint b)
    {
        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, a);
        QTest::mouseMove(&window, (a + b) / 2);
        QTest::mouseMove(&window, b);
        QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, b);
    }
};

// O Qt Quick entrega os eventos de toque "Updated" no próximo quadro (comprime e adia): antes de conferir o efeito de um
// movimento, deixe-os chegar. Pressionar e soltar chegam na hora. (Cada QTest::touchEvent() cria uma sequência nova: um
// ponto "stationary" ficaria sem posição conhecida; por isso os testes reenviam a posição com move().)
void settle()
{
    QTest::qWait(40);
}

QPointingDevice* touchDevice()
{
    static QPointingDevice* device = QTest::createTouchDevice();
    return device;
}

// Quantos pixels da tela diferem da mesma vista pintada do zero, depois de um quadro de verdade (é nele que o Qt reenvia
// o "hover" ao item sob o mouse). Diferença = sobra de um estado anterior na tela (rastro, zoom ou quadro fantasma).
int ghostPixels(CanvasRig& s)
{
    settle();
    const QImage shown = s.grab();
    // A referência: a vista inteira pintada do zero, pelo mesmo caminho do app (o retângulo todo). Sem recorte, o QPainter
    // rasteriza um anel girado com outro antisserrilhado (56 pixels num giro de 10°): diferença de desenho, não sobra.
    s.item->update(s.item->boundingRect().toAlignedRect());
    const QImage fresh = s.grab();
    if (shown.size() != fresh.size())
        return shown.width() * shown.height();
    // até 2 por canal é arredondamento do QPainter (imagem escalada sob outro recorte), não sobra de antes
    const auto far = [](QRgb a, QRgb b) {
        return std::abs(qRed(a) - qRed(b)) > 2 || std::abs(qGreen(a) - qGreen(b)) > 2 || std::abs(qBlue(a) - qBlue(b)) > 2;
    };
    int differing = 0;
    for (int y = 0; y < shown.height(); ++y)
        for (int x = 0; x < shown.width(); ++x)
            differing += far(shown.pixel(x, y), fresh.pixel(x, y));
    return differing;
}

void wheelAt(QQuickWindow& window, QPoint at, int angle, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    QWheelEvent wheel(at, window.mapToGlobal(at), QPoint(), QPoint(0, angle), Qt::NoButton, modifiers,
                      Qt::NoScrollPhase, false);
    QGuiApplication::sendEvent(&window, &wheel);
}

} // namespace

class TstCanvas : public QObject {
    Q_OBJECT
private slots:
    void mouseDrawsOnlyOnTheSelectedCellWithCoordinatesMappedToTheCanvas()
    {
        CanvasRig s;
        const FrameId frame = s.doc.currentFrameId();
        const LayerId layer = s.doc.currentLayerId();
        s.mouseStroke({100, 60}, {300, 60}); // a janela mostra o canvas com o dobro da escala
        QCOMPARE(s.finished, 1);
        QCOMPARE(s.strokeCount(), 1);
        const Stroke& st = s.cel()->strokes().first();
        QVERIFY(qAbs(st.points.first().x - 50.f) < 0.01f && qAbs(st.points.first().y - 30.f) < 0.01f);
        QVERIFY(qAbs(st.points.last().x - 150.f) < 0.01f && qAbs(st.points.last().y - 30.f) < 0.01f);
        QCOMPARE(st.points.first().pressure, 1.f); // mouse: pressão padrão

        for (int fi = 0; fi < s.doc.frameCount(); ++fi) { // nenhuma outra célula foi tocada
            for (int li = 0; li < s.doc.layerCount(); ++li) {
                const bool target = s.doc.frameAt(fi).id() == frame && s.doc.layerAt(li).id == layer;
                QCOMPARE(bool(s.doc.cel(s.doc.frameAt(fi).id(), s.doc.layerAt(li).id)), target);
            }
        }
    }

    void thePaintedCanvasShowsTheDrawingInTheRealScenegraph()
    {
        CanvasRig s;
        s.engine.setColor(Qt::red);
        s.engine.setWidth(20);
        s.mouseStroke({60, 100}, {340, 100}); // faixa vermelha no meio (canvas: y=50)
        QTRY_VERIFY(s.window.grabWindow().pixelColor(200, 100) == QColor(Qt::red));
        const QImage shot = s.window.grabWindow();
        QCOMPARE(shot.pixelColor(200, 100), QColor(Qt::red));
        QCOMPARE(shot.pixelColor(200, 20), paperColor()); // fora do traço: o papel
    }

    void tabletEventsCarryPressureAndTheEraserTipErases()
    {
        CanvasRig s;
        const QPointingDevice pen(QStringLiteral("pen"), 11, QInputDevice::DeviceType::Stylus,
                                  QPointingDevice::PointerType::Pen,
                                  QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 1);
        const QPointingDevice eraser(QStringLiteral("eraser"), 12, QInputDevice::DeviceType::Stylus,
                                     QPointingDevice::PointerType::Eraser,
                                     QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 1);
        const auto send = [&](QEvent::Type type, const QPointingDevice* dev, QPointF pos, qreal pressure) {
            QTabletEvent ev(type, dev, pos, pos, pressure, 0.f, 0.f, 0.f, 0.0, 0.f, Qt::NoModifier, Qt::LeftButton,
                            type == QEvent::TabletRelease ? Qt::NoButton : Qt::LeftButton);
            QCoreApplication::sendEvent(&s.window, &ev);
        };
        send(QEvent::TabletPress, &pen, {100, 60}, 0.9);
        send(QEvent::TabletMove, &pen, {200, 60}, 0.5);
        send(QEvent::TabletMove, &pen, {300, 60}, 0.2);
        send(QEvent::TabletRelease, &pen, {300, 60}, 0.0);
        QCOMPARE(s.strokeCount(), 1);
        const Stroke& st = s.cel()->strokes().first();
        QVERIFY2(st.points.size() >= 3, "a caneta precisa gerar pontos próprios (não mouse sintetizado)");
        QVERIFY(qAbs(st.points[0].pressure - 0.9f) < 0.01f);
        QVERIFY(qAbs(st.points[1].pressure - 0.5f) < 0.01f);
        QVERIFY(qAbs(st.points[2].pressure - 0.2f) < 0.01f);
        QCOMPARE(st.brush.tool, ToolType::Brush);
        QCOMPARE(s.finished, 1); // o release não virou um ponto/traço extra

        send(QEvent::TabletPress, &eraser, {200, 20}, 1.0); // a ponta "borracha" apaga
        send(QEvent::TabletMove, &eraser, {200, 100}, 1.0);
        send(QEvent::TabletRelease, &eraser, {200, 100}, 0.0);
        QCOMPARE(s.strokeCount(), 2);
        QCOMPARE(s.cel()->strokes().last().brush.tool, ToolType::Eraser);
        QCOMPARE(s.engine.brush().tool, ToolType::Brush); // a ferramenta escolhida não mudou
    }

    void oneFingerDraws()
    {
        CanvasRig s;
        QTest::touchEvent(&s.window, touchDevice()).press(0, QPoint(100, 60), &s.window);
        QTest::touchEvent(&s.window, touchDevice()).move(0, QPoint(200, 60), &s.window);
        QVERIFY(s.engine.isStroking());
        QTest::touchEvent(&s.window, touchDevice()).release(0, QPoint(300, 60), &s.window);
        QCOMPARE(s.finished, 1);
        QCOMPARE(s.strokeCount(), 1);
        QCOMPARE(s.cel()->strokes().first().points.first().pressure, 1.f); // a pressão de toque é ignorada de propósito
    }

    void aSecondFingerTurnsTheTouchIntoAPinchGestureAndDiscardsTheStrokeInProgress()
    {
        CanvasRig s;
        StageViewport* vp = s.item->viewport();
        const double zoom0 = vp->zoom();
        QTest::touchEvent(&s.window, touchDevice()).press(0, QPoint(150, 100), &s.window);
        QVERIFY(s.engine.isStroking());
        QTest::touchEvent(&s.window, touchDevice()).move(0, QPoint(150, 100), &s.window).press(1, QPoint(250, 100), &s.window); // 2º dedo
        QVERIFY2(!s.engine.isStroking(), "o segundo dedo descarta o traço do primeiro");
        const QPointF anchor = s.item->toCanvas(QPointF(200, 100)); // ponto do quadro sob o centro dos dedos
        QTest::touchEvent(&s.window, touchDevice()).move(0, QPoint(100, 100), &s.window).move(1, QPoint(300, 100), &s.window); // afastam: 2x
        settle();
        QVERIFY2(qAbs(vp->zoom() - zoom0 * 2) < 1e-6, "afastar os dedos aumenta o zoom na mesma proporção");
        QVERIFY2((s.item->toCanvas(QPointF(200, 100)) - anchor).manhattanLength() < 1e-6, "o ponto sob os dedos não se move");
        QTest::touchEvent(&s.window, touchDevice()).move(0, QPoint(80, 120), &s.window).move(1, QPoint(280, 120), &s.window); // arrastam
        settle();
        QVERIFY((s.item->toCanvas(QPointF(180, 120)) - anchor).manhattanLength() < 1e-6); // o conteúdo acompanhou os dedos
        QTest::touchEvent(&s.window, touchDevice()).release(0, QPoint(80, 120), &s.window).move(1, QPoint(280, 120), &s.window);
        QTest::touchEvent(&s.window, touchDevice()).move(1, QPoint(270, 130), &s.window); // sobrou um dedo: não desenha
        settle();
        QTest::touchEvent(&s.window, touchDevice()).release(1, QPoint(270, 130), &s.window);
        settle();
        QCOMPARE(s.finished, 0);
        QCOMPARE(s.strokeCount(), 0);
        // com todos os dedos fora da tela, um dedo volta a desenhar
        QTest::touchEvent(&s.window, touchDevice()).press(0, QPoint(100, 60), &s.window);
        QTest::touchEvent(&s.window, touchDevice()).move(0, QPoint(200, 60), &s.window);
        settle();
        QTest::touchEvent(&s.window, touchDevice()).release(0, QPoint(200, 60), &s.window);
        QCOMPARE(s.finished, 1);
    }

    void aStrokeEndsWhenTheItemLosesTheCapture()
    {
        {
            CanvasRig s;
            QTest::mousePress(&s.window, Qt::LeftButton, Qt::NoModifier, QPoint(100, 60));
            QTest::mouseMove(&s.window, QPoint(200, 60));
            QVERIFY(s.engine.isStroking());
            s.item->setVisible(false); // o item some no meio do traço
            QVERIFY(!s.engine.isStroking());
            QCOMPARE(s.finished, 1);
            QTest::mouseRelease(&s.window, Qt::LeftButton, Qt::NoModifier, QPoint(300, 60)); // não pode reabrir nada
            QCOMPARE(s.finished, 1);
        }
        {
            CanvasRig s;
            QTest::mousePress(&s.window, Qt::LeftButton, Qt::NoModifier, QPoint(100, 60));
            QTest::mouseMove(&s.window, QPoint(200, 60));
            s.item->setDrawingEnabled(false);
            QVERIFY(!s.engine.isStroking());
            QCOMPARE(s.finished, 1);
        }
        {
            CanvasRig s;
            QTest::mousePress(&s.window, Qt::LeftButton, Qt::NoModifier, QPoint(100, 60));
            QTest::mouseMove(&s.window, QPoint(200, 60));
            s.item->setEnabled(false);
            QVERIFY(!s.engine.isStroking());
            QCOMPARE(s.finished, 1);
        }
    }

    void aStrokeEndsWhenTheWindowLosesFocus()
    {
        CanvasRig s;
        s.window.requestActivate();
        QTest::qWait(50);
        if (!s.window.isActive())
            QSKIP("esta plataforma não ativa janelas; a perda de foco não pode ser simulada aqui");
        QTest::mousePress(&s.window, Qt::LeftButton, Qt::NoModifier, QPoint(100, 60));
        QTest::mouseMove(&s.window, QPoint(200, 60));
        QVERIFY(s.engine.isStroking());

        QQuickWindow other;
        other.resize(100, 100);
        other.show();
        other.requestActivate();
        QTRY_VERIFY_WITH_TIMEOUT(!s.window.isActive(), 1000);
        QVERIFY(!s.engine.isStroking());
        QCOMPARE(s.finished, 1);
    }

    void lockedHiddenAndPlaybackStatesIgnoreInput()
    {
        CanvasRig s;
        const LayerId layer = s.doc.currentLayerId();
        Layer p = *s.doc.layerById(layer);

        p.locked = true;
        s.doc.updateLayer(layer, p);
        s.mouseStroke({100, 60}, {300, 60});
        QCOMPARE(s.finished, 0);
        QVERIFY(!s.engine.isStroking());

        p.locked = false;
        p.visible = false;
        s.doc.updateLayer(layer, p);
        s.mouseStroke({100, 60}, {300, 60});
        QCOMPARE(s.finished, 0);

        p.visible = true;
        s.doc.updateLayer(layer, p);
        s.engine.setInputEnabled(false); // ex.: reprodução em andamento
        s.mouseStroke({100, 60}, {300, 60});
        QCOMPARE(s.finished, 0);
        s.engine.setInputEnabled(true);
        s.mouseStroke({100, 60}, {300, 60});
        QCOMPARE(s.finished, 1);

        s.item->setDrawingEnabled(false); // o item também recusa
        s.mouseStroke({100, 100}, {300, 100});
        QCOMPARE(s.finished, 1);
    }

    void aSecondPointerCannotHijackAnActiveStroke()
    {
        CanvasRig s;
        QTest::mousePress(&s.window, Qt::LeftButton, Qt::NoModifier, QPoint(100, 60));
        QTest::mouseMove(&s.window, QPoint(150, 60));
        QTest::touchEvent(&s.window, touchDevice()).press(0, QPoint(300, 150), &s.window); // dedo com o mouse ativo
        QTest::touchEvent(&s.window, touchDevice()).release(0, QPoint(300, 150), &s.window);
        QTest::mouseMove(&s.window, QPoint(200, 60));
        QTest::mouseRelease(&s.window, Qt::LeftButton, Qt::NoModifier, QPoint(200, 60));
        QCOMPARE(s.finished, 1);
        QCOMPARE(s.strokeCount(), 1);
        for (const StrokePoint& p : s.cel()->strokes().first().points)
            QVERIFY(p.y < 40.f);
    }

    void itemWithoutARendererIsHarmless()
    {
        QQuickWindow window;
        std::unique_ptr<DrawingCanvasItem> owner{new DrawingCanvasItem}; // dono explícito (setParentItem não é posse)
        DrawingCanvasItem* item = owner.get();
        item->setParentItem(window.contentItem());
        item->setSize(QSizeF(100, 100));
        window.resize(100, 100);
        window.show();
        static_cast<void>(QTest::qWaitForWindowExposed(&window));
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50)); // não pode quebrar
        QCOMPARE(item->canvasWidth(), 0);
        QTRY_VERIFY(window.grabWindow().pixelColor(50, 50) == paperColor());
    }

    // ------------------------------------------------------------------------------------------ Stage e Backstage
    void drawingAndDisplayUseTheSameCoordinatesForAnyZoomAndPan()
    {
        CanvasRig s;
        s.useBackstage(1.0);
        s.engine.setColor(Qt::red);
        s.engine.setWidth(12);
        StageViewport* vp = s.viewport();
        struct V { double zoom; QPointF center; };
        const V views[] = {{2.0, {100, 50}}, {1.0, {100, 50}}, {0.5, {100, 50}}, {3.0, {40, 20}}, {1.0, {-60, -30}}, {0.7, {250, 120}}};
        for (const V& v : views) {
            vp->setView(v.zoom, v.center);
            const QPoint a(120, 70), b(300, 150); // pontos da JANELA
            const QPointF expectA = vp->view().toStage(a), expectB = vp->view().toStage(b);
            QVERIFY((s.item->toCanvas(a) - expectA).manhattanLength() < 1e-9);
            QVERIFY((s.item->toItem(expectA) - QPointF(a)).manhattanLength() < 1e-9); // ida e volta
            const int before = s.strokeCount();
            s.mouseStroke(a, b);
            QCOMPARE(s.strokeCount(), before + 1);
            const Stroke& st = s.cel()->strokes().last();
            QVERIFY2(qAbs(st.points.first().x - float(expectA.x())) < 0.01f && qAbs(st.points.first().y - float(expectA.y())) < 0.01f,
                     "o primeiro ponto do traço deve ser o ponto do quadro sob o cursor");
            QVERIFY(qAbs(st.points.last().x - float(expectB.x())) < 0.01f && qAbs(st.points.last().y - float(expectB.y())) < 0.01f);
            // e o que é mostrado aparece exatamente onde o cursor estava (inclusive no Backstage, sob o véu)
            QTRY_VERIFY(s.grab().pixelColor(a).red() > s.grab().pixelColor(a).green() + 40);
        }
    }

    void theViewShowsStagePaperFrameAndBackstage()
    {
        CanvasRig s;
        s.useBackstage(1.0);
        s.viewport()->setView(1.0, QPointF(100, 50)); // Stage 200x100 no centro da janela 400x200: x 100..300, y 50..150
        QTRY_COMPARE(s.grab().pixelColor(200, 100), paperColor()); // dentro do Stage: o papel
        const QColor backstage = s.grab().pixelColor(30, 30);       // fora do Stage, dentro da área de trabalho
        QVERIFY(backstage != paperColor());
        QVERIFY(backstage.red() > backstage.blue());                 // creme (o véu), não o papel azulado
        // V.3 redesign: a moldura de madeira fica TODA do lado de fora do quadro (o Stage mostra exatamente o que é exportado)
        const QColor frame = s.grab().pixelColor(94, 100);           // ~6 px à esquerda do Stage: madeira da moldura
        QVERIFY2(frame.red() > frame.blue() + 40 && frame.red() < 250, "a moldura de madeira deve marcar o limite do Stage");
        for (const QPoint inside : {QPoint(100, 100), QPoint(299, 100), QPoint(200, 50), QPoint(200, 149), QPoint(100, 50), QPoint(299, 149)})
            QVERIFY2(s.grab().pixelColor(inside) == paperColor(), "a moldura e a sombra nunca cobrem pixels do Stage (nem na borda)");
    }

    void wheelZoomsAroundTheCursorKeepingThePointFixed()
    {
        CanvasRig s;
        const QPointF cursor(120, 70);
        const QPointF anchor = s.item->toCanvas(cursor);
        const double zoom0 = s.viewport()->zoom();
        QWheelEvent in(cursor, s.window.mapToGlobal(cursor), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(&s.window, &in);
        QVERIFY(s.viewport()->zoom() > zoom0 && !s.viewport()->autoFit());
        QVERIFY((s.item->toCanvas(cursor) - anchor).manhattanLength() < 1e-6);
        QWheelEvent out(cursor, s.window.mapToGlobal(cursor), QPoint(), QPoint(0, -240), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(&s.window, &out);
        QVERIFY(s.viewport()->zoom() < zoom0);
        QVERIFY((s.item->toCanvas(cursor) - anchor).manhattanLength() < 1e-6);
        QCOMPARE(s.finished, 0); // a roda nunca desenha
    }

    void middleButtonAndHandModePanTheViewWithoutDrawing()
    {
        CanvasRig s;
        s.useBackstage(1.0);
        s.viewport()->setView(1.0, QPointF(100, 50));
        const QPointF stagePoint = s.item->toCanvas(QPointF(200, 100));
        QTest::mousePress(&s.window, Qt::MiddleButton, Qt::NoModifier, QPoint(200, 100));
        QTest::mouseMove(&s.window, QPoint(230, 90));
        QTest::mouseMove(&s.window, QPoint(260, 80));
        QTest::mouseRelease(&s.window, Qt::MiddleButton, Qt::NoModifier, QPoint(260, 80));
        QVERIFY((s.item->toItem(stagePoint) - QPointF(260, 80)).manhattanLength() < 1e-6); // o conteúdo acompanhou o ponteiro
        QCOMPARE(s.finished, 0);
        QVERIFY(!s.engine.isStroking());

        s.viewport()->setMode(StageViewport::Pan); // ferramenta "mão": o botão esquerdo também arrasta a vista
        const QPointF p2 = s.item->toCanvas(QPointF(150, 100));
        s.mouseStroke(QPoint(150, 100), QPoint(120, 130));
        QVERIFY((s.item->toItem(p2) - QPointF(120, 130)).manhattanLength() < 1e-6);
        QCOMPARE(s.finished, 0);
        const QPointF p3 = s.item->toCanvas(QPointF(100, 100)); // um dedo no modo mão também arrasta
        QTest::touchEvent(&s.window, touchDevice()).press(0, QPoint(100, 100), &s.window);
        QTest::touchEvent(&s.window, touchDevice()).move(0, QPoint(140, 90), &s.window);
        settle();
        QTest::touchEvent(&s.window, touchDevice()).release(0, QPoint(140, 90), &s.window);
        QVERIFY((s.item->toItem(p3) - QPointF(140, 90)).manhattanLength() < 1e-6);
        QCOMPARE(s.finished, 0);
    }

    void moveModeDragsTheDrawingAndCommitsOnReleaseWithoutTouchingTheDocument()
    {
        CanvasRig s;
        const int layerIndex = s.doc.currentLayerIndex();
        s.mouseStroke({100, 60}, {300, 60});
        const CelPtr original = s.cel();
        QCOMPARE(s.finished, 1);
        s.viewport()->setMode(StageViewport::Move);
        QSignalSpy committed(s.viewport(), &StageViewport::moveCommitted);
        QTest::mousePress(&s.window, Qt::LeftButton, Qt::NoModifier, QPoint(100, 100));
        QTest::mouseMove(&s.window, QPoint(130, 110));
        QTest::mouseMove(&s.window, QPoint(160, 120)); // 60 x 20 pixels da janela = 30 x 10 do quadro (zoom 2)
        QVERIFY(s.viewport()->isMoving());
        QCOMPARE(s.viewport()->movePreview(), QPoint(30, 10));
        QCOMPARE(s.cel().get(), original.get()); // durante o arrasto nada muda no documento
        QCOMPARE(committed.count(), 0);
        QTest::mouseRelease(&s.window, Qt::LeftButton, Qt::NoModifier, QPoint(160, 120));
        QCOMPARE(committed.count(), 1);
        QCOMPARE(committed.first().first().toPoint(), QPoint(30, 10));
        QVERIFY(!s.viewport()->isMoving());
        QCOMPARE(s.cel().get(), original.get()); // quem grava a mudança é o controlador (comando no histórico)
        QCOMPARE(s.finished, 1);                  // e o modo mover nunca cria traços
        // uma célula vazia não tem o que mover; camada bloqueada também não
        s.doc.setCurrentLayerIndex(layerIndex == 0 ? 1 : 0);
        s.mouseStroke({100, 100}, {160, 120});
        QCOMPARE(committed.count(), 1);
        s.doc.setCurrentLayerIndex(layerIndex);
        Layer locked = s.doc.layerAt(layerIndex);
        locked.locked = true;
        s.doc.updateLayer(locked.id, locked);
        s.mouseStroke({100, 100}, {160, 120});
        QCOMPARE(committed.count(), 1);
    }

    void movingIsLimitedByTheWorkspaceAndCancelsWhenASecondFingerArrives()
    {
        CanvasRig s;
        s.useBackstage(1.0); // área de trabalho -200..399 x -100..199
        s.mouseStroke({100, 60}, {300, 60});
        const QRect bounds = s.cel()->bounds();
        s.viewport()->setView(0.5, QPointF(100, 50)); // 400x200 px mostram 800x400 do quadro
        s.viewport()->setMode(StageViewport::Move);
        QSignalSpy committed(s.viewport(), &StageViewport::moveCommitted);
        s.mouseStroke(QPoint(10, 100), QPoint(390, 100)); // arrasto enorme para a direita
        QCOMPARE(committed.count(), 1);
        const QPoint raw(qRound((390 - 10) / 0.5), 0);
        const QPoint expected = WorkspaceLimits::clampMove(bounds, s.engine.workspaceRect(), raw);
        QCOMPARE(committed.first().first().toPoint(), expected);
        QVERIFY(expected.x() < raw.x()); // foi limitado
        QVERIFY(s.engine.workspaceRect().adjusted(0, 0, 1, 1).contains(bounds.translated(expected)));
        // segundo dedo no meio do arrasto: cancela (nada é confirmado)
        QTest::touchEvent(&s.window, touchDevice()).press(0, QPoint(100, 100), &s.window);
        QTest::touchEvent(&s.window, touchDevice()).move(0, QPoint(150, 100), &s.window);
        settle();
        QVERIFY(s.viewport()->isMoving());
        QTest::touchEvent(&s.window, touchDevice()).move(0, QPoint(150, 100), &s.window).press(1, QPoint(300, 100), &s.window);
        QVERIFY(!s.viewport()->isMoving());
        QTest::touchEvent(&s.window, touchDevice()).release(0, QPoint(150, 100), &s.window).release(1, QPoint(300, 100), &s.window);
        QCOMPARE(committed.count(), 1);
    }

    void drawingInTheBackstageThroughTheViewportIsPreservedAndNotInTheStage()
    {
        CanvasRig s;
        s.useBackstage(1.0);
        s.viewport()->setView(0.5, QPointF(100, 50));
        const QRectF stageRect = s.viewport()->view().stageRectInViewport();
        QVERIFY(stageRect.width() < 200 && stageRect.left() > 100); // com zoom 50% sobra muito Backstage ao redor
        s.mouseStroke(QPoint(20, 20), QPoint(90, 40)); // inteiramente à esquerda e acima do Stage
        QCOMPARE(s.strokeCount(), 1);
        const Stroke& st = s.cel()->strokes().first();
        QVERIFY(st.points.first().x < 0 && st.points.first().y < 0);
        QVERIFY(st.points.last().x < 0);
        const QImage stage = s.renderer.composeFrame(s.doc.currentFrameId(), false);
        for (int y = 0; y < stage.height(); ++y)
            for (int x = 0; x < stage.width(); ++x)
                QCOMPARE(qAlpha(stage.pixel(x, y)), 0); // nada da parte de fora vaza para a imagem do Stage
    }

    void navigationKeepsWorkingWhileDrawingIsDisabled()
    {
        CanvasRig s;
        s.item->setDrawingEnabled(false); // p.ex. durante a reprodução
        const double zoom0 = s.viewport()->zoom();
        QWheelEvent in(QPointF(200, 100), s.window.mapToGlobal(QPointF(200, 100)), QPoint(), QPoint(0, 120), Qt::NoButton,
                       Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(&s.window, &in);
        QVERIFY(s.viewport()->zoom() > zoom0);
        s.mouseStroke(QPoint(100, 60), QPoint(300, 60)); // modo desenho: ignorado
        QCOMPARE(s.finished, 0);
        s.viewport()->setMode(StageViewport::Pan);
        const QPointF p = s.item->toCanvas(QPointF(200, 100));
        s.mouseStroke(QPoint(200, 100), QPoint(230, 110));
        QVERIFY((s.item->toItem(p) - QPointF(230, 110)).manhattanLength() < 1e-6);
        s.viewport()->setMode(StageViewport::Move);
        QSignalSpy committed(s.viewport(), &StageViewport::moveCommitted);
        s.mouseStroke(QPoint(100, 60), QPoint(150, 60));
        QCOMPARE(committed.count(), 0); // mover também fica bloqueado
    }

    void aStylusDrawsPansAndMovesAccordingToTheMode()
    {
        CanvasRig s;
        const QPointingDevice pen(QStringLiteral("pen2"), 21, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                                  QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 1);
        const auto send = [&](QEvent::Type type, QPointF pos, qreal pressure) {
            QTabletEvent ev(type, &pen, pos, pos, pressure, 0.f, 0.f, 0.f, 0.0, 0.f, Qt::NoModifier, Qt::LeftButton,
                            type == QEvent::TabletRelease ? Qt::NoButton : Qt::LeftButton);
            QCoreApplication::sendEvent(&s.window, &ev);
        };
        send(QEvent::TabletPress, {100, 60}, 0.8);
        send(QEvent::TabletMove, {300, 60}, 0.8);
        send(QEvent::TabletRelease, {300, 60}, 0.0);
        QCOMPARE(s.finished, 1);

        s.viewport()->setMode(StageViewport::Pan);
        const QPointF p = s.item->toCanvas(QPointF(150, 100));
        send(QEvent::TabletPress, {150, 100}, 0.8);
        send(QEvent::TabletMove, {190, 120}, 0.8);
        send(QEvent::TabletRelease, {190, 120}, 0.0);
        QVERIFY((s.item->toItem(p) - QPointF(190, 120)).manhattanLength() < 1e-6);
        QCOMPARE(s.finished, 1);

        s.viewport()->setMode(StageViewport::Move);
        QSignalSpy committed(s.viewport(), &StageViewport::moveCommitted);
        send(QEvent::TabletPress, {100, 100}, 0.8);
        send(QEvent::TabletMove, {140, 100}, 0.8);
        send(QEvent::TabletRelease, {140, 100}, 0.0);
        QCOMPARE(committed.count(), 1);
        QCOMPARE(s.finished, 1);
    }

    // Rastros fantasmas (V.3.1). Com o mouse sobre o desenho, cada mudança tem de deixar a tela igual à mesma vista
    // pintada do zero. Antes da correção, o repinte inteiro pedido pela mudança virava parcial (só o contorno do pincel)
    // e o resto da tela ficava com a imagem anterior: zoom, giro, posição, Backstage, tamanho ou quadro de antes.
    void viewChangesUnderTheMouseLeaveNoGhost_data()
    {
        QTest::addColumn<int>("scenario");
        QTest::newRow("zoom pela roda") << 0;
        QTest::newRow("girar a vista (Alt+roda)") << 1;
        QTest::newRow("mover a vista") << 2;
        QTest::newRow("Backstage: mudar a margem") << 3;
        QTest::newRow("redimensionar") << 4;
        QTest::newRow("trocar de quadro") << 5;
        QTest::newRow("desenhar e dar zoom") << 6;
    }

    void viewChangesUnderTheMouseLeaveNoGhost()
    {
        QFETCH(int, scenario);
        CanvasRig s;
        s.mouseStroke(QPoint(150, 60), QPoint(250, 140)); // quadro 1
        QTRY_COMPARE(s.finished, 1);
        QVERIFY(s.doc.setCurrentIndex(1));
        s.mouseStroke(QPoint(120, 150), QPoint(280, 50)); // quadro 2, outro desenho
        QTRY_COMPARE(s.finished, 2);
        if (scenario == 3) { // o Backstage só aparece com a vista afastada: afasta antes, com o mouse fora do desenho
            QTest::mouseMove(&s.window, QPoint(-40, -40));
            s.useBackstage(1.0);
            s.viewport()->zoomAt(0.45, QPointF(200, 100));
            settle();
        }
        const QPoint mouse(230, 90);
        QTest::mouseMove(&s.window, mouse); // o contorno do pincel aparece sob o cursor
        QCOMPARE(ghostPixels(s), 0);
        const double margins[] = {0.5, 0.0, 1.0, 0.5, 0.0, 1.0};
        for (int step = 0; step < 6; ++step) {
            switch (scenario) {
            case 0: wheelAt(s.window, mouse, step < 3 ? 120 : -120); break;
            case 1: wheelAt(s.window, mouse, step < 3 ? 120 : -120, Qt::AltModifier); break;
            case 2: s.viewport()->panBy(step % 2 ? QPointF(-14, 6) : QPointF(9, -11)); break;
            case 3: s.useBackstage(margins[step]); break;
            case 4: {
                const QSize size = step % 2 ? QSize(400, 200) : QSize(352, 176);
                s.window.resize(size);
                s.item->setSize(size);
                break;
            }
            case 5: QVERIFY(s.doc.setCurrentIndex(step % 2)); break;
            case 6: // traço e zoom no mesmo quadro (sem esperar a tela entre os dois)
                s.mouseStroke(QPoint(90 + 20 * step, 40), QPoint(110 + 20 * step, 160));
                wheelAt(s.window, mouse, step < 3 ? 120 : -120);
                break;
            }
            const int leftovers = ghostPixels(s);
            QVERIFY2(leftovers == 0, qPrintable(QStringLiteral("passo %1: %2 pixels sobrando de antes").arg(step).arg(leftovers)));
        }
    }
};

QTEST_MAIN(TstCanvas)
#include "tst_canvas.moc"
