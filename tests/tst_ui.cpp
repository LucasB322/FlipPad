// Testes da INTERFACE QML completa (offscreen, Qt Quick em modo software): carrega o Main.qml de
// verdade, confere avisos do QML e a geometria, e opera a interface com eventos reais de mouse/teclado.
#include <algorithm>
#include <utility>
#include <QDir>
#include <QStyleHints>
#include <QQmlApplicationEngine>
#include <functional>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QWheelEvent>
#include <QElapsedTimer>
#include <QPainter>
#include <QtTest>
#if FLIPPAD_TEST_QPA
#include <qpa/qwindowsysteminterface.h>
#endif

#include "brand/SplashScenes.h"
#include "app/AudioController.h"
#include "app/AudioLibrary.h"
#include "app/MediaLayerController.h"
#include "app/BrushController.h"
#include "app/FontLibrary.h"
#include "app/ImportController.h"
#include "app/TextController.h"
#include "app/SliderControl.h"
#include "app/TimelineController.h"
#include "app/SelectionController.h"
#include "app/GesturePreferences.h"
#include "app/Keymap.h"
#include "stage/CanvasGestures.h"
#include <QNativeGestureEvent>
#include <cmath>
#include "app/AppShell.h"
#include "app/StartupLog.h"
#include "app/WorkspaceLayout.h"
#include "app/EditorController.h"
#include "library/ProjectLibrary.h"
#include "export/FrameExporter.h"
#include "app/ExportController.h"
#include "app/StageController.h"
#include "app/UiPreferences.h"
#include "app/QmlTypes.h"
#include "drawing/Paper.h"
#include "rendering/DrawingCanvasItem.h"
#include "rendering/ThumbnailItem.h"

// π sem M_PI (não existe no MSVC) e sem <numbers> (o moc do Qt 6.4 não consegue ler esse cabeçalho)
constexpr double kPi = 3.14159265358979323846;
constexpr int kSplashStyles = flippad::brand::kSplashStyleCount; // as aberturas de papel (dez/2026)

using namespace flippad;

namespace {

QStringList g_messages;
void collectMessages(QtMsgType type, const QMessageLogContext&, const QString& message)
{
    // a máquina de testes não tem servidor de som: o Qt Multimedia avisa uma vez ao procurar dispositivos (não é do FlipPad)
    if (message.startsWith(QLatin1String("PulseAudioService:")))
        return;
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg)
        g_messages << message;
}

// Todos os itens visuais descendentes (os delegates das listas só existem na árvore visual).
void collectVisualItems(QQuickItem* root, QList<QQuickItem*>* out)
{
    for (QQuickItem* child : root->childItems()) {
        out->append(child);
        collectVisualItems(child, out);
    }
}

// QTest não tem keyClicks para QWindow: digita caractere a caractere.
void typeText(QWindow* window, const QString& text)
{
    for (const QChar c : text) {
        if (c == QLatin1Char(' '))
            QTest::keyClick(window, Qt::Key_Space);
        else
            QTest::keyClick(window, c.toLatin1());
    }
}

// A biblioteca de sons é a mesma para todos os testes desta execução: os sons iniciais são sintetizados uma vez só.
QString sharedSoundsRoot()
{
    static QTemporaryDir dir;
    return dir.filePath(QStringLiteral("Sons"));
}

struct UiRig {
    QTemporaryDir dir;
    EditorController controller{AnimationSettings{}, 3}; // 960x540 @ 12 fps, 3 quadros, 4 camadas
    StageController stage{&controller, dir.filePath(QStringLiteral("interface.ini"))}; // preferências isoladas por teste
    ExportController exporter{&controller};
    BrushController brushes{&controller, &stage, dir.filePath(QStringLiteral("pinceis"))}; // biblioteca isolada por teste
    TimelineController timeline{&controller, dir.filePath(QStringLiteral("timeline.ini"))};
    SelectionController selection{&controller, &stage};
    GesturePreferences gestures{stage.viewport(), dir.filePath(QStringLiteral("interface.ini"))};
    Keymap keymap{dir.filePath(QStringLiteral("interface.ini"))};
    FontLibrary fonts{dir.filePath(QStringLiteral("Fontes"))};
    TextController textTool{&controller, &stage, &fonts};
    AudioController audioTrack{&controller};
    AudioLibrary sounds{sharedSoundsRoot(), &audioTrack}; // Mega Update: Albums (os sons iniciais, gerados uma vez)
    ImportController importer{&controller, &stage, &selection, &textTool, &audioTrack};
    MediaLayerController mediaLayer{&controller};
    bool linkedMedia = [this] { mediaLayer.setAudio(&audioTrack); return true; }();
    ProjectLibrary library{dir.filePath(QStringLiteral("projetos"))}; // V.3: o Teatro
    AppShell shell{&controller, &library, dir.filePath(QStringLiteral("interface.ini"))};
    WorkspaceLayout workspace{shell.settings(), &stage}; // ateliê de papel (dez/2026): janelas, abas e modos
    QQmlApplicationEngine engine;
    QQuickWindow* window = nullptr;

    explicit UiRig(QSize size = QSize(1180, 720)) { setUp(size, QStringLiteral(FLIPPAD_QML_DIR), {}); }
    // Abertura (dez/2026): outra pasta de QML (uma cópia com defeito) e um passo antes de carregar o Main.qml
    UiRig(QSize size, const QString& qmlDir, const std::function<void(UiRig&)>& beforeLoad) { setUp(size, qmlDir, beforeLoad); }

    void setUp(QSize size, const QString& qmlDir, const std::function<void(UiRig&)>& beforeLoad)
    {
        controller.setProjectsFolder(dir.filePath(QStringLiteral("projetos")));
        engine.rootContext()->setContextProperty(QStringLiteral("shell"), &shell);
        engine.rootContext()->setContextProperty(QStringLiteral("library"), &library);
        engine.rootContext()->setContextProperty(QStringLiteral("editor"), &controller);
        engine.rootContext()->setContextProperty(QStringLiteral("stage"), &stage);
        engine.rootContext()->setContextProperty(QStringLiteral("workspace"), &workspace);
        engine.rootContext()->setContextProperty(QStringLiteral("exporter"), &exporter);
        engine.rootContext()->setContextProperty(QStringLiteral("brushes"), &brushes);
        engine.rootContext()->setContextProperty(QStringLiteral("timeline"), &timeline);
        selection.setTimeline(&timeline);
        engine.rootContext()->setContextProperty(QStringLiteral("selection"), &selection);
        engine.rootContext()->setContextProperty(QStringLiteral("gestures"), &gestures);
        engine.rootContext()->setContextProperty(QStringLiteral("keymap"), &keymap);
        engine.rootContext()->setContextProperty(QStringLiteral("importer"), &importer);
        engine.rootContext()->setContextProperty(QStringLiteral("textTool"), &textTool);
        engine.rootContext()->setContextProperty(QStringLiteral("audioTrack"), &audioTrack);
        engine.rootContext()->setContextProperty(QStringLiteral("soundLibrary"), &sounds);
        engine.rootContext()->setContextProperty(QStringLiteral("mediaLayer"), &mediaLayer);
        exporter.setExportFolder(dir.filePath(QStringLiteral("exportacoes")));
        ExportController::installImageProvider(&engine, &exporter);
        BrushController::installImageProvider(&engine, &brushes);
        if (beforeLoad)
            beforeLoad(*this);
        engine.load(QUrl::fromLocalFile(qmlDir + QStringLiteral("/Main.qml")));
        window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
        if (window) {
            window->resize(size);
            window->show();
            static_cast<void>(QTest::qWaitForWindowExposed(window));
            window->requestActivate(); // as teclas só chegam à janela com foco
            QTest::qWait(80);
        }
    }

    QList<QQuickItem*> visualItems() const
    {
        QList<QQuickItem*> all;
        collectVisualItems(window->contentItem(), &all);
        return all;
    }
    QQuickItem* item(const char* name) const
    {
        for (QQuickItem* it : visualItems()) {
            if (it->objectName() == QLatin1String(name))
                return it;
        }
        return nullptr;
    }
    static QPoint center(QQuickItem* it) { return it->mapToScene(QPointF(it->width() / 2, it->height() / 2)).toPoint(); }
    void clickAt(QPoint p) { QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, p); QTest::qWait(10); }
    // Mega Update: painéis longos rolam; antes de tocar num item, ele é trazido para dentro da área visível da lista
    // Rola os Flickables de dentro para fora até o item aparecer: na vertical (painéis) e na horizontal (faixas que rolam
    // de lado, como as ferramentas no celular), como a pessoa faria com o dedo.
    static void reveal(QQuickItem* it)
    {
        for (QQuickItem* p = it->parentItem(); p; p = p->parentItem()) {
            if (!p->inherits("QQuickFlickable"))
                continue;
            const QRectF r = it->mapRectToItem(p, QRectF(0, 0, it->width(), it->height()));
            bool moved = false;
            if (r.top() < 0 || r.bottom() > p->height()) {
                const double y = p->property("contentY").toDouble();
                const double maxY = std::max(0.0, p->property("contentHeight").toDouble() - p->height());
                if (maxY > 0) {
                    p->setProperty("contentY", std::clamp(y + r.center().y() - p->height() / 2, 0.0, maxY));
                    moved = true;
                }
            }
            if (r.left() < 0 || r.right() > p->width()) {
                const double x = p->property("contentX").toDouble();
                const double maxX = std::max(0.0, p->property("contentWidth").toDouble() - p->width());
                if (maxX > 0) {
                    p->setProperty("contentX", std::clamp(x + r.center().x() - p->width() / 2, 0.0, maxX));
                    moved = true;
                }
            }
            if (moved)
                QTest::qWait(30);
        }
    }
    // O meio do item está mesmo ao alcance do dedo? Dentro da janela e de todo ancestral que recorta (Flickable, clip).
    // Um botão que estoura a largura do painel (fonte mais larga, por exemplo) fica fora daqui: o clique iria parar em
    // outra coisa sem ninguém perceber. Melhor o teste falhar dizendo isso.
    static bool reachable(QQuickItem* it, QString* why)
    {
        const QPointF c = it->mapToScene(QPointF(it->width() / 2, it->height() / 2));
        const QQuickWindow* w = it->window();
        if (!w || c.x() < 0 || c.y() < 0 || c.x() >= w->width() || c.y() >= w->height()) {
            *why = QStringLiteral("o meio (%1, %2) está fora da janela (%3 x %4, conteúdo %5 x %6)")
                       .arg(c.x()).arg(c.y()).arg(w ? w->width() : 0).arg(w ? w->height() : 0)
                       .arg(w ? w->contentItem()->width() : 0).arg(w ? w->contentItem()->height() : 0);
            return false;
        }
        for (QQuickItem* p = it->parentItem(); p; p = p->parentItem()) {
            if (p->clip() && !p->contains(p->mapFromScene(c))) {
                const QRectF pr = p->mapRectToScene(QRectF(0, 0, p->width(), p->height()));
                const QRectF ir = it->mapRectToScene(QRectF(0, 0, it->width(), it->height()));
                *why = QStringLiteral("o meio (%1, %2) está cortado por %3 \"%4\" em [%5,%6 %7x%8] (item em [%9,%10 %11x%12])")
                           .arg(c.x()).arg(c.y()).arg(QString::fromLatin1(p->metaObject()->className()), p->objectName())
                           .arg(pr.x()).arg(pr.y()).arg(pr.width()).arg(pr.height())
                           .arg(ir.x()).arg(ir.y()).arg(ir.width()).arg(ir.height());
                return false;
            }
        }
        return true;
    }
    bool click(const char* name)
    {
        QQuickItem* it = item(name);
        if (!it || !it->isVisible())
            return false;
        {   // o layout se refaz no próximo quadro (seção que acabou de aparecer): mede depois dele
            QSignalSpy swapped(window, &QQuickWindow::frameSwapped);
            window->update();
            swapped.wait(300);
        }
        waitUntilStill(it);
        reveal(it);
        waitUntilStill(it);
        QString why;
        if (!reachable(it, &why)) {
            qWarning("clique em \"%s\" impossível: %s", name, qPrintable(why));
            return false;
        }
        clickAt(center(it));
        return true;
    }
    // Painéis entram com animação: com a máquina ocupada (CI em paralelo), clicar no meio do movimento acerta o vizinho.
    // Espera a posição/tamanho na janela ficarem iguais em duas leituras seguidas (no máximo 1 s).
    static void waitUntilStill(QQuickItem* it)
    {
        QRectF last;
        int still = 0;
        QElapsedTimer t;
        t.start();
        while (still < 2 && t.elapsed() < 1000) {
            const QRectF now = it->mapRectToScene(QRectF(0, 0, it->width(), it->height()));
            still = now == last ? still + 1 : 0;
            last = now;
            QTest::qWait(16);
        }
    }
    // ponto (na janela) do meio da célula do quadro `frame` na linha `row` (0 = camada do topo) da timeline
    QPoint cellPoint(int frame, int row) const
    {
        QQuickItem* cells = item("timelineCells");
        QQuickItem* list = item("timelineList");
        const double rowH = cells->height() / controller.layerCount();
        const double x = timeline.frameX(frame) + timeline.frameWidth(frame) / 2 - list->property("contentX").toDouble();
        return cells->mapToScene(QPointF(x, row * rowH + rowH / 2)).toPoint();
    }
    QPoint rulerPoint(int frame) const
    {
        QQuickItem* ruler = item("timelineRuler");
        QQuickItem* list = item("timelineList");
        const double x = timeline.frameX(frame) + timeline.frameWidth(frame) / 2 - list->property("contentX").toDouble();
        return ruler->mapToScene(QPointF(x, ruler->height() / 2)).toPoint();
    }
    void wheel(QPoint p, int dy, Qt::KeyboardModifiers mods)
    {
        QWheelEvent e(QPointF(p), window->mapToGlobal(QPointF(p)), QPoint(), QPoint(0, dy), Qt::NoButton, mods, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(window, &e);
        QTest::qWait(10);
    }
    void clickWith(QPoint p, Qt::KeyboardModifiers mods)
    {
        QTest::mouseClick(window, Qt::LeftButton, mods, p);
        QTest::qWait(10);
    }
    void dragSlowly(QPoint a, QPoint b, int steps = 10)
    {
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, a);
        for (int i = 1; i <= steps; ++i) {
            QTest::mouseMove(window, a + (b - a) * i / steps);
            QTest::qWait(5);
        }
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, b);
        QTest::qWait(10);
    }
    // espera um quadro inteiro (polish + layout + pintura): listas recém-refeitas já estão no lugar antes do clique
    void settleFrame()
    {
        QSignalSpy swapped(window, &QQuickWindow::frameSwapped);
        window->update();
        QTRY_VERIFY(swapped.count() > 0);
        QTest::qWait(20);
    }
    // dez/2026: painéis desdobram (PaperMotion) e botões levam "carimbo": antes de medir geometria, o mouse sai de cima
    // dos botões e os movimentos de papel terminam (o mais longo leva ~0,32 s)
    // Na versão PaperCraft as Configurações têm categorias e, dentro delas, partes; na anterior, está tudo numa janela só.
    void settingsAt(const char* page, const char* part)
    {
        for (const QByteArray& tab : {QByteArray("settingsTab_") + page, QByteArray("settingsSection_") + part})
            if (visibleItem(tab.constData()))
                click(tab.constData());
    }
    void settleMotion()
    {
        QTest::mouseMove(window, QPoint(1, 1));
        QTest::qWait(420);
        settleFrame();
    }
    // toque com um dedo, pelo caminho do Qt Quick (os "Updated" chegam no próximo quadro: espera entre os passos)
    void fingerStroke(const QList<QPoint>& points)
    {
        static QPointingDevice* touch = QTest::createTouchDevice();
        QTest::touchEvent(window, touch).press(0, points.first(), window);
        QTest::qWait(20);
        for (int i = 1; i < points.size(); ++i) {
            QTest::touchEvent(window, touch).move(0, points.at(i), window);
            QTest::qWait(20);
        }
        QTest::touchEvent(window, touch).release(0, points.last(), window);
        QTest::qWait(20);
    }
    QQuickItem* visibleItem(const char* name) const
    {
        for (QQuickItem* it : visualItems()) {
            if (it->objectName() == QLatin1String(name) && it->isVisible())
                return it;
        }
        return nullptr;
    }
    DrawingCanvasItem* canvas() const { return window->findChild<DrawingCanvasItem*>(); }
    // V.3.1: quantos pixels da área do desenho, na tela, diferem da mesma vista pintada do zero (depois de um quadro de
    // verdade, em que o Qt reenvia o "hover"). Diferença = imagem de um estado anterior que ficou na tela. Até 2 por canal
    // é arredondamento do QPainter (imagem escalada sob outro recorte), não sobra.
    int canvasLeftovers() const
    {
        QTest::qWait(420); // dez/2026: painéis por cima do canvas desdobram (PaperMotion, ~0,32 s): espera assentarem
        QQuickItem* c = item("stageCanvas");
        const QRect area = c->mapRectToScene(c->boundingRect()).toAlignedRect() & QRect(QPoint(), window->size());
        const QImage shown = window->grabWindow().copy(area);
        static_cast<QQuickPaintedItem*>(c)->update(c->boundingRect().toAlignedRect()); // do zero
        const QImage fresh = window->grabWindow().copy(area);
        const auto far = [](QRgb a, QRgb b) {
            return std::abs(qRed(a) - qRed(b)) > 2 || std::abs(qGreen(a) - qGreen(b)) > 2 || std::abs(qBlue(a) - qBlue(b)) > 2;
        };
        int differing = 0;
        for (int y = 0; y < shown.height(); ++y)
            for (int x = 0; x < shown.width(); ++x)
                differing += far(shown.pixel(x, y), fresh.pixel(x, y));
        return differing;
    }
    // ponto da janela que corresponde a um ponto (x, y) do canvas
    QPoint canvasPoint(double x, double y) const
    {
        DrawingCanvasItem* c = canvas();
        return c->mapToScene(c->toItem(QPointF(x, y))).toPoint();
    }
    // Caneta pelo caminho da plataforma: pressiona no primeiro ponto, passa pelos do meio e solta no último.
    void penStroke(const QList<QPointF>& points, const QList<qreal>& pressures = {})
    {
#if !FLIPPAD_TEST_QPA
        Q_UNUSED(points); // quem chama verifica FLIPPAD_TEST_QPA antes
        Q_UNUSED(pressures);
#else
        static QPointingDevice* pen = [] {
            auto* d = new QPointingDevice(QStringLiteral("caneta de teste"), 4242, QInputDevice::DeviceType::Stylus,
                                          QPointingDevice::PointerType::Pen,
                                          QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 1);
            QWindowSystemInterface::registerInputDevice(d);
            return d;
        }();
        static ulong timestamp = 1000;
        const auto send = [&](QPointF pos, Qt::MouseButtons buttons, qreal pressure) {
            QWindowSystemInterface::handleTabletEvent(window, timestamp += 16, pen, pos, window->mapToGlobal(pos), buttons, pressure, 0, 0, 0, 0, 0);
            QWindowSystemInterface::flushWindowSystemEvents();
            QTest::qWait(16);
        };
        for (int i = 0; i < points.size(); ++i)
            send(points.at(i), Qt::LeftButton, pressures.isEmpty() ? 0.7 : pressures.value(i, pressures.last()));
        send(points.last(), Qt::NoButton, 0.0);
#endif
    }
    void drag(QPoint a, QPoint b)
    {
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, a);
        QTest::mouseMove(window, (a + b) / 2);
        QTest::mouseMove(window, b);
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, b);
        QTest::qWait(10);
    }
    CelPtr cel(int frame, int layer) const
    {
        AnimationDocument* d = controller.document();
        return d->cel(d->frameAt(frame).id(), d->layerAt(layer).id);
    }
    // item que mais se aproxima de uma posição vertical (linhas das listas)
    QList<QQuickItem*> sortedByY(const char* name) const
    {
        QList<QQuickItem*> items;
        for (QQuickItem* it : visualItems()) {
            // só os VISÍVEIS: o painel de camadas sobreposto (telas estreitas) existe, mas escondido
            if (it->objectName() == QLatin1String(name) && it->isVisible())
                items.append(it);
        }
        std::sort(items.begin(), items.end(), [](QQuickItem* a, QQuickItem* b) {
            return a->mapToScene(QPointF()).y() < b->mapToScene(QPointF()).y();
        });
        return items;
    }
};

// Itens visíveis que ficam FORA da janela (ignora o que está sob um item que recorta, como as listas).
void collectOverflow(QQuickItem* item, const QRectF& bounds, QStringList* out)
{
    for (QQuickItem* child : item->childItems()) {
        if (!child->isVisible() || child->width() <= 0 || child->height() <= 0 || child->opacity() <= 0.01)
            continue;
        const QRectF r = child->mapRectToScene(QRectF(0, 0, child->width(), child->height()));
        if (r.left() < bounds.left() - 1.5 || r.top() < bounds.top() - 1.5 || r.right() > bounds.right() + 1.5 ||
            r.bottom() > bounds.bottom() + 1.5) {
            out->append(QStringLiteral("%1 \"%2\" (%3,%4 %5x%6)")
                            .arg(QString::fromLatin1(child->metaObject()->className()), child->objectName())
                            .arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()));
        }
        if (!child->clip())
            collectOverflow(child, bounds, out);
    }
}

} // namespace

QString workspaceMode(const UiRig& rig) { return rig.workspace.mode(); }

class TstUi : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { registerQmlTypes(); }

    void loadsInEverySizeWithoutQmlWarningsAndWithinTheWindow_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("minimo 360x640") << QSize(360, 640);
        QTest::newRow("celular 420x820") << QSize(420, 820);
        QTest::newRow("tablet 800x600") << QSize(800, 600);
        QTest::newRow("desktop 1180x720") << QSize(1180, 720);
        QTest::newRow("grande 1600x900") << QSize(1600, 900);
    }

    void loadsInEverySizeWithoutQmlWarningsAndWithinTheWindow()
    {
        QFETCH(QSize, size);
        g_messages.clear();
        const QtMessageHandler previous = qInstallMessageHandler(collectMessages);
        {
            UiRig rig(size);
            QVERIFY(rig.window);
            rig.click("layersButton"); // abre/fecha o painel de camadas: os dois estados precisam ser válidos
            QTest::qWait(60);
            rig.click("layersButton");
            QTest::qWait(60);

            const QImage shot = rig.window->grabWindow();
            QVERIFY(!shot.isNull());
            QCOMPARE(shot.size(), size);

            QStringList overflow;
            collectOverflow(rig.window->contentItem(), QRectF(QPointF(0, 0), QSizeF(size)), &overflow);
            QVERIFY2(overflow.isEmpty(), qPrintable("itens fora da janela:\n" + overflow.join('\n')));
        }
        qInstallMessageHandler(previous);
        QVERIFY2(g_messages.isEmpty(), qPrintable("avisos do QML:\n" + g_messages.join('\n')));
    }

    void drawingWithTheMouseOnTheRealCanvasLandsOnTheSelectedLayer()
    {
        UiRig rig;
        rig.controller.setBrushColor(QColor(Qt::red));
        rig.controller.setBrushWidth(20);
        rig.drag(rig.canvasPoint(200, 270), rig.canvasPoint(700, 270));
        QVERIFY(rig.cel(0, 2));
        QCOMPARE(rig.cel(0, 2)->strokeCount(), 1);
        for (int f = 0; f < 3; ++f)
            for (int l = 0; l < 4; ++l)
                QCOMPARE(bool(rig.cel(f, l)), f == 0 && l == 2);

        QTRY_COMPARE(rig.window->grabWindow().pixelColor(rig.canvasPoint(450, 270)), QColor(Qt::red));
        QCOMPARE(rig.window->grabWindow().pixelColor(rig.canvasPoint(450, 100)), paperColor());

        // a miniatura do quadro 1 na linha do tempo mostra o desenho de verdade
        QQuickItem* timeline = rig.item("timelineList");
        QVERIFY(timeline);
        QList<QQuickItem*> timelineItems;
        collectVisualItems(timeline, &timelineItems);
        QList<ThumbnailItem*> thumbs; // fase 4: uma miniatura por CAMADA em cada quadro; a da camada desenhada
        for (QQuickItem* it : std::as_const(timelineItems)) {
            if (auto* t = qobject_cast<ThumbnailItem*>(it); t && t->isVisible() && qulonglong(t->layerId()) == rig.controller.currentLayerId())
                thumbs.append(t);
        }
        QVERIFY(!thumbs.isEmpty());
        ThumbnailItem* first = *std::min_element(thumbs.begin(), thumbs.end(), [](ThumbnailItem* a, ThumbnailItem* b) {
            return a->mapToScene(QPointF()).x() < b->mapToScene(QPointF()).x();
        });
        QTRY_VERIFY([&] {
            const QImage shot = rig.window->grabWindow();
            const QPointF o = first->mapToScene(QPointF());
            for (int y = 0; y < first->height(); ++y)
                for (int x = 0; x < first->width(); ++x)
                    if (shot.pixelColor(int(o.x()) + x, int(o.y()) + y).red() > 200 &&
                        shot.pixelColor(int(o.x()) + x, int(o.y()) + y).green() < 80)
                        return true;
            return false;
        }());
    }

    void toolbarAndTimelineButtonsDriveTheController()
    {
        UiRig rig;
        QQuickItem* timeline = rig.item("timelineList");
        QVERIFY(timeline);
        QCOMPARE(timeline->property("count").toInt(), 3);

        QVERIFY(rig.click("addFrameButton"));
        QCOMPARE(rig.controller.frameCount(), 4);
        QCOMPARE(timeline->property("count").toInt(), 4); // o modelo chegou ao QML
        QVERIFY(rig.click("duplicateFrameButton"));
        QCOMPARE(rig.controller.frameCount(), 5);
        QVERIFY(rig.click("moveFrameLeftButton"));
        QVERIFY(rig.click("deleteFrameButton"));
        QCOMPARE(rig.controller.frameCount(), 4);
        QCOMPARE(timeline->property("count").toInt(), 4);

        QVERIFY(rig.click("undoButton")); // desfaz a exclusão
        QCOMPARE(rig.controller.frameCount(), 5);
        QVERIFY(rig.click("redoButton"));
        QCOMPARE(rig.controller.frameCount(), 4);

        QVERIFY(rig.click("eraserButton"));
        QVERIFY(rig.controller.isEraser());
        QVERIFY(rig.click("brushButton"));
        QVERIFY(!rig.controller.isEraser());

        const int fps = rig.controller.fps();
        QVERIFY(rig.click("fpsPlusButton"));
        QCOMPARE(rig.controller.fps(), fps + 1);
        QVERIFY(rig.click("fpsMinusButton"));
        QCOMPARE(rig.controller.fps(), fps);

        QVERIFY(rig.click("gridButton"));
        QVERIFY(rig.controller.gridVisible());
        QVERIFY(rig.click("onionButton"));
        QVERIFY(rig.controller.onionSkin());

        rig.controller.selectFrame(1);
        QVERIFY(rig.click("previousFrameButton"));
        QCOMPARE(rig.controller.currentIndex(), 0);
        QVERIFY(rig.click("nextFrameButton"));
        QCOMPARE(rig.controller.currentIndex(), 1);
        QVERIFY(rig.click("rewindButton"));
        QCOMPARE(rig.controller.currentIndex(), 0);

        // tocar e pausar; durante a reprodução o desenho é ignorado
        QVERIFY(rig.click("playButton"));
        QVERIFY(rig.controller.isPlaying());
        rig.drag(rig.canvasPoint(200, 270), rig.canvasPoint(700, 270));
        QCOMPARE(rig.controller.undoStack()->count(), 4); // só as operações de quadro; nenhum traço
        QVERIFY(rig.click("playButton"));
        QVERIFY(!rig.controller.isPlaying());
        rig.drag(rig.canvasPoint(200, 270), rig.canvasPoint(700, 270));
        QCOMPARE(rig.controller.undoStack()->count(), 5);
        QVERIFY(rig.click("clearButton")); // limpa a camada atual
        QVERIFY(rig.controller.currentCelEmpty());
    }

    void layerPanelButtonsAndRowsDriveTheController()
    {
        UiRig rig;
        QQuickItem* list = rig.item("layerList");
        QVERIFY(list);
        QCOMPARE(list->property("count").toInt(), 4);

        QVERIFY(rig.click("addLayerButton"));
        QCOMPARE(rig.controller.layerCount(), 5);
        QCOMPARE(list->property("count").toInt(), 5);
        QVERIFY(rig.click("deleteLayerButton"));
        QCOMPARE(rig.controller.layerCount(), 4);
        QCOMPARE(list->property("count").toInt(), 4);

        const LayerId top = rig.controller.document()->layerAt(3).id;
        const LayerId bottom = rig.controller.document()->layerAt(0).id;
        QTRY_COMPARE(rig.sortedByY("layerVisibleButton").size(), 4);
        QTest::qWait(500); // as linhas "quicam" ao entrar/sair: espera assentar antes de clicar

        // olho da linha de CIMA (Efeitos): oculta a camada
        rig.clickAt(UiRig::center(rig.sortedByY("layerVisibleButton").first()));
        QVERIFY(!rig.controller.document()->layerById(top)->visible);
        rig.clickAt(UiRig::center(rig.sortedByY("layerVisibleButton").first()));
        QVERIFY(rig.controller.document()->layerById(top)->visible);

        // cadeado da linha de baixo (Fundo): bloqueia
        rig.clickAt(UiRig::center(rig.sortedByY("layerLockButton").last()));
        QVERIFY(rig.controller.document()->layerById(bottom)->locked);

        // clicar na linha de baixo seleciona a camada (o id da linha chega ao C++ pelo QML)
        QCOMPARE(rig.controller.currentLayerId(), qulonglong(rig.controller.document()->layerAt(2).id));
        const QPoint nameArea = UiRig::center(rig.sortedByY("layerLockButton").last()) - QPoint(56, 0);
        rig.clickAt(nameArea);
        QCOMPARE(rig.controller.currentLayerId(), qulonglong(bottom));
        QVERIFY(rig.controller.drawBlockReason() == QStringLiteral("locked"));
        QVERIFY(rig.item("blockHint") && rig.item("blockHint")->isVisible());
        rig.drag(rig.canvasPoint(200, 270), rig.canvasPoint(700, 270)); // bloqueada: nada acontece
        QVERIFY(!rig.cel(0, 0));

        rig.clickAt(UiRig::center(rig.sortedByY("layerLockButton").last())); // desbloqueia
        QVERIFY(!rig.item("blockHint")->isVisible());
        rig.drag(rig.canvasPoint(200, 270), rig.canvasPoint(700, 270));
        QVERIFY(rig.cel(0, 0));
        QVERIFY(!rig.cel(0, 2));

        // subir a camada selecionada
        QVERIFY(rig.click("moveLayerUpButton"));
        QCOMPARE(rig.controller.document()->indexOfLayer(bottom), 1);
        QVERIFY(rig.click("moveLayerDownButton"));
        QCOMPARE(rig.controller.document()->indexOfLayer(bottom), 0);
    }

    void draggingTheOpacitySliderIsOneUndoStep()
    {
        UiRig rig;
        QQuickItem* slider = rig.item("opacitySlider");
        QVERIFY(slider);
        const LayerId layer = rig.controller.document()->currentLayerId();
        const int before = rig.controller.undoStack()->count();
        const QPointF o = slider->mapToScene(QPointF());
        const int y = int(o.y() + slider->height() / 2);
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, QPoint(int(o.x() + slider->width() - 12), y));
        QTest::mouseMove(rig.window, QPoint(int(o.x() + slider->width() * 0.6), y));
        QTest::mouseMove(rig.window, QPoint(int(o.x() + slider->width() * 0.3), y));
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, QPoint(int(o.x() + slider->width() * 0.3), y));
        const double v = rig.controller.document()->layerById(layer)->opacity;
        QVERIFY2(v > 0.15 && v < 0.4, qPrintable(QString::number(v)));
        QCOMPARE(rig.controller.undoStack()->count(), before + 1); // o arraste inteiro é um único passo
        rig.controller.undo();
        QCOMPARE(rig.controller.document()->layerById(layer)->opacity, 1.0);
    }

    void renamingALayerByDoubleClickAndTyping()
    {
        UiRig rig;
        QTRY_COMPARE(rig.sortedByY("layerLockButton").size(), 4);
        QTest::qWait(500);
        const LayerId top = rig.controller.document()->layerAt(3).id;
        const QPoint nameArea = UiRig::center(rig.sortedByY("layerLockButton").first()) - QPoint(56, 0);
        QTest::mouseDClick(rig.window, Qt::LeftButton, Qt::NoModifier, nameArea);
        QTest::qWait(60);
        typeText(rig.window, QStringLiteral("Neve"));
        QTest::keyClick(rig.window, Qt::Key_Return);
        QTest::qWait(30);
        QCOMPARE(rig.controller.document()->layerById(top)->name, QStringLiteral("Neve"));
        QVERIFY(rig.controller.canUndo());
        QCOMPARE(rig.controller.undoText(), QStringLiteral("Renomear camada"));
    }

    void keyboardShortcutsWorkAndAreSuspendedWhileRenaming()
    {
        UiRig rig;
        rig.window->requestActivate();
        QTest::qWait(60);
        rig.drag(rig.canvasPoint(200, 270), rig.canvasPoint(700, 270));
        QVERIFY(rig.cel(0, 2));
        QTest::keyClick(rig.window, Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(!rig.cel(0, 2)); // Ctrl+Z desfaz
        QTest::keyClick(rig.window, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(rig.cel(0, 2)); // Ctrl+Shift+Z refaz
        QTest::keyClick(rig.window, Qt::Key_Right);
        QTRY_COMPARE(rig.controller.currentIndex(), 1);
        QTest::keyClick(rig.window, Qt::Key_E);
        QTRY_VERIFY(rig.controller.isEraser());
        QTest::keyClick(rig.window, Qt::Key_Space);
        QTRY_VERIFY(rig.controller.isPlaying());
        QTest::keyClick(rig.window, Qt::Key_Space);
        QTRY_VERIFY(!rig.controller.isPlaying());

        // digitando um nome, "E", "B" e Espaço não podem virar atalhos
        rig.controller.setEraser(false);
        QTRY_COMPARE(rig.sortedByY("layerLockButton").size(), 4);
        QTest::qWait(500);
        const QPoint nameArea = UiRig::center(rig.sortedByY("layerLockButton").first()) - QPoint(56, 0);
        QTest::mouseDClick(rig.window, Qt::LeftButton, Qt::NoModifier, nameArea);
        QTest::qWait(60);
        typeText(rig.window, QStringLiteral("E B"));
        QVERIFY(!rig.controller.isEraser());
        QVERIFY(!rig.controller.isPlaying());
        QTest::keyClick(rig.window, Qt::Key_Escape);
    }

    void onionSkinAppearsOnTheRealCanvasOnlyForTheActiveLayerAndOnlyAsAView()
    {
        UiRig rig;
        rig.controller.setBrushColor(QColor(Qt::red));
        rig.controller.setBrushWidth(24);
        rig.drag(rig.canvasPoint(200, 270), rig.canvasPoint(700, 270)); // quadro 1, camada Personagem
        rig.controller.selectFrame(1);
        QTRY_COMPARE(rig.window->grabWindow().pixelColor(rig.canvasPoint(450, 270)), paperColor());
        QVERIFY(rig.click("onionButton"));
        QTRY_VERIFY(rig.window->grabWindow().pixelColor(rig.canvasPoint(450, 270)) != paperColor()); // fantasma
        const QColor ghost = rig.window->grabWindow().pixelColor(rig.canvasPoint(450, 270));
        QVERIFY(ghost.red() > ghost.green() + 40); // avermelhado, esmaecido
        QVERIFY(!rig.cel(1, 2));                    // nenhum dado do quadro 2 foi criado
        QVERIFY(rig.click("onionButton"));
        QTRY_COMPARE(rig.window->grabWindow().pixelColor(rig.canvasPoint(450, 270)), paperColor());
    }

    void openingAProjectRebindsTheWholeInterfaceToTheNewSession()
    {
        UiRig rig;
        rig.controller.addFrame();
        rig.controller.addFrame();
        rig.controller.addLayer();
        QVERIFY(rig.controller.saveProject());
        const QString saved = rig.controller.projectPath();
        rig.controller.newProject();
        QQuickItem* timeline = rig.item("timelineList");
        QQuickItem* layers = rig.item("layerList");
        QTRY_COMPARE(timeline->property("count").toInt(), 3);
        QTRY_COMPARE(layers->property("count").toInt(), 4);

        QVERIFY(rig.controller.openProject(saved));
        QTRY_COMPARE(timeline->property("count").toInt(), 5); // o QML passou a ler os modelos da sessão nova
        QTRY_COMPARE(layers->property("count").toInt(), 5);
        QCOMPARE(rig.canvas()->renderer(), rig.controller.renderer());

        rig.drag(rig.canvasPoint(200, 270), rig.canvasPoint(700, 270)); // e desenhar continua funcionando
        QCOMPARE(rig.controller.undoStack()->count(), 1);
        QVERIFY(rig.controller.document()->cel(rig.controller.document()->currentFrameId(),
                                              rig.controller.document()->currentLayerId()));
    }

    void everyDefaultLayerRowIsFullyVisibleInsideTheListInEverySize_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("desktop 1180x720") << QSize(1180, 720);
        QTest::newRow("tablet 800x600") << QSize(800, 600);
        QTest::newRow("minimo 360x640") << QSize(360, 640);
    }

    void everyDefaultLayerRowIsFullyVisibleInsideTheListInEverySize()
    {
        QFETCH(QSize, size);
        UiRig rig(size);
        if (size.width() < 800 || size.height() < 680)
            rig.click("layersButton"); // em telas estreitas/baixas o painel é aberto sob demanda
        QTest::qWait(500);
        QQuickItem* list = rig.visibleItem("layerList");
        QVERIFY(list && list->isVisible());
        const QRectF listRect = list->mapRectToScene(QRectF(0, 0, list->width(), list->height()));
        const auto rows = rig.sortedByY("layerLockButton");
        QCOMPARE(rows.size(), 4);
        for (QQuickItem* button : rows) { // cada linha (o cadeado fica no canto da linha) aparece inteira
            const QRectF r = button->mapRectToScene(QRectF(0, 0, button->width(), button->height()));
            QVERIFY2(listRect.contains(r), qPrintable(QString("linha cortada: botão em y=%1, lista de %2 a %3")
                                                          .arg(r.y()).arg(listRect.top()).arg(listRect.bottom())));
        }
    }

    // ============================================================================ V.3: Teatro e Criar Novo
    void theTheaterCreatesAProjectInTheChosenFormatAndOpensItReadyToDraw()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QVERIFY(rig.click("projectsButton")); // o botão de projetos leva ao Teatro
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro"));
        QTRY_VERIFY(rig.visibleItem("theaterEmpty")); // pasta vazia: o convite para criar
        QVERIFY(rig.click("createNewButton"));
        QTRY_VERIFY(rig.visibleItem("format_social"));
        QVERIFY(rig.click("format_social"));             // 9:16
        QTRY_VERIFY(rig.visibleItem("newProjectName"));
        auto* name = rig.visibleItem("newProjectName");
        QMetaObject::invokeMethod(name->property("input").value<QObject*>(), "selectAll");
        name->setProperty("text", QStringLiteral("Meu flipbook"));
        QVERIFY(rig.click("resolution_2"));              // 1080 x 1920
        QVERIFY(rig.click("fps_24"));
        QVERIFY(rig.click("background_noite"));
        QVERIFY(rig.click("framesPlus"));
        QVERIFY(rig.click("framesPlus"));                // 8 + 2 = 10 quadros
        QVERIFY(rig.click("createProjectButton"));
        // o arquivo existe de verdade e o editor abriu nele, com as dimensões e o FPS escolhidos
        const QString path = rig.dir.filePath(QStringLiteral("projetos/Meu flipbook.flipad"));
        QTRY_VERIFY(QFileInfo::exists(path));
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("editor"));
        QCOMPARE(rig.controller.projectPath(), path);
        QCOMPARE(rig.controller.canvasWidth(), 1080);
        QCOMPARE(rig.controller.canvasHeight(), 1920);
        QCOMPARE(rig.controller.fps(), 24);
        QCOMPARE(rig.controller.frameCount(), 10);
        QVERIFY(rig.controller.canDraw()); // pronto para desenhar
        // o fundo escolhido é desenho de verdade na camada de baixo, o MESMO conteúdo em todos os quadros
        const CelPtr bg0 = rig.cel(0, 0);
        QVERIFY(bg0 && bg0->strokeCount() == 1);
        for (int f = 1; f < 10; ++f)
            QCOMPARE(rig.cel(f, 0).get(), bg0.get());
        // e a exportação usa as mesmas dimensões
        const OfflineRenderer renderer(rig.controller.document()->settings(), rig.controller.document()->scene());
        const QImage frame = renderer.render(0);
        QCOMPARE(frame.size(), QSize(1080, 1920));
        QCOMPARE(frame.pixelColor(540, 960), QColor(0x1F, 0x2A, 0x4A)); // azul-noite
        // volta ao Teatro: o projeto aparece com a miniatura do conteúdo real
        QVERIFY(rig.click("projectsButton"));
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro"));
        QCOMPARE(rig.library.totalCount(), 1);
        QVERIFY(rig.library.waitForThumbnails(20000));
        QTRY_VERIFY(!rig.library.data(rig.library.index(0), ProjectLibrary::ThumbnailRole).toString().isEmpty());
        QCOMPARE(rig.library.data(rig.library.index(0), ProjectLibrary::InfoTextRole).toString(),
                 QStringLiteral("1080 × 1920 · 10 quadros · 24 fps"));
        // tocar no cartão abre o projeto de novo
        QQuickItem* card = rig.visibleItem("projectName");
        QVERIFY(card);
        rig.clickAt(UiRig::center(card));
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("editor"));
        QTRY_VERIFY(!rig.controller.isBusy());
        QCOMPARE(rig.controller.projectPath(), path);
    }

    void settingsShowTheVersionTheBuildAndTheLicensesAndReduceMotion()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QVERIFY(rig.click("settingsButton"));
        rig.settingsAt("geral", "sobre");
        QTRY_VERIFY(rig.visibleItem("aboutVersion"));
        const QString about = rig.visibleItem("aboutVersion")->property("text").toString();
        QVERIFY2(about.startsWith(QStringLiteral("FlipPad 4.0.0")), qPrintable(about));
        QVERIFY(about.contains(QStringLiteral("Qt ")));
        QVERIFY(rig.click("licensesButton"));
        QTRY_VERIFY(rig.visibleItem("licensesView"));
        QVERIFY(rig.shell.licensesText().contains(QStringLiteral("Inventário de licenças")));
        QVERIFY(rig.shell.licensesText().contains(QStringLiteral("NÃO DEFINIDA"))); // a pendência aparece, não some
        const bool before = rig.gestures.reduceMotion();
        rig.settingsAt("acesso", "movimento");
        QVERIFY(rig.click("settingsReduceMotion"));
        QCOMPARE(rig.gestures.reduceMotion(), !before);
        QVERIFY(rig.click("settingsReduceMotion"));
        QCOMPARE(rig.gestures.reduceMotion(), before);
    }

    void theTheaterTrashRestoresAndDeletesForeverOnlyAfterConfirming()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QVERIFY(rig.click("projectsButton"));
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro"));
        for (const QString& n : {QStringLiteral("Um"), QStringLiteral("Dois")}) {
            QVariantMap spec;
            spec.insert(QStringLiteral("name"), n);
            QVERIFY(!rig.library.createProject(spec).isEmpty());
        }
        rig.library.refresh();
        QTRY_COMPARE(rig.library.totalCount(), 2);
        // excluir pelo menu (com confirmação) manda para a lixeira
        QTRY_VERIFY(rig.visibleItem("projectMenuButton"));
        QVERIFY(rig.click("projectMenuButton"));
        QTRY_VERIFY(rig.visibleItem("menuDelete"));
        QVERIFY(rig.click("menuDelete"));
        QTRY_VERIFY(rig.visibleItem("dialogConfirm"));
        QVERIFY(rig.click("dialogConfirm"));
        QTRY_COMPARE(rig.library.totalCount(), 1);
        QCOMPARE(rig.library.trashItems().size(), 1);
        // a lixeira mostra o projeto; restaurar devolve ao Teatro
        QVERIFY(rig.click("viewTrash"));
        QTRY_VERIFY(rig.visibleItem("trashView"));
        QTRY_VERIFY(rig.visibleItem("restore_0"));
        QVERIFY(!rig.visibleItem("theaterEmpty")); // a lixeira não diz "nenhum projeto ainda"
        QVERIFY(rig.click("restore_0"));
        QTRY_COMPARE(rig.library.totalCount(), 2);
        QVERIFY(rig.library.trashItems().isEmpty());
        // apagar de vez pede confirmação; cancelar não apaga
        const auto trashFirst = [&] {
            rig.library.setView(QStringLiteral("todos"));
            QVERIFY(rig.library.removeProject(rig.library.data(rig.library.index(0), ProjectLibrary::PathRole).toString()));
            rig.library.setView(QStringLiteral("lixeira"));
        };
        trashFirst();
        QTRY_VERIFY(rig.visibleItem("deleteForever_0"));
        const QString trashed = rig.library.trashItems().value(0).toMap().value(QStringLiteral("path")).toString();
        QVERIFY(QFileInfo::exists(trashed));
        QVERIFY(rig.click("deleteForever_0"));
        QTRY_VERIFY(rig.visibleItem("dialogCancel"));
        QVERIFY(rig.click("dialogCancel"));
        QVERIFY(QFileInfo::exists(trashed));
        QVERIFY(rig.click("deleteForever_0"));
        QTRY_VERIFY(rig.visibleItem("dialogConfirm"));
        QVERIFY(rig.click("dialogConfirm"));
        QTRY_VERIFY(!QFileInfo::exists(trashed));
        QVERIFY(rig.library.trashItems().isEmpty());
        QCOMPARE(rig.library.totalCount(), 1);
        // esvaziar a lixeira também confirma antes
        trashFirst();
        QTRY_VERIFY(rig.visibleItem("emptyTrashButton"));
        QVERIFY(rig.click("emptyTrashButton"));
        QTRY_VERIFY(rig.visibleItem("dialogConfirm"));
        QVERIFY(rig.click("dialogConfirm"));
        QTRY_VERIFY(rig.library.trashItems().isEmpty());
        QCOMPARE(rig.library.totalCount(), 0);
    }

    void theSplashShowsRealProgressPlaysItsFinaleOnlyWhenReadyAndLeadsToTheTheater()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.shell.start();
        QCOMPARE(rig.shell.screen(), QStringLiteral("abertura"));
        QTRY_VERIFY(rig.visibleItem("splashScene"));
        QQuickItem* scene = rig.visibleItem("splashScene");
        QVERIFY(rig.shell.splashDuration() <= 3.0);
        QCOMPARE(rig.shell.splashProgress(), -1.0); // interface ainda montando: indeterminado
        // a entrada termina e a espera continua animada; o final NÃO começa antes de a interface estar pronta
        QTest::qWait(int(rig.shell.splashIntro() * 1000) + 300);
        QCOMPARE(scene->property("finale").toDouble(), 0.0);
        QVERIFY(scene->property("time").toDouble() > rig.shell.splashIntro());
        QCOMPARE(rig.shell.screen(), QStringLiteral("abertura"));
        rig.shell.interfaceLoaded();
        QCOMPARE(rig.shell.splashProgress(), 1.0); // nada pendente: completo
        QTRY_VERIFY(scene->property("finale").toDouble() > 0.0); // pronto: o final começa
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro")); // e leva ao Teatro quando acaba
        // tocar pula a animação assim que a interface está pronta
        rig.shell.start();
        rig.shell.interfaceLoaded();
        QTRY_VERIFY(rig.visibleItem("splashScene"));
        rig.clickAt(QPoint(rig.window->width() / 2, rig.window->height() / 2));
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro"));
        // "Reduzir animações": sem animação, sai assim que a interface fica pronta
        rig.gestures.setReduceMotion(true);
        rig.shell.start();
        QTRY_VERIFY(rig.visibleItem("splashScene"));
        QTest::qWait(50);
        QCOMPARE(rig.shell.screen(), QStringLiteral("abertura"));
        rig.shell.interfaceLoaded();
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro"));
        rig.gestures.setReduceMotion(false);
        // abertura desligada nas preferências: vai direto (sem animação) quando a interface fica pronta
        rig.shell.setSplashEnabled(false);
        rig.shell.start();
        rig.shell.interfaceLoaded();
        QCOMPARE(rig.shell.screen(), QStringLiteral("teatro"));
    }

    // Dez/2026: quatro aberturas de papel. A de fábrica é Brilho (a do vídeo de referência); Ajustes escolhe outra ou
    // "Alternar" (cada abertura usa a seguinte à da última vez); "Ver" mostra a abertura e volta para onde estava.
    void theOpeningStyleIsChosenInSettingsAlternatesAndCanBePreviewed()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.shell.interfaceLoaded(); // a interface já montada, como depois da abertura de verdade
        QCOMPARE(rig.shell.splashStyleChoice(), 0);
        QCOMPARE(rig.shell.splashStyleNames(), (QStringList{QStringLiteral("Brilho"), QStringLiteral("Folheando"),
                                                            QStringLiteral("Capa"), QStringLiteral("Dobradura")}));
        QVERIFY(rig.click("settingsButton"));
        rig.settingsAt("geral", "abertura");
        QTRY_VERIFY(rig.visibleItem("splashStyleChooser"));
        rig.settleMotion();
        QVERIFY(rig.visibleItem("splashStyleBrilho")->property("active").toBool());
        QVERIFY(rig.click("splashStyleCapa"));
        QCOMPARE(rig.shell.splashStyleChoice(), 2);
        QTRY_VERIFY(rig.visibleItem("splashStyleCapa")->property("active").toBool());
        QVERIFY(rig.click("previewSplashButton"));
        QCOMPARE(rig.shell.screen(), QStringLiteral("abertura"));
        QCOMPARE(rig.shell.splashStyle(), 2);
        QTRY_VERIFY(rig.visibleItem("splashScene"));
        QCOMPARE(rig.visibleItem("splashScene")->property("style").toInt(), 2);
        QTRY_COMPARE_WITH_TIMEOUT(rig.shell.screen(), QStringLiteral("editor"), 10000); // a animação acaba e volta ao editor
        // a escolha fica gravada e vale para as próximas aberturas
        rig.shell.start();
        QCOMPARE(rig.shell.splashStyle(), 2);
        rig.shell.interfaceLoaded();
        rig.shell.splashFinished();
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro"));
        // alternar: cada abertura usa o estilo seguinte ao da última
        rig.shell.setSplashStyleChoice(-1);
        QList<int> seen;
        for (int k = 0; k < kSplashStyles; ++k) {
            rig.shell.start();
            seen << rig.shell.splashStyle();
            rig.shell.interfaceLoaded();
            rig.shell.splashFinished();
            QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro"));
        }
        QCOMPARE(seen, (QList<int>{3, 0, 1, 2}));
        rig.shell.setSplashStyleChoice(7); // fora da lista: o último estilo
        QCOMPARE(rig.shell.splashStyleChoice(), kSplashStyles - 1);
    }

    // Dez/2026: o protótipo 3D do editor (papercraft com volume) abre pelos Ajustes, monta sem avisos do QML (nos
    // quadros da demonstração, inclusive os que dobram, viram e recolhem) e o X volta para o editor.
    void thePrototype3DOpensFromSettingsWithoutWarningsAndCloses()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.shell.interfaceLoaded();
        g_messages.clear();
        const QtMessageHandler previous = qInstallMessageHandler(collectMessages);
        QVERIFY(rig.click("settingsButton"));
        QTRY_VERIFY(rig.visibleItem("prototypeButton"));
        rig.settleMotion();
        QVERIFY(rig.click("prototypeButton"));
        QCOMPARE(rig.shell.screen(), QStringLiteral("prototipo"));
        QTRY_VERIFY(rig.visibleItem("prototipo3d"));
        QQuickItem* proto = rig.visibleItem("prototipo3d");
        for (double t : {0.3, 1.8, 4.6, 6.5, 9.0, 10.6, 13.6, 15.6}) { // cada trecho da demonstração
            proto->setProperty("demoTime", t);
            QTest::qWait(30);
            QVERIFY(rig.window->grabWindow().width() > 0);
        }
        proto->setProperty("demoTime", 15.6);
        QTest::qWait(30);
        QVERIFY(rig.click("fecharPrototipo"));
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("editor"));
        QTRY_VERIFY(!rig.visibleItem("prototipo3d"));
        qInstallMessageHandler(previous);
        QVERIFY2(g_messages.isEmpty(), qPrintable("avisos do QML:\n" + g_messages.join('\n')));
    }

    // Correção do Android (dez/2026): se a interface não montar, a abertura mostra o erro (e o registro guarda o motivo)
    // em vez de ficar em "Montando o ateliê…" para sempre. Aqui uma cópia do QML com um defeito de criação (uma
    // propriedade obrigatória que ninguém informa: o Main.qml carrega, mas o Loader da interface termina com erro).
    void aFailingInterfaceShowsTheErrorOnTheSplashInsteadOfLoadingForever()
    {
        QTemporaryDir copy;
        for (const QFileInfo& fi : QDir(QStringLiteral(FLIPPAD_QML_DIR)).entryInfoList({QStringLiteral("*.qml")}, QDir::Files))
            QVERIFY(QFile::copy(fi.absoluteFilePath(), copy.filePath(fi.fileName())));
        QFile theater(copy.filePath(QStringLiteral("TheaterView.qml")));
        QVERIFY(theater.open(QIODevice::ReadOnly));
        QString qml = QString::fromUtf8(theater.readAll());
        theater.close();
        const qsizetype root = qml.indexOf(QStringLiteral("objectName: \"theaterRoot\""));
        const qsizetype brace = qml.indexOf(u'{', qml.indexOf(QStringLiteral("\nItem")));
        QVERIFY(root > 0 && brace > 0);
        qml.insert(brace + 1, QStringLiteral("\n    required property string defeitoDeTeste\n"));
        QVERIFY(theater.open(QIODevice::WriteOnly | QIODevice::Truncate));
        theater.write(qml.toUtf8());
        theater.close();
        QTemporaryDir logDir;
        StartupLog log(logDir.filePath(QStringLiteral("abertura.txt")));
        UiRig rig(QSize(420, 800), copy.path(), [&log](UiRig& r) {
            log.watch(&r.engine);
            r.shell.setStartupLog(&log);
            r.shell.start(); // como no main: a abertura primeiro, a interface por trás
        });
        QVERIFY(rig.window);
        QTRY_VERIFY_WITH_TIMEOUT(!rig.shell.startupError().isEmpty(), 15000);
        QVERIFY2(rig.shell.startupError().contains(QStringLiteral("defeitoDeTeste")), qPrintable(rig.shell.startupError()));
        QCOMPARE(rig.shell.screen(), QStringLiteral("abertura"));
        QVERIFY(!rig.shell.interfaceReady());
        QTRY_VERIFY(rig.visibleItem("splashErrorNote"));
        QVERIFY(rig.visibleItem("splashRetry"));
        QVERIFY(!rig.visibleItem("splashCaption")); // a legenda "Montando o ateliê…" sai: o bilhete diz o que houve
        QVERIFY(log.text().contains(QStringLiteral("ERRO: a interface não montou")));
        QFile file(log.filePath());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(file.readAll()).contains(QStringLiteral("defeitoDeTeste")));
        // tentar de novo monta outra vez (o defeito continua: o erro volta, sem travar)
        QVERIFY(rig.click("splashRetry"));
        QTRY_VERIFY_WITH_TIMEOUT(log.text().contains(QStringLiteral("tentando montar a interface de novo")), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(!rig.shell.startupError().isEmpty(), 15000);
        QCOMPARE(rig.shell.screen(), QStringLiteral("abertura"));
    }

    // Mega Update, Parte 3: capturas para revisão visual (não é um teste). Só roda com FLIPPAD_UI_SHOTS=<pasta>:
    // abertura (no meio e no fim), Teatro vazio e com projetos, editor e o painel de efeitos, em tamanhos de computador,
    // tablet e celular (em pé e deitado).
    void captureScreensForReview()
    {
        const QString out = qEnvironmentVariable("FLIPPAD_UI_SHOTS");
        if (out.isEmpty())
            QSKIP("defina FLIPPAD_UI_SHOTS=<pasta> para gravar as capturas");
        QDir().mkpath(out);
        const QList<QPair<QString, QSize>> sizes = {{"desktop", QSize(1440, 900)}, {"notebook", QSize(1180, 720)},
                                                    {"tablet", QSize(1024, 768)}, {"celular-em-pe", QSize(390, 844)},
                                                    {"celular-deitado", QSize(844, 390)}};
        const QString only = qEnvironmentVariable("FLIPPAD_UI_SHOTS_ONLY");
        for (const auto& [name, size] : sizes) {
            if (!only.isEmpty() && !only.split(',').contains(name))
                continue;
            UiRig rig(size);
            QVERIFY(rig.window);
            const auto shot = [&](const QString& what) {
                rig.settleFrame();
                QTest::qWait(150);
                rig.settleFrame();
                QVERIFY(rig.window->grabWindow().save(out + u'/' + name + u'-' + what + QStringLiteral(".png")));
            };
            rig.gestures.setReduceMotion(true); // o relógio da abertura fica parado: a captura mostra o instante pedido
            rig.shell.start();
            QTRY_VERIFY(rig.visibleItem("splashScene"));
            QQuickItem* splash = rig.visibleItem("splashScene");
            splash->setProperty("time", 0.7);
            shot(QStringLiteral("abertura-1"));
            splash->setProperty("time", 2.4);
            shot(QStringLiteral("abertura-2"));
            splash->setProperty("progress", 1.0);
            splash->setProperty("finale", 0.5);
            shot(QStringLiteral("abertura-3"));
            rig.shell.interfaceFailed(); // o bilhete de erro (sem registro: a mensagem genérica)
            shot(QStringLiteral("abertura-erro"));
            rig.gestures.setReduceMotion(false);
            rig.shell.interfaceLoaded();
            rig.shell.splashFinished();
            QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro"));
            shot(QStringLiteral("teatro-vazio"));
            for (const QString& n : {QStringLiteral("Caminhada"), QStringLiteral("Bola quicando"), QStringLiteral("Logo animado")}) {
                QVariantMap spec;
                spec.insert(QStringLiteral("name"), n);
                rig.library.createProject(spec);
            }
            rig.library.refresh();
            QVERIFY(rig.library.waitForThumbnails(20000));
            rig.library.setFavorite(rig.library.data(rig.library.index(1), ProjectLibrary::PathRole).toString(), true);
            shot(QStringLiteral("teatro"));
            rig.library.removeProject(rig.library.data(rig.library.index(2), ProjectLibrary::PathRole).toString());
            rig.library.setView(QStringLiteral("lixeira"));
            shot(QStringLiteral("teatro-lixeira"));
            rig.library.restoreFromTrash(rig.library.trashItems().value(0).toMap().value(QStringLiteral("path")).toString());
            rig.library.setView(QStringLiteral("todos"));
            QVERIFY(rig.shell.openProject(rig.library.data(rig.library.index(0), ProjectLibrary::PathRole).toString()));
            QTRY_COMPARE(rig.shell.screen(), QStringLiteral("editor"));
            QTRY_VERIFY(!rig.controller.isBusy());
            rig.drag(rig.canvasPoint(300, 200), rig.canvasPoint(560, 330));
            shot(QStringLiteral("editor"));
            if (rig.click("filtersButton") && QTest::qWaitFor([&] { return rig.visibleItem("filterPanel") != nullptr; }, 2000)) {
                rig.click("filterType_gaussian");
                shot(QStringLiteral("editor-efeitos"));
                // ajustando o efeito com duas chaves (a seção de chaves inteira)
                const bool confirmed = rig.selection.confirmFilter();
                const bool editing = confirmed && rig.selection.editLayerEffect(rig.selection.layerEffects().size() - 1);
                if (editing && rig.selection.recordKey()) {
                    rig.controller.selectFrame(2);
                    rig.selection.recordKey();
                    qInfo() << "captura: ajustando" << rig.selection.editingEffect() << "chaves" << rig.selection.filterKeys().size();
                    if (QQuickItem* key = rig.item("keySection"))
                        UiRig::reveal(key);
                    shot(QStringLiteral("editor-efeitos-chaves"));
                }
                rig.click("filterCancelButton");
                rig.click("filtersButton");
            }
            if (rig.click("presetButton") && QTest::qWaitFor([&] { return rig.visibleItem("brushLibraryPanel") != nullptr; }, 2000)) {
                shot(QStringLiteral("editor-pinceis"));
                rig.click("presetButton");
            }
            if (rig.audioTrack.importAudio(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/tone24.wav")) &&
                QTest::qWaitFor([&] { return rig.visibleItem("timelineAudioHeader") != nullptr; }, 2000) && rig.click("timelineAudioHeader") &&
                QTest::qWaitFor([&] { return rig.visibleItem("audioArea") != nullptr; }, 2000))
                shot(QStringLiteral("editor-audio"));
        }
    }

    void aProjectPassedAtStartupOpensRightAfterTheSplash()
    {
        UiRig rig;
        QVERIFY(rig.window);
        const QString path = rig.library.createProject({{"nome", "Direto"}, {"quadros", 5}});
        rig.shell.start(path);
        rig.shell.interfaceLoaded();
        rig.shell.splashFinished();
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("editor"));
        QTRY_VERIFY(!rig.controller.isBusy());
        QCOMPARE(rig.controller.projectPath(), path);
        QCOMPARE(rig.controller.frameCount(), 5);
    }

    void goingBackToTheTheaterNeverDiscardsWorkThatCouldNotBeSaved()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.controller.setLeaveGuard([] { return false; }); // como se a gravação tivesse falhado (disco cheio...)
        QVERIFY(!rig.shell.showTheater());
        QCOMPARE(rig.shell.screen(), QStringLiteral("editor"));
        QVERIFY(rig.shell.notice().contains(QStringLiteral("Não foi possível salvar")));
        rig.controller.setLeaveGuard({});
        QVERIFY(rig.shell.showTheater());
        QCOMPARE(rig.shell.screen(), QStringLiteral("teatro"));
    }

    // ------------------------------------------------------------------------------------------ ateliê de papel (dez/2026)
    // Janelas de papel: pegar pela aba e mover, mudar o tamanho pelo canto dobrado (com mínimo), a tocada vem para a
    // frente, recolher numa aba e desdobrar no mesmo lugar, e "Restaurar organização" volta ao lugar de fábrica.
    void paperWindowsMoveResizeStackFoldIntoTabsAndRemember()
    {
        UiRig rig;
        QVERIFY(rig.window);
        const auto drag = [&](QQuickItem* handle, QPoint by) {
            const QPoint p = UiRig::center(handle);
            QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, p);
            for (int k = 1; k <= 6; ++k) {
                QTest::mouseMove(rig.window, p + by * k / 6);
                QTest::qWait(16);
            }
            QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, p + by);
            QTest::qWait(30);
        };
        QVERIFY(rig.click("settingsButton"));
        QTRY_VERIFY(rig.visibleItem("settingsPanel"));
        rig.settleMotion();
        QQuickItem* panel = rig.visibleItem("settingsPanel");
        const QRectF home(panel->x(), panel->y(), panel->width(), panel->height());
        QSizeF least(240, 200); // o menor tamanho da janela (cada versão tem o seu)
        for (QQuickItem* i : rig.visualItems())
            if (i->property("windowId").toString() == QLatin1String("ajustes") && i->property("minWidth").isValid())
                least = QSizeF(i->property("minWidth").toDouble(), i->property("minHeight").toDouble());
        QVERIFY(!rig.workspace.hasStored(QStringLiteral("ajustes")));
        // o canto dobrado: menor só até o mínimo (a janela não sai do lugar)
        drag(rig.visibleItem("ajustesResize"), QPoint(-2000, -2000));
        QTRY_COMPARE(panel->width(), least.width());
        QCOMPARE(panel->height(), least.height());
        QCOMPARE(QPointF(panel->x(), panel->y()), QPointF(home.x(), home.y()));
        QVERIFY(rig.workspace.hasStored(QStringLiteral("ajustes"))); // guardado ao soltar
        // mover pela aba
        QQuickItem* tab = rig.visibleItem("ajustesTab");
        QVERIFY(tab);
        drag(tab, QPoint(-200, 40));
        QTRY_COMPARE(panel->x(), home.x() - 200);
        QCOMPARE(panel->y(), home.y() + 40);
        // para fora da janela: para na borda (a aba nunca some debaixo da barra de cima)
        drag(rig.visibleItem("ajustesTab"), QPoint(3000, -3000));
        QTRY_VERIFY(panel->x() + panel->width() <= rig.window->width() - 9);
        QCOMPARE(panel->y(), home.y());
        drag(rig.visibleItem("ajustesTab"), QPoint(-300, 60));
        rig.settleMotion();
        const QRectF moved(panel->x(), panel->y(), panel->width(), panel->height());
        QCOMPARE(moved.y(), home.y() + 60);
        // o canto dobrado: maior
        drag(rig.visibleItem("ajustesResize"), QPoint(30, 40));
        QTRY_COMPARE(panel->width(), least.width() + 30);
        QCOMPARE(panel->height(), least.height() + 40);
        QCOMPARE(panel->x(), moved.x());
        rig.settleMotion();
        const QRectF sized(panel->x(), panel->y(), panel->width(), panel->height());
        // a pilha: a biblioteca de pincéis abre na frente; tocar nos ajustes os traz para a frente
        QVERIFY(rig.click("presetButton"));
        QTRY_VERIFY(rig.visibleItem("brushLibraryPanel"));
        rig.settleMotion();
        QQuickItem* library = rig.visibleItem("brushLibraryPanel");
        QVERIFY(library->z() > panel->z());
        rig.clickAt(panel->mapToScene(QPointF(panel->width() / 2, 22)).toPoint()); // o título dos ajustes
        QTRY_VERIFY(panel->z() > library->z());
        // recolher em aba (o botão na aba) e desdobrar no mesmo lugar (a aba na bandeja, no divisor)
        QVERIFY(rig.click("ajustesMinimize"));
        QTRY_VERIFY(rig.workspace.isMinimized(QStringLiteral("ajustes")));
        QTRY_VERIFY(!panel->isVisible());
        QTRY_VERIFY(rig.visibleItem("trayTab_ajustes"));
        QVERIFY(rig.click("trayTab_ajustes"));
        QTRY_VERIFY(panel->isVisible());
        rig.settleMotion();
        QCOMPARE(QRectF(panel->x(), panel->y(), panel->width(), panel->height()), sized);
        QVERIFY(!rig.visibleItem("trayTab_ajustes"));
        // dois toques na aba também recolhem
        QTest::mouseDClick(rig.window, Qt::LeftButton, Qt::NoModifier, UiRig::center(rig.visibleItem("ajustesTab")));
        QTRY_VERIFY(rig.workspace.isMinimized(QStringLiteral("ajustes")));
        // fechar pelo botão do painel tira a aba (a janela não fica "recolhida e fechada")
        rig.workspace.setMinimized(QStringLiteral("ajustes"), false);
        QTRY_VERIFY(panel->isVisible());
        QVERIFY(rig.click("settingsButton"));
        QTRY_VERIFY(!panel->isVisible());
        // restaurar a organização: o lugar de fábrica de novo
        rig.workspace.resetLayout();
        QVERIFY(rig.click("settingsButton"));
        QTRY_VERIFY(panel->isVisible());
        rig.settleMotion();
        QTRY_COMPARE(QRectF(panel->x(), panel->y(), panel->width(), panel->height()), home);
    }

    // Os modos do ateliê trocam o que fica à mão sem perder o trabalho; a timeline recolhe e volta pela aba (e Ctrl+J);
    // a tela limpa guarda as ferramentas num disco de papel.
    void atelierModesKeepTheWorkAndTheTimelineComesBackFromItsTab()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.controller.selectFrame(2);
        rig.stage.selectTool(QStringLiteral("eraser"));
        QTRY_VERIFY(rig.visibleItem("sideLayers"));
        const double stageBefore = rig.visibleItem("stageView")->height();
        QVERIFY(rig.click("modeButton"));
        QTRY_VERIFY(rig.visibleItem("modeMenu"));
        rig.settleMotion();
        QVERIFY(rig.click("mode_desenho"));
        QTRY_COMPARE(workspaceMode(rig), QStringLiteral("desenho"));
        QTRY_VERIFY(!rig.visibleItem("modeMenu"));
        QVERIFY(rig.stage.isTimelineCollapsed());
        QTRY_VERIFY(!rig.visibleItem("sideLayers"));
        QTRY_VERIFY(!rig.visibleItem("timelinePanel"));
        QTRY_VERIFY(rig.visibleItem("stageView")->height() > stageBefore + 150); // o Stage cresce
        QCOMPARE(rig.controller.currentIndex(), 2); // nada do trabalho muda
        QCOMPARE(rig.stage.tool(), QStringLiteral("eraser"));
        // a aba no divisor abre a timeline; Ctrl+J recolhe de novo
        QVERIFY(rig.click("timelinePullTab"));
        QTRY_VERIFY(rig.visibleItem("timelinePanel"));
        QTest::keyClick(rig.window, Qt::Key_J, Qt::ControlModifier);
        QTRY_VERIFY(rig.stage.isTimelineCollapsed());
        QVERIFY(rig.click("timelineFoldButton")); // a dobra à direita também abre
        QTRY_VERIFY(!rig.stage.isTimelineCollapsed());
        // animação: a timeline ganha espaço
        rig.settleMotion();
        const int timelineDrawing = rig.stage.timelineHeight();
        QVERIFY(rig.click("modeButton"));
        QTRY_VERIFY(rig.visibleItem("mode_animacao"));
        rig.settleMotion();
        QVERIFY(rig.click("mode_animacao"));
        QTRY_COMPARE(workspaceMode(rig), QStringLiteral("animacao"));
        QVERIFY(rig.stage.timelineHeight() > timelineDrawing);
        // tela limpa: a tela cheia do Stage, com as ferramentas no disco
        QVERIFY(rig.click("modeButton"));
        QTRY_VERIFY(rig.visibleItem("mode_limpa"));
        rig.settleMotion();
        QVERIFY(rig.click("mode_limpa"));
        QTRY_VERIFY(rig.stage.isFullscreen());
        QTRY_VERIFY(rig.visibleItem("cleanPuck"));
        QVERIFY(!rig.visibleItem("clean_pencil"));
        QVERIFY(rig.click("cleanPuckDisc"));
        QTRY_VERIFY(rig.visibleItem("clean_pencil"));
        rig.settleMotion();
        QVERIFY(rig.click("clean_pencil"));
        QCOMPARE(rig.stage.tool(), QStringLiteral("pencil"));
        QTRY_VERIFY(!rig.visibleItem("clean_pencil")); // escolher dobra as peças de volta
        QVERIFY(rig.click("cleanPuckDisc"));
        QTRY_VERIFY(rig.visibleItem("clean_exit"));
        rig.settleMotion();
        QVERIFY(rig.click("clean_exit"));
        QTRY_VERIFY(!rig.stage.isFullscreen());
        QCOMPARE(workspaceMode(rig), QStringLiteral("animacao")); // volta ao modo de antes
        QCOMPARE(rig.controller.currentIndex(), 2);
        // de volta ao Completo: as camadas aparecem de novo
        QTest::keyClick(rig.window, Qt::Key_1, Qt::ControlModifier);
        QTRY_COMPARE(workspaceMode(rig), QStringLiteral("completo"));
        QTRY_VERIFY(rig.visibleItem("sideLayers"));
    }

    // Bibliotecas de papel: escolher um pincel devolve ao desenho (a biblioteca dobra), a não ser que esteja fixada.
    void pickingABrushReturnsToTheDrawingUnlessTheLibraryIsPinned()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QVERIFY(rig.click("presetButton"));
        QTRY_VERIFY(rig.visibleItem("brushLibraryPanel"));
        rig.settleMotion();
        QVERIFY(rig.click("category_Principais"));
        QTRY_VERIFY(rig.visibleItem("preset_flippad.lapis"));
        rig.settleMotion();
        QVERIFY(rig.click("preset_flippad.lapis"));
        QTRY_COMPARE(rig.brushes.presetId(), QStringLiteral("flippad.lapis"));
        QTRY_VERIFY(!rig.visibleItem("brushLibraryPanel")); // de volta ao desenho
        QVERIFY(rig.click("presetButton"));
        QTRY_VERIFY(rig.visibleItem("brushLibraryPanel"));
        rig.settleMotion();
        QVERIFY(rig.click("pinceisPin"));
        QTRY_VERIFY(rig.workspace.isPinned(QStringLiteral("pinceis")));
        QTRY_VERIFY(rig.visibleItem("preset_flippad.tinta"));
        rig.settleMotion();
        QVERIFY(rig.click("preset_flippad.tinta"));
        QTRY_COMPARE(rig.brushes.presetId(), QStringLiteral("flippad.tinta"));
        QTest::qWait(700);
        QVERIFY(rig.visibleItem("brushLibraryPanel")); // fixada: continua aberta
    }

    // As ferramentas (e o pincel) soltam numa janela de papel: o Stage fica mais largo e elas continuam funcionando.
    void toolsFloatInAPaperWindowAndDockBack()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QTRY_VERIFY(rig.visibleItem("toolPanel") && rig.visibleItem("stageView"));
        const auto x = [&](const char* n) { return rig.visibleItem(n)->mapToScene(QPointF(0, 0)).x(); };
        const double stageWidth = rig.visibleItem("stageView")->width();
        rig.workspace.setToolsFloating(true);
        QTRY_VERIFY(rig.visibleItem("ferramentasTab"));
        QTRY_VERIFY(rig.visibleItem("stageView")->width() > stageWidth + 60); // a coluna das ferramentas saiu da grade
        rig.settleMotion();
        QVERIFY(rig.click("eraserButton"));
        QVERIFY(rig.controller.isEraser());
        rig.workspace.setBrushFloating(true);
        QTRY_VERIFY(rig.visibleItem("pincelTab"));
        QTRY_VERIFY(rig.visibleItem("stageView")->width() > stageWidth + 200);
        rig.settleMotion();
        QVERIFY(rig.click("brushButton"));
        QVERIFY(!rig.controller.isEraser());
        rig.workspace.setToolsFloating(false);
        rig.workspace.setBrushFloating(false);
        QTRY_VERIFY(!rig.visibleItem("ferramentasTab"));
        QTRY_VERIFY(qAbs(rig.visibleItem("stageView")->width() - stageWidth) < 1);
        QTRY_VERIFY(x("toolPanel") < x("brushPanel") && x("brushPanel") < x("stageView")); // de volta à grade
    }

    void leftHandedPutsTheToolsOnTheOtherSideAndTheLayersPanelCanBeResized()
    {
        UiRig rig(QSize(1400, 860));
        QVERIFY(rig.window);
        const auto x = [&](const char* name) { return rig.visibleItem(name)->mapToScene(QPointF()).x(); };
        QTRY_VERIFY(rig.visibleItem("toolPanel") && rig.visibleItem("stageView") && rig.visibleItem("sideLayers"));
        QVERIFY(x("toolPanel") < x("stageView") && x("stageView") < x("sideLayers")); // destro: ferramentas à esquerda
        QVERIFY(rig.click("settingsButton"));
        QTRY_VERIFY(rig.visibleItem("leftHandButton"));
        QVERIFY(rig.click("leftHandButton"));
        QTRY_VERIFY(x("sideLayers") < x("stageView") && x("stageView") < x("toolPanel")); // canhoto: a mão não cobre as ferramentas
        QVERIFY(rig.shell.leftHanded());
        QVERIFY(rig.click("rightHandButton"));
        QTRY_VERIFY(x("toolPanel") < x("stageView"));
        rig.shell.setLeftHanded(false);
        // a borda do painel de camadas voltada para o Stage alarga o painel (e é lembrada)
        QQuickItem* panel = rig.visibleItem("sideLayers");
        QQuickItem* handle = rig.visibleItem("layersResizeHandle");
        QVERIFY(handle);
        const double before = panel->width();
        const QPoint from = UiRig::center(handle);
        rig.drag(from, from - QPoint(80, 0));
        QTRY_VERIFY(panel->width() > before + 50);
        AppShell again(&rig.controller, &rig.library, rig.dir.filePath(QStringLiteral("interface.ini")));
        QVERIFY(again.layersPanelWidth() > before + 50);
        rig.shell.setLayersPanelWidth(5000);
        QCOMPARE(rig.shell.layersPanelWidth(), AppShell::kMaxLayersWidth); // limitado
    }

    void theTheaterMenuRenamesDuplicatesFavoritesMovesAndDeletesWithConfirmationAndUndo()
    {
        UiRig rig;
        QVERIFY(rig.window);
        const QString a = rig.library.createProject({{"nome", "Abelha"}});
        QVERIFY(!a.isEmpty());
        QVERIFY(rig.shell.showTheater());
        QTRY_VERIFY(rig.visibleItem("projectMenuButton"));
        // renomear
        QVERIFY(rig.click("projectMenuButton"));
        QTRY_VERIFY(rig.visibleItem("menuRename"));
        QVERIFY(rig.click("menuRename"));
        QTRY_VERIFY(rig.visibleItem("renameField"));
        rig.visibleItem("renameField")->setProperty("text", QStringLiteral("Borboleta"));
        QVERIFY(rig.click("dialogConfirm"));
        const QString b = rig.dir.filePath(QStringLiteral("projetos/Borboleta.flipad"));
        QTRY_VERIFY(QFileInfo::exists(b) && !QFileInfo::exists(a));
        // duplicar
        QTRY_VERIFY(rig.visibleItem("projectMenuButton"));
        QVERIFY(rig.click("projectMenuButton"));
        QVERIFY(rig.click("menuDuplicate"));
        QTRY_COMPARE(rig.library.totalCount(), 2);
        QVERIFY(QFileInfo::exists(rig.dir.filePath(QStringLiteral("projetos/Borboleta (cópia).flipad"))));
        // favoritar pela estrela do cartão e ver só os favoritos
        QVERIFY(rig.click("favoriteButton"));
        QVERIFY(rig.click("viewFavorites"));
        QTRY_COMPARE(rig.library.count(), 1);
        QVERIFY(rig.click("viewAll"));
        QTRY_COMPARE(rig.library.count(), 2);
        // nova pasta e mover para ela
        QVERIFY(rig.click("newFolderButton"));
        QTRY_VERIFY(rig.visibleItem("folderNameField"));
        rig.visibleItem("folderNameField")->setProperty("text", QStringLiteral("Escola"));
        QVERIFY(rig.click("dialogConfirm"));
        QTRY_VERIFY(QFileInfo(rig.dir.filePath(QStringLiteral("projetos/Escola"))).isDir());
        QTRY_VERIFY(rig.visibleItem("projectMenuButton"));
        const QString first = rig.library.data(rig.library.index(0), ProjectLibrary::PathRole).toString();
        QVERIFY(rig.click("projectMenuButton"));
        QVERIFY(rig.click("menuMove"));
        QTRY_VERIFY(rig.visibleItem("moveTo_Escola"));
        QVERIFY(rig.click("moveTo_Escola"));
        const QString moved = rig.dir.filePath(QStringLiteral("projetos/Escola/")) + QFileInfo(first).fileName();
        QTRY_VERIFY(QFileInfo::exists(moved) && !QFileInfo::exists(first));
        QVERIFY(rig.click("folder_Escola"));
        QTRY_COMPARE(rig.library.count(), 1);
        // excluir pede confirmação; cancelar não mexe em nada
        QVERIFY(rig.click("projectMenuButton"));
        QVERIFY(rig.click("menuDelete"));
        QTRY_VERIFY(rig.visibleItem("dialogConfirm"));
        QVERIFY(rig.click("dialogCancel"));
        QVERIFY(QFileInfo::exists(moved));
        QVERIFY(rig.click("projectMenuButton"));
        QVERIFY(rig.click("menuDelete"));
        QVERIFY(rig.click("dialogConfirm"));
        QTRY_VERIFY(!QFileInfo::exists(moved));
        QCOMPARE(QDir(rig.dir.filePath(QStringLiteral("projetos/.teatro/lixeira"))).entryList({"*.flipad"}, QDir::Files).size(), 1);
        QTRY_VERIFY(rig.visibleItem("undoRemoveButton"));
        QVERIFY(rig.click("undoRemoveButton"));
        QTRY_VERIFY(QFileInfo::exists(moved)); // desfeito: o arquivo volta para o mesmo lugar
    }

    // ============================================================================ V.3 fase 2: Stage, divisor, tela cheia
    void theStageIsAboveTheDividerWhichIsAboveTheTimelineInEverySize_data() { loadsInEverySizeWithoutQmlWarningsAndWithinTheWindow_data(); }
    void theStageIsAboveTheDividerWhichIsAboveTheTimelineInEverySize()
    {
        QFETCH(QSize, size);
        UiRig rig(size);
        QVERIFY(rig.window);
        QQuickItem* stageView = rig.visibleItem("stageView");
        QQuickItem* divider = rig.visibleItem("stageDivider");
        QQuickItem* timeline = rig.visibleItem("timelinePanel");
        QVERIFY(stageView && divider && timeline);
        const QRectF s = stageView->mapRectToScene(QRectF(0, 0, stageView->width(), stageView->height()));
        const QRectF d = divider->mapRectToScene(QRectF(0, 0, divider->width(), divider->height()));
        const QRectF t = timeline->mapRectToScene(QRectF(0, 0, timeline->width(), timeline->height()));
        QVERIFY2(s.bottom() <= d.top() + 0.5, "o Stage fica acima do divisor");
        QVERIFY2(d.bottom() <= t.top() + 0.5, "o divisor fica acima da timeline");
        QVERIFY(t.bottom() <= size.height() + 0.5);
        QVERIFY(s.height() >= 100 && t.height() >= 60);
        QVERIFY(d.height() >= 20); // área de toque confortável
    }

    void theDividerCanBeDraggedWithMouseTouchAndStylusAndIsRemembered()
    {
        UiRig rig(QSize(1180, 900)); // alta o bastante para nenhum arrasto bater nos mínimos
        rig.stage.setMinimumHeights(200, 200);
        QVERIFY(rig.window);
        QQuickItem* divider = rig.visibleItem("stageDivider");
        QVERIFY(divider);
        const auto stageViewHeight = [&] { return rig.visibleItem("stageView")->height(); };
        // mouse: para baixo (mais Stage)
        int before = rig.stage.stageHeight();
        double viewBefore = stageViewHeight();
        QPoint p = UiRig::center(divider);
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, p);
        for (int dy : {4, 12, 30, 60})
            QTest::mouseMove(rig.window, p + QPoint(0, dy));
        QVERIFY(rig.stage.isDraggingDivider());
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, p + QPoint(0, 60));
        QTRY_VERIFY(!rig.stage.isDraggingDivider());
        QCOMPARE(rig.stage.stageHeight(), before + 60);
        QTRY_VERIFY(stageViewHeight() > viewBefore + 50); // a interface acompanhou
        // toque: para cima (mais timeline)
        before = rig.stage.stageHeight();
        p = UiRig::center(divider);
        static QPointingDevice* touch = QTest::createTouchDevice();
        QTest::touchEvent(rig.window, touch).press(0, p, rig.window);
        for (int dy : {-5, -15, -40, -80}) {
            QTest::touchEvent(rig.window, touch).move(0, p + QPoint(0, dy), rig.window);
            QTest::qWait(30);
        }
        QTest::touchEvent(rig.window, touch).release(0, p + QPoint(0, -80), rig.window);
        QTRY_VERIFY(!rig.stage.isDraggingDivider());
        QCOMPARE(rig.stage.stageHeight(), before - 80);
        // caneta (stylus): para baixo. Injetada pelo caminho da PLATAFORMA (o mesmo de um driver de tablet), não por
        // sendEvent: assim vale o comportamento real do Qt (o divisor recebe a caneta e o Qt sintetiza mouse se ninguém
        // aceitar o evento de tablet).
#if FLIPPAD_TEST_QPA
        before = rig.stage.stageHeight();
        p = UiRig::center(divider);
        rig.penStroke({QPointF(p), QPointF(p + QPoint(0, 5)), QPointF(p + QPoint(0, 15)), QPointF(p + QPoint(0, 30)), QPointF(p + QPoint(0, 45))});
        QTRY_VERIFY(!rig.stage.isDraggingDivider());
        QCOMPARE(rig.stage.stageHeight(), before + 45);
#else
        qWarning("caneta no divisor NÃO testada: faltam os cabeçalhos privados do Qt (qt6-base-private-dev)");
#endif
        QCOMPARE(rig.controller.document()->frameAt(0).cels().size(), 0); // arrastar o divisor nunca desenha
        // e os mínimos são respeitados: arrastar muito para baixo para no mínimo da timeline (enquanto arrasta)...
        const int timelineBefore = rig.stage.timelineHeight();
        p = UiRig::center(divider);
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, p);
        for (int dy : {6, 20, 400, 2000})
            QTest::mouseMove(rig.window, p + QPoint(0, dy));
        QTRY_COMPARE(rig.stage.timelineHeight(), 200);
        QVERIFY(rig.stage.releaseCollapses()); // a aba avisa: "Solte para recolher"
        QTRY_VERIFY(rig.visibleItem("timelinePanel") && rig.visibleItem("timelinePanel")->height() > 100);
        // ...e soltar além do fim RECOLHE a timeline inteira (ateliê de papel, dez/2026): sobra a aba no divisor, que a
        // abre de novo na altura de antes do arrasto
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, p + QPoint(0, 2000));
        QTRY_VERIFY(rig.stage.isTimelineCollapsed());
        QCOMPARE(rig.stage.timelineHeight(), 0);
        QTRY_VERIFY(!rig.visibleItem("timelinePanel"));
        QVERIFY(rig.visibleItem("stageDivider"));
        QVERIFY(rig.click("timelinePullTab"));
        QTRY_VERIFY(!rig.stage.isTimelineCollapsed());
        QCOMPARE(rig.stage.timelineHeight(), timelineBefore);
        QTRY_VERIFY(rig.visibleItem("timelinePanel") && rig.visibleItem("timelinePanel")->height() > 100);
        // a posição fica nas preferências de interface
        QVERIFY(qAbs(UiPreferences(rig.dir.filePath(QStringLiteral("interface.ini"))).dividerRatio() - rig.stage.dividerRatio()) < 1e-9);
        // toque duplo volta ao padrão
        QTest::mouseDClick(rig.window, Qt::LeftButton, Qt::NoModifier, UiRig::center(divider));
        QTRY_COMPARE(rig.stage.dividerRatio(), UiPreferences::kDefaultDivider);
    }

    void fullscreenHidesTheTimelineAndComesBackWithTheSameFrameAndView()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QVERIFY(rig.click("nextFrameButton"));
        QCOMPARE(rig.controller.currentIndex(), 1);
        QVERIFY(rig.click("zoomInButton"));
        const double zoom = rig.stage.viewport()->zoom();
        const double stageBefore = rig.visibleItem("stageView")->height();
        QVERIFY(rig.click("fullscreenButton"));
        QTRY_VERIFY(rig.stage.isFullscreen());
        QTRY_VERIFY(!rig.visibleItem("timelinePanel"));
        QVERIFY(!rig.visibleItem("stageDivider"));
        QVERIFY(rig.visibleItem("stageView")->height() > stageBefore + 100);
        QVERIFY(rig.visibleItem("stagePlayButton")); // tocar/pausar continua à mão
        QCOMPARE(rig.controller.currentIndex(), 1);
        QTest::keyClick(rig.window, Qt::Key_Escape); // Esc também sai
        QTRY_VERIFY(!rig.stage.isFullscreen());
        QTRY_VERIFY(rig.visibleItem("timelinePanel"));
        QCOMPARE(rig.controller.currentIndex(), 1);          // o quadro selecionado
        QCOMPARE(rig.stage.viewport()->zoom(), zoom);        // e o zoom escolhido
        QTRY_VERIFY(qAbs(rig.visibleItem("stageView")->height() - stageBefore) < 1.0);
    }

    void undoAndRedoButtonsUseTheRealHistoryForStageAndTimelineAndCanBeHidden()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QQuickItem* undo = rig.visibleItem("undoButton");
        QQuickItem* redo = rig.visibleItem("redoButton");
        QVERIFY(undo && redo);
        QVERIFY(!undo->isEnabled() && !redo->isEnabled());
        rig.drag(rig.canvasPoint(200, 200), rig.canvasPoint(500, 260)); // desenho no Stage
        QTRY_VERIFY(undo->isEnabled());
        QVERIFY(rig.controller.document()->cel(rig.controller.currentFrameId(), rig.controller.currentLayerId()));
        const int frames = rig.controller.frameCount();
        rig.controller.addFrame(); // operação da timeline
        QCOMPARE(rig.controller.frameCount(), frames + 1);
        rig.clickAt(UiRig::center(undo)); // desfaz a timeline
        QTRY_COMPARE(rig.controller.frameCount(), frames);
        QVERIFY(redo->isEnabled());
        rig.clickAt(UiRig::center(undo)); // desfaz o traço (e o quadro extra, se o botão de adicionar existir)
        while (rig.controller.canUndo())
            rig.clickAt(UiRig::center(undo));
        QTRY_VERIFY(!rig.controller.document()->cel(rig.controller.document()->frameAt(0).id(), rig.controller.currentLayerId()));
        QVERIFY(!undo->isEnabled());
        rig.clickAt(UiRig::center(redo));
        QTRY_VERIFY(rig.controller.canUndo());
        // ocultar pelos ajustes
        QVERIFY(rig.click("settingsButton"));
        QVERIFY(rig.click("toggleUndoRedoButton"));
        QTRY_VERIFY(!rig.visibleItem("undoButton"));
        QVERIFY(!rig.visibleItem("redoButton"));
        QVERIFY(!rig.stage.showUndoRedo());
        QVERIFY(rig.click("toggleUndoRedoButton"));
        QTRY_VERIFY(rig.visibleItem("undoButton"));
    }

    void theTimecodeShowsHoursMinutesSecondsAndFrameAndCanBeHidden()
    {
        UiRig rig; // 12 fps
        QVERIFY(rig.window);
        QQuickItem* tc = rig.visibleItem("timecode");
        QVERIFY(tc);
        const auto text = [&] {
            for (QQuickItem* child : tc->childItems())
                if (child->property("text").isValid())
                    return child->property("text").toString();
            return QString();
        };
        QCOMPARE(text(), QStringLiteral("00:00:00:00"));
        QVERIFY(rig.click("nextFrameButton"));
        QVERIFY(rig.click("nextFrameButton"));
        QTRY_COMPARE(text(), QStringLiteral("00:00:00:02"));
        QVERIFY(rig.click("settingsButton"));
        QVERIFY(rig.click("toggleTimecodeButton"));
        QTRY_VERIFY(!rig.visibleItem("timecode"));
        QVERIFY(rig.click("toggleTimecodeButton"));
        QTRY_VERIFY(rig.visibleItem("timecode"));
    }

    void zoomButtonsAndTheHandToolChangeOnlyTheView()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QVERIFY(rig.stage.viewport()->autoFit());
        const double fit = rig.stage.viewport()->zoom();
        QVERIFY(rig.click("zoomInButton"));
        QTRY_VERIFY(rig.stage.viewport()->zoom() > fit);
        QVERIFY(rig.click("zoomOutButton"));
        QVERIFY(rig.click("zoomOutButton"));
        QTRY_VERIFY(rig.stage.viewport()->zoom() < fit);
        QVERIFY(rig.click("zoomFitButton"));
        QTRY_VERIFY(rig.stage.viewport()->autoFit());
        QVERIFY(rig.click("handToolButton"));
        QCOMPARE(rig.stage.tool(), QStringLiteral("hand"));
        const QPointF center = rig.stage.viewport()->view().center();
        rig.drag(rig.canvasPoint(480, 270), rig.canvasPoint(380, 220));
        QVERIFY(rig.stage.viewport()->view().center() != center);
        QCOMPARE(rig.controller.document()->frameAt(0).cels().size(), 0); // a mão nunca desenha
        QVERIFY(rig.click("brushButton"));
        QCOMPARE(rig.stage.tool(), QStringLiteral("pencil"));
    }

    void theMoveToolCarriesADrawingIntoTheBackstageAndUndoBringsItBack()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.drag(rig.canvasPoint(400, 270), rig.canvasPoint(560, 270));
        const CelPtr before = rig.controller.document()->cel(rig.controller.currentFrameId(), rig.controller.currentLayerId());
        QVERIFY(before);
        QVERIFY(rig.click("moveToolButton"));
        QCOMPARE(rig.stage.tool(), QStringLiteral("move"));
        rig.stage.viewport()->setView(0.25, QPointF(480, 270)); // longe: o Stage pequeno e muito Backstage visível
        QTest::qWait(30);
        const QPoint from = rig.canvasPoint(480, 270), to = rig.canvasPoint(480 - 1000, 270); // 1000 px para a esquerda
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(rig.window, (from + to) / 2);
        QTest::mouseMove(rig.window, to);
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, to);
        const CelPtr after = rig.controller.document()->cel(rig.controller.currentFrameId(), rig.controller.currentLayerId());
        QVERIFY(after && after.get() != before.get());
        QVERIFY2(after->bounds().right() < 0, "o desenho foi para o Backstage, à esquerda do quadro");
        QCOMPARE(rig.controller.undoText(), QStringLiteral("Mover desenho"));
        QVERIFY(rig.click("undoButton"));
        QTRY_COMPARE(rig.controller.document()->cel(rig.controller.currentFrameId(), rig.controller.currentLayerId()).get(), before.get());
    }

    void exportingFromTheInterfaceWritesOnlyTheStage()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.stage.viewport()->setView(0.3, QPointF(480, 270));
        QTest::qWait(30);
        rig.drag(rig.canvasPoint(-500, 100), rig.canvasPoint(-100, 100)); // só no Backstage
        QVERIFY(rig.controller.document()->cel(rig.controller.currentFrameId(), rig.controller.currentLayerId()));
        QVERIFY(rig.click("exportButton"));
        QTRY_VERIFY(rig.visibleItem("exportPanel"));
        QSignalSpy finished(&rig.exporter, &ExportController::finished);
        QVERIFY(rig.click("exportChoice_kind_image"));
        QVERIFY(rig.click("exportChoice_imageFormat_png"));
        QTRY_VERIFY(rig.exporter.info().value("canExport").toBool());
        QVERIFY(rig.click("startExportButton"));
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 20000); // pode terminar durante o próprio clique
        QVERIFY2(finished.first().at(0).toBool(), qPrintable(finished.first().at(1).toString()));
        const QString file = rig.exporter.lastPath();
        const QImage png(file);
        QCOMPARE(png.size(), QSize(960, 540)); // o tamanho do Stage
        for (int y = 0; y < png.height(); y += 3)
            for (int x = 0; x < png.width(); x += 3)
                QVERIFY2(png.pixelColor(x, y) == paperColor(), "o desenho do Backstage apareceu na exportação");
        QTRY_VERIFY(rig.visibleItem("exportStatus"));
    }

    void aStylusOnTheStageDrawsExactlyOneStrokeWithPressureThroughThePlatformPath()
    {
#if !FLIPPAD_TEST_QPA
        QSKIP("sem os cabeçalhos privados do Qt (qt6-base-private-dev): caneta pela plataforma não testada");
#endif
        UiRig rig;
        QVERIFY(rig.window);
        rig.penStroke({rig.canvasPoint(300, 200), rig.canvasPoint(360, 220), rig.canvasPoint(420, 240), rig.canvasPoint(480, 260)});
        const CelPtr cel = rig.controller.document()->cel(rig.controller.currentFrameId(), rig.controller.currentLayerId());
        QVERIFY(cel);
        QCOMPARE(cel->strokeCount(), qsizetype(1)); // nada de traço duplicado por mouse sintetizado
        const Stroke& st = cel->strokes().first();
        QVERIFY(qAbs(st.points.first().x - 300.f) < 1.5f && qAbs(st.points.first().y - 200.f) < 1.5f);
        QVERIFY(qAbs(st.points.first().pressure - 0.7f) < 0.01f); // a pressão da caneta chegou ao traço
        // a caneta também move o desenho no modo mover
        QVERIFY(rig.click("moveToolButton"));
        rig.penStroke({rig.canvasPoint(400, 230), rig.canvasPoint(420, 230), rig.canvasPoint(450, 230)});
        const CelPtr moved = rig.controller.document()->cel(rig.controller.currentFrameId(), rig.controller.currentLayerId());
        QVERIFY(moved.get() != cel.get());
        QVERIFY(qAbs(moved->bounds().left() - (cel->bounds().left() + 50)) <= 1); // ±1: os pontos da janela são inteiros
    }

    void paintingToolsInTheToolPanelSwitchTheEngine()
    {
        UiRig rig;
        QVERIFY(rig.click("smudgeButton"));
        QCOMPARE(rig.stage.tool(), QStringLiteral("smudge"));
        QCOMPARE(rig.controller.engine()->brush().tool, ToolType::Smudge);
        QVERIFY(rig.visibleItem("brushStrengthSlider")); // a intensidade só aparece na mistura
        QVERIFY(rig.click("eraserButton"));
        QCOMPARE(rig.controller.engine()->brush().tool, ToolType::Eraser);
        QVERIFY(!rig.visibleItem("brushStrengthSlider"));
        QVERIFY(rig.click("brushButton"));
        QCOMPARE(rig.controller.engine()->brush().tool, ToolType::Brush);
        // atalhos: S = misturar, [ e ] = tamanho
        const double size = rig.brushes.sizeControl()->value();
        QTest::keyClick(rig.window, Qt::Key_BracketRight);
        QVERIFY(rig.brushes.sizeControl()->value() > size);
        QTest::keyClick(rig.window, Qt::Key_BracketLeft);
        QTest::keyClick(rig.window, Qt::Key_BracketLeft);
        QVERIFY(rig.brushes.sizeControl()->value() < size);
        QTest::keyClick(rig.window, Qt::Key_S);
        QCOMPARE(rig.stage.tool(), QStringLiteral("smudge"));
        QTest::keyClick(rig.window, Qt::Key_B);
        QCOMPARE(rig.stage.tool(), QStringLiteral("pencil"));
    }

    void sizeAndOpacitySlidersTakeTapDragFineAndShowTheValue()
    {
        UiRig rig;
        QQuickItem* slider = rig.visibleItem("brushSizeSlider");
        QVERIFY(slider);
        QQuickItem* track = nullptr;
        for (QQuickItem* it : rig.visualItems())
            if (it->objectName() == QLatin1String("track") && slider->isAncestorOf(it))
                track = it;
        QVERIFY(track);
        const QPointF top = track->mapToScene(QPointF(track->width() / 2, 13)); // alto do trilho = maior valor
        const QPointF bottom = track->mapToScene(QPointF(track->width() / 2, track->height() - 13));
        // toque direto (clique) perto do topo: tamanho grande
        rig.clickAt(top.toPoint() + QPoint(0, 2));
        QVERIFY2(rig.brushes.sizeControl()->value() > 150, qPrintable(QString::number(rig.brushes.sizeControl()->value())));
        QCOMPARE(rig.controller.engine()->brush().width, float(rig.brushes.sizeControl()->value()));
        // o número na tela acompanha
        QQuickItem* text = nullptr;
        for (QQuickItem* it : rig.visualItems())
            if (it->objectName() == QLatin1String("valueText") && slider->isAncestorOf(it))
                text = it;
        QVERIFY(text);
        QCOMPARE(text->property("text").toString(), rig.brushes.sizeControl()->text());
        // arraste contínuo até embaixo, com a pré-visualização do pincel ligada durante o arraste
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, top.toPoint());
        QTest::mouseMove(rig.window, ((top + bottom) / 2).toPoint());
        QVERIFY(rig.canvas()->brushPreviewVisible());
        QTest::mouseMove(rig.window, bottom.toPoint());
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, bottom.toPoint());
        QTRY_VERIFY(!rig.canvas()->brushPreviewVisible());
        QVERIFY(rig.brushes.sizeControl()->value() < 1.5);
        // botão direito trava o ajuste fino: arrastar a trilha toda só anda 1/10
        rig.brushes.sizeControl()->setValue(20);
        const double before = rig.brushes.sizeControl()->position();
        QTest::mouseClick(rig.window, Qt::RightButton, Qt::NoModifier, ((top + bottom) / 2).toPoint());
        QVERIFY(rig.brushes.sizeControl()->isFineLocked());
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, bottom.toPoint());
        QTest::mouseMove(rig.window, ((top + bottom) / 2).toPoint());
        QTest::mouseMove(rig.window, top.toPoint());
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, top.toPoint());
        const double moved = rig.brushes.sizeControl()->position() - before;
        QVERIFY2(moved > 0.05 && moved < 0.15, qPrintable(QString::number(moved)));
        // dedo no controle de opacidade (toque direto perto da base)
        QQuickItem* opacity = rig.visibleItem("brushOpacitySlider");
        QVERIFY(opacity);
        const QPoint low = opacity->mapToScene(QPointF(opacity->width() / 2, opacity->height() - 14)).toPoint();
        rig.fingerStroke({low, low});
        QVERIFY2(rig.brushes.opacityControl()->value() < 0.1, qPrintable(QString::number(rig.brushes.opacityControl()->value())));
        QVERIFY(rig.controller.engine()->brush().opacity < 0.1f);
    }

    void theBrushLibraryPanelSelectsFavoritesAndCreatesPresets()
    {
        UiRig rig;
        QVERIFY(!rig.visibleItem("brushLibraryPanel"));
        QVERIFY(rig.click("presetButton"));
        QTRY_VERIFY(rig.visibleItem("brushLibraryPanel"));
        rig.settleMotion();
        QVERIFY(rig.click("pinceisPin")); // fixada na aba: escolher um pincel não dobra a biblioteca (ajustes em seguida)
        QVERIFY(rig.workspace.isPinned(QStringLiteral("pinceis")));
        rig.settleFrame();
        QVERIFY(rig.click("category_Mistura"));
        QTRY_VERIFY(rig.visibleItem("preset_flippad.arrasto"));
        rig.settleFrame();
        QVERIFY(rig.click("preset_flippad.arrasto"));
        QTRY_COMPARE(rig.brushes.presetId(), QStringLiteral("flippad.arrasto")); // a escolha roda logo depois do toque
        QCOMPARE(rig.stage.tool(), QStringLiteral("smudge"));
        QVERIFY(rig.click("category_Tinta"));
        QTRY_VERIFY(rig.visibleItem("preset_flippad.pena"));
        rig.settleFrame();
        QVERIFY(rig.click("preset_flippad.pena"));
        QTRY_COMPARE(rig.stage.tool(), QStringLiteral("pencil"));
        QCOMPARE(rig.controller.engine()->brush().shape, BrushShape::Chisel);
        // estrela = favoritar
        rig.settleFrame();
        QQuickItem* card = rig.visibleItem("preset_flippad.pena");
        QQuickItem* star = nullptr;
        for (QQuickItem* it : rig.visualItems())
            if (it->objectName() == QLatin1String("star") && card->isAncestorOf(it))
                star = it;
        QVERIFY(star);
        const bool was = rig.brushes.library().isFavorite(QStringLiteral("flippad.pena"));
        rig.clickAt(UiRig::center(star));
        QTRY_COMPARE(rig.brushes.library().isFavorite(QStringLiteral("flippad.pena")), !was);
        // criar predefinição com nome digitado
        rig.settleFrame();
        QQuickItem* name = rig.visibleItem("newPresetName");
        QVERIFY(name);
        UiRig::reveal(name);
        rig.clickAt(UiRig::center(name));
        typeText(rig.window, QStringLiteral("Pena fina"));
        QVERIFY(rig.click("savePresetButton"));
        QCOMPARE(rig.brushes.presetName(), QStringLiteral("Pena fina"));
        QVERIFY(rig.brushes.presetIsCustom());
        QTRY_VERIFY(rig.visibleItem("deletePresetButton"));
        QVERIFY(rig.click("exportPresetButton"));
        QCOMPARE(rig.brushes.importableFiles().size(), 1);
        QVERIFY(rig.click("deletePresetButton"));
        QTest::qWait(30);
        if (rig.visibleItem("confirmYes")) { // a versão PaperCraft pergunta antes: apagar um pincel não tem volta
            QVERIFY(rig.brushes.presetIsCustom());
            QVERIFY(rig.click("confirmYes"));
        }
        QTRY_VERIFY(!rig.brushes.presetIsCustom());
    }

    // Mega Update, Parte 2: a biblioteca nova pela interface — busca, prévias, coleções, duplicar, ponta de imagem,
    // liga/desliga, curva de pressão, linha viva e o balde com os 3 tipos.
    void theNewBrushLibraryWorksFromTheInterface()
    {
        UiRig rig;
        rig.workspace.setPinned(QStringLiteral("pinceis"), true); // fixada: continua aberta depois de escolher
        QVERIFY(rig.click("presetButton"));
        QTRY_VERIFY(rig.visibleItem("brushLibraryPanel"));
        rig.settleFrame();
        // as prévias do traço são desenhadas (não ficam vazias)
        QTRY_VERIFY(rig.visibleItem("presetPreview"));
        QQuickItem* preview = rig.visibleItem("presetPreview");
        QTRY_COMPARE(preview->property("status").toInt(), 1); // Image.Ready
        const QImage previewImage = BrushController::renderPreview(*rig.brushes.library().find("flippad.tinta"), QSize(180, 54), 0);
        int ink = 0;
        for (int y = 0; y < previewImage.height(); ++y)
            for (int x = 0; x < previewImage.width(); ++x)
                ink += qAlpha(previewImage.pixel(x, y)) > 100;
        QVERIFY(ink > 200);
        // busca na biblioteca inteira (sem acento)
        QQuickItem* search = rig.visibleItem("brushSearch");
        QVERIFY(search);
        rig.clickAt(UiRig::center(search));
        typeText(rig.window, QStringLiteral("aquarela"));
        QTRY_VERIFY(rig.visibleItem("preset_flippad.t.aquarela"));
        QVERIFY(!rig.visibleItem("preset_flippad.caneta"));
        search->setProperty("text", QString());
        QTRY_VERIFY(rig.visibleItem("category_Principais"));
        // escolher um pincel, duplicar, pôr numa coleção nova e achar a coleção como categoria
        QVERIFY(rig.click("category_Principais"));
        QTRY_VERIFY(rig.visibleItem("preset_flippad.lapis"));
        rig.settleFrame();
        QVERIFY(rig.click("preset_flippad.lapis"));
        QTRY_COMPARE(rig.brushes.presetId(), QStringLiteral("flippad.lapis"));
        QTRY_VERIFY(rig.visibleItem("presetDescription"));
        QVERIFY(rig.click("duplicatePresetButton"));
        QTRY_VERIFY(rig.brushes.presetIsCustom());
        QCOMPARE(rig.brushes.presetName(), QStringLiteral("Lápis (cópia)"));
        QQuickItem* collection = rig.visibleItem("newCollectionName");
        QVERIFY(collection);
        UiRig::reveal(collection);
        rig.clickAt(UiRig::center(collection));
        typeText(rig.window, QStringLiteral("Rascunhos"));
        QVERIFY(rig.click("createCollectionButton"));
        QTRY_COMPARE(rig.brushes.collections(), QStringList{"Rascunhos"});
        QCOMPARE(rig.brushes.presetCollections(), QStringList{"Rascunhos"});
        QTRY_VERIFY(rig.visibleItem("category_Rascunhos"));
        // ponta de imagem de fábrica: o pincel passa a carimbar a estrela
        QTRY_VERIFY(rig.visibleItem("tip_flippad.tip.estrela@1"));
        QVERIFY(rig.click("tip_flippad.tip.estrela@1"));
        QTRY_COMPARE(rig.brushes.tip(), QStringLiteral("flippad.tip.estrela@1"));
        QCOMPARE(rig.controller.engine()->brush().tip, QStringLiteral("flippad.tip.estrela@1"));
        // liga/desliga e curva de pressão chegam ao motor
        QVERIFY(rig.click("toggle_followPath"));
        QTRY_VERIFY(rig.controller.engine()->brush().followPath);
        QVERIFY(rig.click("curve_suave"));
        QTRY_COMPARE(rig.brushes.pressureCurve(), QStringLiteral("suave"));
        QVERIFY(!rig.controller.engine()->brush().linearPressure());
        // linha viva: escolher o modo mostra a prévia e os parâmetros; mexer num parâmetro vira "personalizada"
        QVERIFY(rig.click("lineMode_boil"));
        QTRY_COMPARE(rig.controller.engine()->brush().animation.mode, LineAnimation::LineBoil);
        QTRY_VERIFY(rig.visibleItem("linePreview"));
        QTRY_VERIFY(!rig.brushes.animationControls().isEmpty());
        auto* amount = qobject_cast<SliderControl*>(rig.brushes.animationControls().first().value<QObject*>());
        QVERIFY(amount);
        amount->press(0.9);
        amount->release();
        QTRY_COMPARE(rig.brushes.animationMode(), QStringLiteral("custom"));
        QVERIFY(std::abs(rig.controller.engine()->brush().animation.amount - 0.9f) < 0.02f);
        // e tudo fica guardado na biblioteca (reabrir o app traz igual)
        BrushLibrary reloaded;
        QString error;
        QVERIFY(reloaded.loadFile(rig.dir.filePath(QStringLiteral("pinceis/biblioteca.json")), &error));
        QCOMPARE(reloaded.collectionNames(), QStringList{"Rascunhos"});
        QVERIFY(reloaded.find(rig.brushes.presetId())->settings.followPath);
    }

    void theEffectPanelAnimatesTheLayerAndLineBoilReachesDrawings()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.drag(rig.canvasPoint(300, 200), rig.canvasPoint(500, 300));
        AnimationDocument* d = rig.controller.document();
        QVERIFY(rig.click("filtersButton"));
        QTRY_VERIFY(rig.visibleItem("filterPanel"));
        // um efeito animado (grupo "Animados") e um com chaves
        QVERIFY(rig.click("filterGroup_2"));
        QTRY_VERIFY(rig.visibleItem("filterType_pulse"));
        QVERIFY(rig.click("filterType_pulse"));
        QCOMPARE(rig.selection.filterTarget(), QStringLiteral("layer"));
        QVERIFY(rig.click("filterApplyButton"));
        QCOMPARE(rig.controller.undoText(), QStringLiteral("Efeito: Brilho pulsante"));
        QVERIFY(rig.click("filterGroup_0"));
        QTRY_VERIFY(rig.visibleItem("filterType_gaussian"));
        QVERIFY(rig.click("filterType_gaussian"));
        QVERIFY(rig.click("filterApplyButton"));
        QCOMPARE(d->layerAt(d->currentLayerIndex()).effects.size(), 2);
        QTRY_VERIFY(rig.visibleItem("effectEdit1"));
        QVERIFY(rig.click("effectEdit1"));
        QCOMPARE(rig.selection.editingEffect(), 1);
        QTRY_VERIFY(rig.visibleItem("keySection"));
        QVERIFY(rig.click("recordKeyButton"));
        QCOMPARE(rig.selection.filterKeys().size(), 1);
        rig.controller.selectFrame(2);
        QTRY_VERIFY(rig.visibleItem("key_0"));
        auto* radius = qobject_cast<SliderControl*>(rig.selection.filterControls().value(0).value<QObject*>());
        QVERIFY(radius);
        radius->press(0.8);
        radius->release();
        QTRY_COMPARE(rig.selection.filterKeys().size(), 2);
        QTRY_VERIFY(rig.item("ease_hold") && rig.item("ease_hold")->isEnabled()); // só vale com chave neste quadro
        QVERIFY(rig.click("ease_hold"));
        QCOMPARE(rig.selection.keyEase(), QStringLiteral("hold"));
        QVERIFY(rig.click("key_0"));
        QTRY_COMPARE(d->currentIndex(), 0);
        QVERIFY(rig.click("filterApplyButton"));
        QCOMPARE(rig.controller.undoText(), QStringLiteral("Editar efeito: Desfoque gaussiano"));
        const LayerEffect blur = d->layerAt(d->currentLayerIndex()).effects[1];
        QCOMPARE(blur.keys.size(), 2);
        QCOMPARE(blur.keys[1].ease, EffectKey::Ease::Hold);
        QVERIFY(effectAt(blur, 2).radius > effectAt(blur, 0).radius);
        QVERIFY(rig.click("filtersButton"));
        // linha viva do pincel aplicada ao desenho pronto e depois convertida em desenhos editáveis
        QVERIFY(rig.click("presetButton"));
        QTRY_VERIFY(rig.visibleItem("brushLibraryPanel"));
        rig.settleFrame();
        QVERIFY(rig.click("lineMode_boil"));
        QTRY_COMPARE(rig.brushes.animationMode(), QStringLiteral("boil"));
        QVERIFY(rig.click("applyLineButton"));
        QTRY_VERIFY(d->cel(d->frameAt(0).id(), d->currentLayerId())->isAnimated());
        QCOMPARE(rig.controller.undoText(), QStringLiteral("Aplicar linha viva"));
        QTRY_VERIFY(rig.visibleItem("lineStatus"));
        QVERIFY(rig.click("convertLineButton"));
        QTRY_VERIFY(!d->cel(d->frameAt(0).id(), d->currentLayerId())->isAnimated());
        QCOMPARE(rig.controller.undoText(), QStringLiteral("Converter linha viva em desenhos"));
    }

    void theBucketToolFillsWithItsThreeTypes()
    {
        UiRig rig;
        // um círculo com uma falha de 3 px numa camada; o balde "fecha falhas" não vaza, o normal vaza
        rig.controller.setBrushWidth(4);
        rig.brushes.setColor(QColor(Qt::black));
        QVERIFY(rig.click("bucketToolButton"));
        QTRY_COMPARE(rig.stage.tool(), QStringLiteral("bucket"));
        QTRY_VERIFY(rig.visibleItem("bucketOptions"));
        QVERIFY(rig.click("fillMode_gaps"));
        QCOMPARE(rig.brushes.fillMode(), QStringLiteral("gaps"));
        QTRY_VERIFY(rig.visibleItem("fillGapSlider"));
        QVERIFY(rig.click("fillMode_all"));
        QCOMPARE(rig.brushes.fillMode(), QStringLiteral("all"));
        QVERIFY(!rig.visibleItem("fillGapSlider"));
        // tocar no Stage com o balde preenche a camada atual (vazia = tudo)
        rig.brushes.setColor(QColor(30, 160, 60));
        rig.clickAt(rig.canvasPoint(400, 300));
        QTRY_VERIFY(rig.controller.document()->cel(rig.controller.document()->currentFrameId(), rig.controller.document()->currentLayerId()));
        QCOMPARE(rig.controller.undoText(), QStringLiteral("Preenchimento"));
    }

    void theColorPanelWheelHexAndEyedropper()
    {
        UiRig rig;
        rig.controller.setBrushWidth(20); // um traço vermelho para o conta-gotas (antes de abrir o painel, que cobre o Stage)
        rig.brushes.setColor(QColor("#E8453C"));
        rig.drag(rig.canvasPoint(300, 270), rig.canvasPoint(600, 270));
        QVERIFY(rig.click("currentColor"));
        QTRY_VERIFY(rig.visibleItem("colorPanel"));
        QQuickItem* wheel = rig.visibleItem("colorWheel");
        QVERIFY(wheel);
        QTest::qWait(50);
        // anel, à direita do centro = matiz 0.25 (verde-amarelado); topo = vermelho
        const double side = qMin(wheel->width(), wheel->height());
        const QPointF c(wheel->width() / 2, wheel->height() / 2);
        const QPoint ringRight = wheel->mapToScene(c + QPointF(side * 0.45, 0)).toPoint();
        rig.clickAt(ringRight);
        QVERIFY2(std::abs(rig.brushes.hue() - 0.25) < 0.02, qPrintable(QString::number(rig.brushes.hue())));
        // canto superior direito do quadrado = cor pura e clara (saturação e brilho máximos)
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, wheel->mapToScene(c).toPoint());
        QTest::mouseMove(rig.window, wheel->mapToScene(c + QPointF(side, -side)).toPoint()); // arrastar para fora fica no limite
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, wheel->mapToScene(c + QPointF(side, -side)).toPoint());
        QVERIFY(rig.brushes.saturation() > 0.99 && rig.brushes.brightness() > 0.99);
        QCOMPARE(rig.controller.engine()->brush().color, rig.brushes.color());
        // código hexadecimal
        QQuickItem* hex = rig.visibleItem("hexInput");
        QVERIFY(hex);
        rig.clickAt(UiRig::center(hex));
        QTest::keyClick(rig.window, Qt::Key_A, Qt::ControlModifier); // seleciona tudo e digita por cima
        typeText(rig.window, QStringLiteral("8A5A3C"));
        QTest::keyClick(rig.window, Qt::Key_Return);
        QCOMPARE(rig.brushes.color(), QColor("#8A5A3C"));
        rig.brushes.setColor(QColor("#123456")); // o campo continua acompanhando a cor
        QCOMPARE(hex->property("text").toString(), QStringLiteral("#123456"));
        // conta-gotas: botão do painel (fecha o painel), toque no desenho, volta ao pincel
        rig.brushes.setColor(Qt::black);
        QVERIFY(rig.click("eyedropperButton"));
        QCOMPARE(rig.stage.tool(), QStringLiteral("eyedropper"));
        QTRY_VERIFY(!rig.visibleItem("colorPanel"));
        const int steps = rig.controller.undoStack()->count();
        rig.clickAt(rig.canvasPoint(450, 270));
        QCOMPARE(rig.brushes.color(), QColor("#E8453C"));
        QCOMPARE(rig.stage.tool(), QStringLiteral("pencil"));
        QCOMPARE(rig.controller.undoStack()->count(), steps); // o conta-gotas não desenha
    }

    void draggingASwatchOntoTheDrawingFillsWithMouseAndFinger()
    {
        UiRig rig;
        rig.controller.setBrushWidth(4);
        rig.brushes.setColor(Qt::black);
        const QList<QPointF> box{{300, 150}, {600, 150}, {600, 400}, {300, 400}, {300, 150}};
        for (int i = 0; i + 1 < box.size(); ++i)
            rig.drag(rig.canvasPoint(box[i].x(), box[i].y()), rig.canvasPoint(box[i + 1].x(), box[i + 1].y()));
        const int steps = rig.controller.undoStack()->count();
        // a cor ATUAL (amostra do painel): vermelho, arrastada com o mouse até dentro do quadrado
        rig.brushes.setColor(QColor("#E8453C"));
        QQuickItem* red = rig.visibleItem("currentColor");
        QVERIFY(red);
        const QPoint from = UiRig::center(red);
        const QPoint to = rig.canvasPoint(450, 270);
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, from);
        for (int i = 1; i <= 10; ++i) {
            QTest::mouseMove(rig.window, from + (to - from) * i / 10);
            QTest::qWait(10);
        }
        QVERIFY(rig.brushes.colorDragActive());
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, to);
        QTRY_COMPARE(rig.controller.undoStack()->count(), steps + 1);
        QCOMPARE(rig.controller.undoStack()->undoText(), QStringLiteral("Preenchimento"));
        QImage frame = rig.controller.renderer()->composeFrame(rig.controller.currentFrameId());
        QCOMPARE(frame.pixelColor(450, 270), QColor("#E8453C"));
        QVERIFY(frame.pixelColor(200, 270) != QColor("#E8453C"));
        QCOMPARE(rig.cel(rig.controller.currentIndex(), 2)->strokeCount(), qsizetype(5)); // 4 lados + 1 preenchimento
        // com o dedo, arrastando a cor ATUAL (amostra do cabeçalho do painel): amarelo
        rig.brushes.setColor(QColor("#FFC107"));
        QQuickItem* current = rig.visibleItem("currentColor");
        QVERIFY(current);
        QList<QPoint> path;
        for (int i = 0; i <= 10; ++i)
            path << UiRig::center(current) + (to - UiRig::center(current)) * i / 10;
        rig.fingerStroke(path);
        QTRY_COMPARE(rig.controller.undoStack()->count(), steps + 2);
        frame = rig.controller.renderer()->composeFrame(rig.controller.currentFrameId());
        QCOMPARE(frame.pixelColor(450, 270), QColor("#FFC107"));
        // soltar fora do desenho não faz nada
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(rig.window, from + QPoint(0, 40));
        QTest::mouseMove(rig.window, from + QPoint(5, 80));
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, from + QPoint(5, 80));
        QCOMPARE(rig.controller.undoStack()->count(), steps + 2);
        QVERIFY(!rig.brushes.colorDragActive());
    }

    void aFingerPaintsWithATexturedBrushAndSmudgesOnTheRealCanvas()
    {
        UiRig rig;
        rig.brushes.selectPreset(QStringLiteral("flippad.guache"));
        rig.brushes.setColor(QColor("#1F63FF"));
        rig.fingerStroke({rig.canvasPoint(300, 270), rig.canvasPoint(380, 270), rig.canvasPoint(460, 270), rig.canvasPoint(540, 270)});
        CelPtr cel = rig.cel(rig.controller.currentIndex(), 2);
        QVERIFY(cel);
        QCOMPARE(cel->strokeCount(), qsizetype(1));
        QCOMPARE(cel->strokes().first().brush.engine, BrushEngine::Dab);
        QCOMPARE(cel->strokes().first().points.first().pressure, 1.f); // dedo: pressão cheia
        QImage frame = rig.controller.renderer()->composeFrame(rig.controller.currentFrameId());
        QVERIFY(frame.pixelColor(420, 270).blue() > 200);
        // misturar com o dedo: puxa a tinta para baixo, um passo de desfazer
        QVERIFY(rig.click("smudgeButton"));
        rig.fingerStroke({rig.canvasPoint(420, 270), rig.canvasPoint(420, 285), rig.canvasPoint(420, 300), rig.canvasPoint(420, 315)});
        cel = rig.cel(rig.controller.currentIndex(), 2);
        QCOMPARE(cel->strokeCount(), qsizetype(2));
        QCOMPARE(rig.controller.undoStack()->undoText(), QStringLiteral("Mistura"));
        frame = rig.controller.renderer()->composeFrame(rig.controller.currentFrameId());
        QVERIFY(frame.pixelColor(420, 300).blue() > frame.pixelColor(420, 300).red()); // a tinta chegou lá
        QVERIFY(rig.click("undoButton"));
        QCOMPARE(rig.cel(rig.controller.currentIndex(), 2)->strokeCount(), qsizetype(1));
    }

    void stylusPressureChangesTheDabBrushThroughThePlatformPath()
    {
#if !FLIPPAD_TEST_QPA
        QSKIP("sem os cabeçalhos privados do Qt (qt6-base-private-dev): caneta pela plataforma não testada");
#endif
        UiRig rig;
        rig.brushes.selectPreset(QStringLiteral("flippad.nanquim"));
        rig.brushes.sizeControl()->setValue(30);
        emit rig.brushes.sizeControl()->edited(30);
        rig.penStroke({rig.canvasPoint(200, 300), rig.canvasPoint(300, 300), rig.canvasPoint(400, 300), rig.canvasPoint(500, 300),
                       rig.canvasPoint(600, 300), rig.canvasPoint(700, 300)},
                      {0.1, 0.2, 0.4, 0.6, 0.8, 1.0});
        const CelPtr cel = rig.cel(rig.controller.currentIndex(), 2);
        QVERIFY(cel);
        QCOMPARE(cel->strokeCount(), qsizetype(1));
        const Stroke& st = cel->strokes().first();
        QCOMPARE(st.brush.engine, BrushEngine::Dab);
        QVERIFY(st.points.first().pressure < 0.2f && st.points.last().pressure > 0.9f);
        // a espessura acompanha a pressão: o traço é mais alto no fim do que no começo
        const QImage frame = rig.controller.renderer()->composeFrame(rig.controller.currentFrameId());
        const auto thickness = [&](int x) {
            int n = 0;
            for (int y = 260; y < 340; ++y)
                n += frame.pixelColor(x, y).lightness() < 128 ? 1 : 0;
            return n;
        };
        QVERIFY2(thickness(650) > thickness(260) + 6, qPrintable(QStringLiteral("%1 x %2").arg(thickness(260)).arg(thickness(650))));
    }

    // ============================================================================================ timeline (fase 4)
    void theTimelineShowsRulerLayerRowsTicksAndPlayhead()
    {
        UiRig rig;
        QQuickItem* list = rig.item("timelineList");
        QQuickItem* rows = rig.item("timelineLayerRows");
        QVERIFY(list && rows);
        QCOMPARE(rows->property("count").toInt(), rig.controller.layerCount()); // uma linha por camada
        QCOMPARE(list->property("count").toInt(), rig.controller.document()->totalHoldCount());
        // exposição: o quadro 2 passa a ocupar 3 colunas (ticks)
        rig.timeline.clickFrame(1);
        rig.timeline.setSelectionHold(3);
        QTRY_COMPARE(list->property("count").toInt(), 5);
        rig.settleFrame();
        // régua: tocar leva o playhead (o quadro atual) até lá
        rig.clickAt(rig.rulerPoint(2));
        QCOMPARE(rig.controller.currentIndex(), 2);
        QQuickItem* playhead = rig.item("playhead");
        QQuickItem* box = rig.item("currentFrameBox");
        QTRY_COMPARE(playhead->x(), rig.timeline.frameX(2) - list->property("contentX").toDouble() - 1);
        QCOMPARE(box->width(), rig.timeline.frameWidth(2));
        // arrastar na régua: o playhead acompanha
        rig.dragSlowly(rig.rulerPoint(0), rig.rulerPoint(1));
        QCOMPARE(rig.controller.currentIndex(), 1);
        QCOMPARE(box->width(), rig.timeline.frameWidth(1)); // a moldura do quadro atual tem a largura da exposição
        QVERIFY(rig.item("selectionLabel")->property("text").toString().startsWith(QStringLiteral("Quadro 2")));
    }

    void cellsSelectWithClickShiftCtrlAndMouseDragAndPickTheLayer()
    {
        UiRig rig;
        rig.controller.addFrame();
        rig.controller.addFrame(); // 5 quadros
        rig.settleFrame();
        rig.clickAt(rig.cellPoint(1, 3)); // linha de baixo = Fundo
        QCOMPARE(rig.controller.currentIndex(), 1);
        QCOMPARE(rig.controller.currentLayerId(), qulonglong(rig.controller.document()->layerAt(0).id));
        rig.clickWith(rig.cellPoint(3, 0), Qt::ShiftModifier);
        QCOMPARE(rig.timeline.selection()->indexes(), (QList<int>{1, 2, 3}));
        rig.clickWith(rig.cellPoint(2, 0), Qt::ControlModifier);
        QCOMPARE(rig.timeline.selection()->indexes(), (QList<int>{1, 3}));
        // arrastar com o mouse sobre a sequência
        rig.dragSlowly(rig.cellPoint(0, 1), rig.cellPoint(4, 1));
        QCOMPARE(rig.timeline.selection()->indexes(), (QList<int>{0, 1, 2, 3, 4}));
        QCOMPARE(rig.controller.currentLayerId(), qulonglong(rig.controller.document()->layerAt(2).id)); // linha 1 = Personagem
        QVERIFY(rig.item("selectionLabel")->property("text").toString().contains(QStringLiteral("(5)")));
    }

    void toolbarAndShortcutsRunBatchOperationsAsSingleUndoSteps()
    {
        UiRig rig;
        rig.controller.setBrushWidth(12);
        rig.drag(rig.canvasPoint(200, 270), rig.canvasPoint(700, 270)); // desenho no quadro 1
        rig.settleFrame();
        rig.clickAt(rig.cellPoint(0, 1));
        rig.clickWith(rig.cellPoint(1, 1), Qt::ShiftModifier); // seleção: 1 e 2
        QVERIFY(rig.click("duplicateFrameButton"));
        QCOMPARE(rig.controller.frameCount(), 5);
        QCOMPARE(rig.timeline.selection()->indexes(), (QList<int>{2, 3}));
        QVERIFY(rig.click("undoButton")); // UM passo desfaz a duplicação dos dois
        QCOMPARE(rig.controller.frameCount(), 3);
        QVERIFY(rig.click("redoButton"));
        QCOMPARE(rig.controller.frameCount(), 5);
        // copiar e colar pelo teclado
        rig.timeline.selectRange(0, 1);
        QTest::keyClick(rig.window, Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(rig.timeline.clipboardCount(), 2);
        QTest::keyClick(rig.window, Qt::Key_End);
        QCOMPARE(rig.controller.currentIndex(), 4);
        QTest::keyClick(rig.window, Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(rig.controller.frameCount(), 7);
        QCOMPARE(rig.timeline.selection()->indexes(), (QList<int>{5, 6}));
        // Delete apaga a seleção, Ctrl+A seleciona tudo, Shift+→ estende, Alt+← move
        QTest::keyClick(rig.window, Qt::Key_Delete);
        QCOMPARE(rig.controller.frameCount(), 5);
        QTest::keyClick(rig.window, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(rig.timeline.selectionCount(), 5);
        QTest::keyClick(rig.window, Qt::Key_Home);
        QTest::keyClick(rig.window, Qt::Key_Right, Qt::ShiftModifier);
        QCOMPARE(rig.timeline.selection()->indexes(), (QList<int>{0, 1}));
        const qulonglong first = rig.controller.document()->frameAt(0).id();
        QTest::keyClick(rig.window, Qt::Key_Right, Qt::AltModifier);
        QCOMPARE(qulonglong(rig.controller.document()->frameAt(1).id()), first);
        // exposição pelos botões e pelo teclado
        QVERIFY(rig.click("holdPlusButton"));
        QTest::keyClick(rig.window, Qt::Key_Plus);
        QCOMPARE(rig.controller.document()->frameAt(1).holdCount(), 3);
        QCOMPARE(rig.item("holdText")->property("text").toString(), QStringLiteral("×3"));
        QTest::keyClick(rig.window, Qt::Key_Minus);
        QCOMPARE(rig.controller.document()->frameAt(1).holdCount(), 2);
        // espelhar e limpar (camada atual) pelos botões
        rig.timeline.clickFrame(1);
        const CelPtr before = rig.cel(1, 2);
        QVERIFY(before);
        QVERIFY(rig.click("flipHorizontalButton"));
        QVERIFY(rig.cel(1, 2) != before);
        QCOMPARE(rig.controller.undoStack()->undoText(), QStringLiteral("Espelhar na horizontal"));
        QVERIFY(rig.click("flipVerticalButton"));
        QVERIFY(rig.click("clearFramesButton"));
        QVERIFY(!rig.cel(1, 2));
        QVERIFY(rig.click("contentScopeButton"));
        QCOMPARE(rig.timeline.contentScope(), QStringLiteral("all"));
        // recortar + colar pelos botões
        QVERIFY(rig.click("cutFramesButton"));
        QCOMPARE(rig.controller.frameCount(), 4);
        QVERIFY(rig.click("pasteFramesButton"));
        QCOMPARE(rig.controller.frameCount(), 5);
        QVERIFY(rig.click("copyFramesButton"));
    }

    void draggingTheBlueStripMovesTheSelectionAndTheOrangeHandleSetsTheExposure()
    {
        UiRig rig;
        rig.controller.addFrame();
        rig.controller.addFrame(); // 5
        rig.settleFrame();
        const QList<FrameId> ids{rig.controller.document()->frameAt(0).id(), rig.controller.document()->frameAt(1).id()};
        rig.timeline.selectRange(0, 1);
        rig.settleFrame();
        QQuickItem* strip = rig.item("timelineMoveStrip");
        QQuickItem* list = rig.item("timelineList");
        const double cx = list->property("contentX").toDouble();
        const QPoint from = strip->mapToScene(QPointF(rig.timeline.frameX(0) + 10 - cx, strip->height() / 2)).toPoint();
        const QPoint to = strip->mapToScene(QPointF(rig.timeline.frameX(4) + rig.timeline.frameWidth(4) - 3 - cx, strip->height() / 2)).toPoint();
        const int steps = rig.controller.undoStack()->count();
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, from);
        for (int i = 1; i <= 10; ++i) {
            QTest::mouseMove(rig.window, from + (to - from) * i / 10);
            QTest::qWait(5);
        }
        QTRY_VERIFY(rig.item("dropMarker")->isVisible()); // o lugar onde vão entrar aparece
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, to);
        QTest::qWait(10);
        QCOMPARE(rig.controller.document()->frameAt(3).id(), ids[0]); // foram para o fim
        QCOMPARE(rig.controller.document()->frameAt(4).id(), ids[1]);
        QCOMPARE(rig.controller.undoStack()->count(), steps + 1);
        QVERIFY(!rig.item("dropMarker")->isVisible());

        // alça laranja: arrastar 2 colunas para a direita = exposição 3, num só passo
        rig.timeline.clickFrame(1);
        rig.settleFrame();
        QQuickItem* handle = rig.item("holdHandle");
        QVERIFY(handle && handle->isVisible());
        const QPoint h0 = UiRig::center(handle);
        const int before = rig.controller.undoStack()->count();
        rig.dragSlowly(h0, h0 + QPoint(int(2 * rig.timeline.cellWidth()), 0), 12);
        QCOMPARE(rig.controller.document()->frameAt(1).holdCount(), 3);
        QCOMPARE(rig.controller.undoStack()->count(), before + 1);
        QCOMPARE(rig.controller.undoStack()->undoText(), QStringLiteral("Ajustar exposição"));
    }

    void zoomScrollFitAndCenterTheTimeline()
    {
        UiRig rig;
        for (int i = 0; i < 40; ++i)
            rig.controller.addFrame();
        rig.settleFrame();
        QQuickItem* list = rig.item("timelineList");
        const double w0 = rig.timeline.cellWidth();
        if (!rig.visibleItem("timelineViewPanel")) QVERIFY(rig.click("timelineViewButton")); // fase 9: ajustes de vista num painel
        QVERIFY(rig.click("timelineZoomInButton"));
        QVERIFY(rig.timeline.cellWidth() > w0);
        if (!rig.visibleItem("timelineViewPanel")) QVERIFY(rig.click("timelineViewButton")); // fase 9: ajustes de vista num painel
        QVERIFY(rig.click("timelineZoomOutButton"));
        QVERIFY(std::abs(rig.timeline.cellWidth() - w0) < 1e-6);
        // Ctrl + roda = zoom; roda = rolar
        const QPoint mid = UiRig::center(rig.item("timelineCells"));
        rig.wheel(mid, 120, Qt::ControlModifier);
        QTRY_VERIFY(rig.timeline.cellWidth() > w0);
        rig.timeline.setCellWidth(w0);
        list->setProperty("contentX", 0);
        rig.settleFrame();
        rig.wheel(mid, -120, Qt::NoModifier);
        QTRY_VERIFY(list->property("contentX").toDouble() > 0);
        // barra de navegação: arrastar o polegar até o fim
        QQuickItem* bar = rig.item("timelineScrollbar");
        QVERIFY(bar->isVisible());
        rig.dragSlowly(UiRig::center(rig.item("timelineScrollThumb")), bar->mapToScene(QPointF(bar->width() + 200, bar->height() / 2)).toPoint());
        QTRY_VERIFY(list->property("contentX").toDouble() > list->property("contentWidth").toDouble() - list->width() - 2);
        // centralizar o playhead
        rig.timeline.scrubTo(20);
        list->setProperty("contentX", 0);
        if (!rig.visibleItem("timelineViewPanel")) QVERIFY(rig.click("timelineViewButton")); // fase 9: ajustes de vista num painel
        QVERIFY(rig.click("centerPlayheadButton"));
        QCOMPARE(list->property("contentX").toDouble(), rig.timeline.centeredContentX(20, list->width()));
        // ajustar tudo à vista
        if (!rig.visibleItem("timelineViewPanel")) QVERIFY(rig.click("timelineViewButton")); // fase 9: ajustes de vista num painel
        QVERIFY(rig.click("timelineFitButton"));
        rig.settleFrame();
        QVERIFY(list->property("contentWidth").toDouble() <= list->width() + 1);
        // escolher um quadro fora da vista rola até ele
        rig.timeline.setCellWidth(60);
        list->setProperty("contentX", 0);
        rig.controller.selectFrame(39);
        QTRY_VERIFY(list->property("contentX").toDouble() > 0);
    }

    void fingersScrollPinchAndSelectInSelectMode()
    {
        UiRig rig;
        for (int i = 0; i < 30; ++i)
            rig.controller.addFrame();
        rig.timeline.setCellWidth(56);
        rig.settleFrame();
        QQuickItem* list = rig.item("timelineList");
        list->setProperty("contentX", 0);
        const QPoint a = rig.cellPoint(6, 1);
        rig.fingerStroke({a, a - QPoint(60, 0), a - QPoint(120, 0), a - QPoint(180, 0)});
        QVERIFY2(list->property("contentX").toDouble() > 60, "o dedo rola a timeline");
        const int selected = rig.timeline.selectionCount();
        QCOMPARE(selected, 1); // e não seleciona
        // pinça: abrir os dedos aumenta o zoom temporal
        static QPointingDevice* touch = QTest::createTouchDevice();
        const QPoint c = UiRig::center(rig.item("timelineCells"));
        const double w0 = rig.timeline.cellWidth();
        QTest::touchEvent(rig.window, touch).press(0, c - QPoint(30, 0), rig.window).press(1, c + QPoint(30, 0), rig.window);
        QTest::qWait(20);
        for (int i = 1; i <= 6; ++i) {
            QTest::touchEvent(rig.window, touch).move(0, c - QPoint(30 + i * 15, 0), rig.window).move(1, c + QPoint(30 + i * 15, 0), rig.window);
            QTest::qWait(20);
        }
        QTest::touchEvent(rig.window, touch).release(0, c - QPoint(120, 0), rig.window).release(1, c + QPoint(120, 0), rig.window);
        QTest::qWait(20);
        QVERIFY2(rig.timeline.cellWidth() > w0 * 1.3, qPrintable(QString::number(rig.timeline.cellWidth())));
        // modo seleção: o mesmo arraste seleciona
        rig.timeline.setCellWidth(56);
        list->setProperty("contentX", 0);
        rig.settleFrame();
        QVERIFY(rig.click("selectModeButton"));
        rig.fingerStroke({rig.cellPoint(1, 1), rig.cellPoint(2, 1), rig.cellPoint(3, 1), rig.cellPoint(4, 1)});
        QCOMPARE(rig.timeline.selection()->indexes(), (QList<int>{1, 2, 3, 4}));
    }

    void onionPanelPlaybackModesAndLayerExtras()
    {
        UiRig rig;
        QVERIFY(rig.click("onionSettingsButton"));
        QTRY_VERIFY(rig.visibleItem("onionPanel"));
        QVERIFY(rig.click("onionEnableButton"));
        QVERIFY(rig.controller.onionSkin());
        QVERIFY(rig.click("onionBeforePlus"));
        QVERIFY(rig.click("onionAfterMinus"));
        QVERIFY(rig.click("onionTintButton"));
        QCOMPARE(rig.timeline.onionBefore(), 2);
        QCOMPARE(rig.timeline.onionAfter(), 0);
        QCOMPARE(rig.canvas()->onionBefore(), 2); // a vista recebeu
        QCOMPARE(rig.canvas()->onionAfter(), 0);
        QVERIFY(rig.canvas()->onionTint());
        QVERIFY(rig.click("onionSettingsButton"));
        // modos de reprodução
        QVERIFY(rig.click("playModePingPong"));
        QCOMPARE(rig.controller.document()->playbackMode(), PlaybackMode::PingPong);
        QVERIFY(rig.click("playModeOneShot"));
        QCOMPARE(rig.controller.document()->playbackMode(), PlaybackMode::OneShot);
        // camadas: mesclagem, duplicar, combinar
        const int layers = rig.controller.layerCount();
        QVERIFY(rig.click("blendButton"));
        QTRY_VERIFY(rig.visibleItem("blend_multiply"));
        QVERIFY(rig.click("blend_multiply"));
        QCOMPARE(rig.controller.document()->layerAt(rig.controller.currentLayerIndex()).blend, LayerBlend::Multiply);
        QVERIFY(rig.click("duplicateLayerButton"));
        QCOMPARE(rig.controller.layerCount(), layers + 1);
        QCOMPARE(rig.controller.document()->layerAt(rig.controller.currentLayerIndex()).blend, LayerBlend::Multiply);
        QVERIFY(rig.click("mergeLayerButton"));
        QCOMPARE(rig.controller.layerCount(), layers);
        QVERIFY(rig.click("undoButton"));
        QCOMPARE(rig.controller.layerCount(), layers + 1);
    }

    // ------------------------------------------------------------------------ V.3 fase 5: seleção, transformação, filtros
    void selectingAndTransformingOnTheRealCanvasIsOneUndoStep()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.drag(rig.canvasPoint(300, 200), rig.canvasPoint(420, 200)); // um traço
        rig.drag(rig.canvasPoint(600, 400), rig.canvasPoint(700, 400)); // outro, fora da seleção
        AnimationDocument* d = rig.controller.document();
        const LayerId layer = d->currentLayerId();
        const QRect area = rig.controller.engine()->workspaceRect();
        const auto alpha = [&](QPoint p) {
            const CelRaster r = rig.controller.engine()->celRaster(d->currentFrameId(), layer);
            return r.rect().contains(p) ? qAlpha(r.image.pixel(p - r.origin)) : 0;
        };
        QVERIFY(alpha(QPoint(360, 200)) > 200);
        QVERIFY(rig.click("selectToolButton"));
        QCOMPARE(rig.stage.tool(), QStringLiteral("select"));
        QTRY_VERIFY(rig.item("editBar") && rig.item("editBar")->isVisible());
        QVERIFY(rig.click("selRectButton"));
        rig.drag(rig.canvasPoint(250, 150), rig.canvasPoint(480, 260)); // retângulo em volta do primeiro traço
        QVERIFY(rig.selection.hasSelection());
        QVERIFY(rig.selection.mask().bounds().contains(QRect(300, 195, 120, 10)));
        QVERIFY(rig.click("selTransformButton"));
        QVERIFY(rig.selection.transforming());
        QTRY_VERIFY(rig.item("transformConfirmButton") && rig.item("transformConfirmButton")->isVisible());
        const int steps = rig.controller.undoStack()->count();
        // ajuste fino pelo teclado: 3 px para a direita e 10 para baixo (as setas não trocam de quadro agora)
        const int frame = rig.controller.currentIndex();
        QTest::keyClick(rig.window, Qt::Key_Right);
        QTest::keyClick(rig.window, Qt::Key_Right);
        QTest::keyClick(rig.window, Qt::Key_Right);
        QTest::keyClick(rig.window, Qt::Key_Down, Qt::ShiftModifier);
        QCOMPARE(rig.controller.currentIndex(), frame);
        QCOMPARE(rig.selection.transformState().translate, QPointF(3, 10));
        QCOMPARE(rig.controller.undoStack()->count(), steps); // nada gravado ainda
        QTest::keyClick(rig.window, Qt::Key_Return);
        QVERIFY(!rig.selection.transforming());
        QCOMPARE(rig.controller.undoText(), QStringLiteral("Transformar"));
        QCOMPARE(rig.controller.undoStack()->count(), steps + 1);
        QVERIFY(alpha(QPoint(363, 210)) > 200);
        QCOMPARE(alpha(QPoint(360, 196)), 0);
        QVERIFY(alpha(QPoint(650, 400)) > 200); // o de fora ficou
        QVERIFY(area.contains(QPoint(363, 210)));
        // girar pela alça da tela; Esc cancela sem gravar
        QVERIFY(rig.click("selTransformButton"));
        const QPolygonF q = rig.selection.transformState().quad();
        const QPointF topMid = (q[0] + q[1]) / 2;
        const QPoint handle = rig.canvasPoint(topMid.x(), topMid.y()) - QPoint(0, int(StageViewport::kRotateOffset));
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, handle);
        QTest::mouseMove(rig.window, handle + QPoint(60, 20));
        QTest::mouseMove(rig.window, handle + QPoint(120, 60));
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, handle + QPoint(120, 60));
        QVERIFY2(rig.selection.transformState().rotation > 5, qPrintable(QString::number(rig.selection.transformState().rotation)));
        QVERIFY(rig.controller.renderer()->hasPreviewOverride());
        QTest::keyClick(rig.window, Qt::Key_Escape);
        QVERIFY(!rig.selection.transforming());
        QVERIFY(!rig.controller.renderer()->hasPreviewOverride());
        QCOMPARE(rig.controller.undoStack()->count(), steps + 1);
        // botões da barra: espelhar e confirmar
        QVERIFY(rig.click("selTransformButton"));
        QVERIFY(rig.click("flipHButton"));
        QVERIFY(rig.selection.transformState().flipH);
        QVERIFY(rig.click("transformConfirmButton"));
        QCOMPARE(rig.controller.undoStack()->count(), steps + 2);
        // atalhos de seleção
        QTest::keyClick(rig.window, Qt::Key_D, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(!rig.selection.hasSelection());
        QTest::keyClick(rig.window, Qt::Key_A, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(rig.selection.mask().bounds(), area);
    }

    void theFilterPanelPreviewsAppliesAndKeepsTheLayerChain()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.drag(rig.canvasPoint(300, 200), rig.canvasPoint(500, 300));
        AnimationDocument* d = rig.controller.document();
        const CelPtr drawing = d->cel(d->currentFrameId(), d->currentLayerId());
        QVERIFY(rig.click("filtersButton"));
        QTRY_VERIFY(rig.item("filterPanel") && rig.item("filterPanel")->isVisible());
        QVERIFY(rig.click("filterType_gaussian"));
        QVERIFY(rig.selection.filtering());
        QCOMPARE(rig.selection.filterTarget(), QStringLiteral("layer")); // sem seleção: efeito da camada
        QTRY_VERIFY(rig.item("filterApplyButton") && rig.item("filterApplyButton")->isVisible());
        QVERIFY(rig.click("filterApplyButton"));
        QCOMPARE(rig.controller.undoText(), QStringLiteral("Efeito: Desfoque gaussiano"));
        QCOMPARE(d->cel(d->currentFrameId(), d->currentLayerId()), drawing); // o desenho não mudou
        QCOMPARE(rig.selection.layerEffects().size(), 1);
        QTRY_VERIFY(rig.item("effectToggle0") && rig.item("effectToggle0")->isVisible());
        QVERIFY(rig.click("effectToggle0"));
        QCOMPARE(d->layerAt(d->currentLayerIndex()).effects.size(), 1); // se o clique errar o alvo: falha clara, sem abortar
        QVERIFY(!d->layerAt(d->currentLayerIndex()).effects[0].enabled);
        QVERIFY(rig.click("effectToggle0"));
        QVERIFY(rig.click("bakeEffectsButton"));
        QVERIFY(d->layerAt(d->currentLayerIndex()).effects.isEmpty());
        QVERIFY(d->cel(d->currentFrameId(), d->currentLayerId()) != drawing);
        // cancelar não grava; fechar o painel cancela
        const int steps = rig.controller.undoStack()->count();
        QVERIFY(rig.click("filterType_hsb"));
        QVERIFY(rig.click("filterCancelButton"));
        QVERIFY(!rig.selection.filtering());
        QVERIFY(rig.click("filterType_noise"));
        QVERIFY(rig.click("filtersButton"));
        QVERIFY(!rig.selection.filtering()); // fechar o painel cancela
        QCOMPARE(rig.controller.undoStack()->count(), steps);
        // máscara de recorte numa camada que não é a de baixo
        QVERIFY(rig.click("filtersButton"));
        QVERIFY(rig.controller.currentLayerIndex() > 0);
        QTRY_VERIFY(rig.item("mask_clip") && rig.item("mask_clip")->isVisible());
        QVERIFY(rig.click("mask_clip"));
        QCOMPARE(rig.selection.layerMask(), QStringLiteral("clip"));
    }

    // ------------------------------------------------------------------------ V.3 fase 6: gestos e modo Flipbook
    // (toque, caneta e trackpad SINTÉTICOS, pelo mesmo caminho do Qt; não há aparelho real neste ambiente)
    static QPointingDevice* touchScreen()
    {
        static QPointingDevice* d = QTest::createTouchDevice();
        return d;
    }
    // toque rápido com `n` dedos em volta de `c`
    static void tapFingers(QQuickWindow* w, QPoint c, int n)
    {
        auto seq = QTest::touchEvent(w, touchScreen());
        for (int i = 0; i < n; ++i)
            seq.press(i, c + QPoint(i * 40, 0), w);
        seq.commit();
        QTest::qWait(30);
        auto up = QTest::touchEvent(w, touchScreen());
        for (int i = 0; i < n; ++i)
            up.release(i, c + QPoint(i * 40, 0), w);
        up.commit();
        QTest::qWait(30);
    }

    void twoAndThreeFingerTapsUndoAndRedoOnTheCanvas()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.drag(rig.canvasPoint(200, 270), rig.canvasPoint(700, 270));
        QVERIFY(rig.cel(0, 2));
        const double zoom = rig.stage.viewport()->zoom();
        const QPointF center = rig.stage.viewport()->view().center();
        tapFingers(rig.window, rig.canvasPoint(400, 300), 2);
        QTRY_VERIFY(!rig.cel(0, 2)); // dois dedos = desfazer
        tapFingers(rig.window, rig.canvasPoint(400, 300), 3);
        QTRY_VERIFY(rig.cel(0, 2)); // três dedos = refazer
        QCOMPARE(rig.stage.viewport()->zoom(), zoom); // toques não mexem na vista
        QCOMPARE(rig.stage.viewport()->view().center(), center);
        QCOMPARE(rig.controller.undoStack()->count(), 1); // e não desenharam nada
        // configurável: desfazer com três dedos; o refazer troca para dois
        rig.gestures.setUndoGesture(QStringLiteral("tap3"));
        QCOMPARE(rig.gestures.redoGesture(), QStringLiteral("tap2"));
        tapFingers(rig.window, rig.canvasPoint(400, 300), 3);
        QTRY_VERIFY(!rig.cel(0, 2));
        tapFingers(rig.window, rig.canvasPoint(400, 300), 2);
        QTRY_VERIFY(rig.cel(0, 2));
        // desligado: nada
        rig.gestures.setUndoGesture(QStringLiteral("none"));
        tapFingers(rig.window, rig.canvasPoint(400, 300), 3);
        QTest::qWait(50);
        QVERIFY(rig.cel(0, 2));
    }

    void twoFingersPanPinchRotateAndAQuickPinchFits()
    {
        UiRig rig;
        QVERIFY(rig.window);
        StageViewport* vp = rig.stage.viewport();
        const double fitZoom = vp->zoom();
        const QPoint c = rig.canvasPoint(480, 270);
        const auto fingers = [&](double dist, double deg, QPoint at) {
            const double r = deg * kPi / 180.0;
            const QPoint h(int(std::cos(r) * dist / 2), int(std::sin(r) * dist / 2));
            return std::make_pair(at - h, at + h);
        };
        auto [a, b] = fingers(120, 0, c);
        QTest::touchEvent(rig.window, touchScreen()).press(0, a, rig.window).press(1, b, rig.window);
        QTest::qWait(20);
        for (int i = 1; i <= 10; ++i) { // afasta (zoom), gira 50° e arrasta 60 px
            auto [p, q] = fingers(120 + i * 12, i * 5.0, c + QPoint(i * 6, 0));
            QTest::touchEvent(rig.window, touchScreen()).move(0, p, rig.window).move(1, q, rig.window);
            QTest::qWait(20);
        }
        auto [p, q] = fingers(240, 50, c + QPoint(60, 0));
        QTest::touchEvent(rig.window, touchScreen()).release(0, p, rig.window).release(1, q, rig.window);
        QTest::qWait(30);
        QVERIFY2(vp->zoom() > fitZoom * 1.6, qPrintable(QString::number(vp->zoom() / fitZoom)));
        QVERIFY2(vp->rotation() > 20 && vp->rotation() < 50, qPrintable(QString::number(vp->rotation()))); // girou depois de destravar
        QVERIFY(!rig.cel(0, 2)); // nada foi desenhado
        QVERIFY(rig.visibleItem("rotationButton")); // a vista girada mostra o ângulo
        // pinça rápida para dentro: ajusta e endireita
        auto [a2, b2] = fingers(400, 0, c);
        QTest::touchEvent(rig.window, touchScreen()).press(0, a2, rig.window).press(1, b2, rig.window);
        QTest::qWait(10);
        for (int i = 1; i <= 4; ++i) {
            auto [m, n] = fingers(400 - i * 70, 0, c);
            QTest::touchEvent(rig.window, touchScreen()).move(0, m, rig.window).move(1, n, rig.window);
            QTest::qWait(10);
        }
        auto [m, n] = fingers(120, 0, c);
        QTest::touchEvent(rig.window, touchScreen()).release(0, m, rig.window).release(1, n, rig.window);
        QTRY_VERIFY(vp->autoFit());
        QCOMPARE(vp->rotation(), 0.0);
        QVERIFY(qAbs(vp->zoom() - fitZoom) < 1e-9);
        // rotação desligada nas preferências: girar não gira
        rig.gestures.setRotate(false);
        auto [a3, b3] = fingers(150, 0, c);
        QTest::touchEvent(rig.window, touchScreen()).press(0, a3, rig.window).press(1, b3, rig.window);
        for (int i = 1; i <= 8; ++i) {
            auto [s1, s2] = fingers(150, i * 8.0, c);
            QTest::touchEvent(rig.window, touchScreen()).move(0, s1, rig.window).move(1, s2, rig.window);
            QTest::qWait(15);
        }
        auto [e1, e2] = fingers(150, 64, c);
        QTest::touchEvent(rig.window, touchScreen()).release(0, e1, rig.window).release(1, e2, rig.window);
        QCOMPARE(vp->rotation(), 0.0);
    }

    void aSecondFingerCancelsOnlyAStrokeThatJustStarted()
    {
        UiRig rig;
        QVERIFY(rig.window);
        // dois dedos quase juntos: o "traço" do primeiro é descartado (vira gesto)
        QTest::touchEvent(rig.window, touchScreen()).press(0, rig.canvasPoint(300, 200), rig.window);
        QTest::qWait(30);
        QTest::touchEvent(rig.window, touchScreen()).move(0, rig.canvasPoint(330, 210), rig.window);
        QTest::touchEvent(rig.window, touchScreen()).move(0, rig.canvasPoint(330, 210), rig.window).press(1, rig.canvasPoint(500, 300), rig.window);
        QTest::qWait(30);
        QTest::touchEvent(rig.window, touchScreen()).move(0, rig.canvasPoint(350, 220), rig.window).move(1, rig.canvasPoint(520, 310), rig.window);
        QTest::touchEvent(rig.window, touchScreen()).release(0, rig.canvasPoint(350, 220), rig.window).release(1, rig.canvasPoint(520, 310), rig.window);
        QTest::qWait(30);
        QCOMPARE(rig.controller.undoStack()->count(), 0);
        QVERIFY(!rig.cel(0, 2));
        // um dedo que já desenha há um tempo + um dedo extra (palma): o traço continua e é gravado; a vista não se mexe
        const double zoom = rig.stage.viewport()->zoom();
        QTest::touchEvent(rig.window, touchScreen()).press(0, rig.canvasPoint(200, 300), rig.window);
        for (int i = 1; i <= 8; ++i) {
            QTest::touchEvent(rig.window, touchScreen()).move(0, rig.canvasPoint(200 + i * 30, 300), rig.window);
            QTest::qWait(45);
        }
        QTest::touchEvent(rig.window, touchScreen()).move(0, rig.canvasPoint(450, 300), rig.window).press(1, rig.canvasPoint(600, 450), rig.window);
        QTest::touchEvent(rig.window, touchScreen()).move(0, rig.canvasPoint(500, 300), rig.window).move(1, rig.canvasPoint(700, 480), rig.window);
        QTest::touchEvent(rig.window, touchScreen()).release(0, rig.canvasPoint(500, 300), rig.window).move(1, rig.canvasPoint(700, 480), rig.window);
        QTest::touchEvent(rig.window, touchScreen()).release(1, rig.canvasPoint(700, 480), rig.window);
        QTest::qWait(30);
        QCOMPARE(rig.controller.undoStack()->count(), 1);
        QVERIFY(rig.cel(0, 2));
        QVERIFY(rig.cel(0, 2)->bounds().right() >= 495);
        QCOMPARE(rig.stage.viewport()->zoom(), zoom);
    }

    void stylusOnlyModeMakesOneFingerMoveTheView()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.gestures.setFingerDraws(false);
        rig.stage.viewport()->setView(1.0, QPointF(480, 270));
        const QPointF before = rig.stage.viewport()->view().center();
        rig.fingerStroke({rig.canvasPoint(300, 270), rig.canvasPoint(340, 270), rig.canvasPoint(400, 270)});
        QVERIFY(!rig.cel(0, 2));
        QVERIFY(rig.stage.viewport()->view().center().x() < before.x() - 50); // arrastou a vista para a direita
    }

#if FLIPPAD_TEST_QPA
    void thePenRejectsThePalm()
    {
        UiRig rig;
        QVERIFY(rig.window);
        // a palma encosta primeiro (vira um começo de traço) e fica apoiada
        const QPoint palm = rig.canvasPoint(700, 450);
        QTest::touchEvent(rig.window, touchScreen()).press(0, palm, rig.window);
        QTest::qWait(30);
        QTest::touchEvent(rig.window, touchScreen()).move(0, palm + QPoint(4, 2), rig.window);
        // a caneta desenha uma linha no alto
        rig.penStroke({rig.canvasPoint(150, 100), rig.canvasPoint(250, 110), rig.canvasPoint(350, 120)});
        // a palma se arrasta e sai
        QTest::touchEvent(rig.window, touchScreen()).move(0, palm + QPoint(60, 20), rig.window);
        QTest::touchEvent(rig.window, touchScreen()).release(0, palm + QPoint(60, 20), rig.window);
        QTest::qWait(30);
        QCOMPARE(rig.controller.undoStack()->count(), 1); // só o traço da caneta
        const CelPtr c = rig.cel(0, 2);
        QVERIFY(c);
        QVERIFY2(c->bounds().bottom() < 200, "o traço da palma foi descartado"); // nada perto de y = 450
        // logo depois da caneta, um dedo sozinho não desenha (palma); passado o tempo de guarda, desenha
        rig.fingerStroke({rig.canvasPoint(100, 400), rig.canvasPoint(200, 400)});
        QCOMPARE(rig.controller.undoStack()->count(), 1);
        QTest::qWait(GestureSettings::kStylusGuardMs + 50);
        rig.fingerStroke({rig.canvasPoint(100, 400), rig.canvasPoint(150, 400), rig.canvasPoint(200, 400)});
        QCOMPARE(rig.controller.undoStack()->count(), 2);
    }

    void trackpadGesturesZoomRotateAndFit()
    {
        UiRig rig;
        QVERIFY(rig.window);
        static QPointingDevice* pad = [] {
            auto* d = new QPointingDevice(QStringLiteral("trackpad de teste"), 4343, QInputDevice::DeviceType::TouchPad,
                                          QPointingDevice::PointerType::Finger, QInputDevice::Capability::Position, 5, 0);
            QWindowSystemInterface::registerInputDevice(d);
            return d;
        }();
        StageViewport* vp = rig.stage.viewport();
        const double fit = vp->zoom();
        const QPoint at = rig.canvasPoint(480, 270);
        static ulong ts = 5000;
        const auto send = [&](Qt::NativeGestureType type, qreal value) {
            QWindowSystemInterface::handleGestureEventWithRealValue(rig.window, ts += 16, pad, type, value, QPointF(at), rig.window->mapToGlobal(QPointF(at)), 2);
            QWindowSystemInterface::flushWindowSystemEvents();
            QTest::qWait(10);
        };
        send(Qt::BeginNativeGesture, 0);
        send(Qt::ZoomNativeGesture, 0.5);
        QTRY_VERIFY(qAbs(vp->zoom() - fit * 1.5) < 1e-6);
        send(Qt::RotateNativeGesture, 10); // abaixo do limite: ainda não gira
        QCOMPARE(vp->rotation(), 0.0);
        send(Qt::RotateNativeGesture, 10); // destravou
        send(Qt::RotateNativeGesture, 12);
        QVERIFY(qAbs(vp->rotation() - 12.0) < 1e-6);
        send(Qt::EndNativeGesture, 0);
        send(Qt::SmartZoomNativeGesture, 1); // toque duplo de dois dedos no trackpad
        QTRY_VERIFY(vp->autoFit());
        QCOMPARE(vp->rotation(), 0.0);
    }
#endif

    void altWheelRotatesAndKeyboardStraightens()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.wheel(rig.canvasPoint(480, 270), 240, Qt::AltModifier); // dois passos = 10°
        QVERIFY(qAbs(rig.stage.viewport()->rotation() - 10.0) < 1e-6);
        QTRY_VERIFY(rig.visibleItem("rotationButton"));
        QTest::keyClick(rig.window, Qt::Key_R); // endireitar
        QCOMPARE(rig.stage.viewport()->rotation(), 0.0);
        // desenhar com a vista girada cai no lugar certo do quadro
        rig.wheel(rig.canvasPoint(480, 270), 120 * 6, Qt::AltModifier); // 30°
        rig.drag(rig.canvasPoint(300, 270), rig.canvasPoint(600, 270));
        const CelPtr c = rig.cel(0, 2);
        QVERIFY(c);
        QVERIFY(c->bounds().contains(QPoint(450, 270)) && c->bounds().left() < 320 && c->bounds().right() > 580);
    }

    void timelineDoubleTapZoomsWhereTappedAndRowsScaleAndScroll()
    {
        UiRig rig;
        QVERIFY(rig.window);
        for (int i = 0; i < 60; ++i) // mais quadros do que cabem: a vista pode manter a região sob o dedo
            rig.timeline.addFrame();
        rig.timeline.setCellWidth(20);
        rig.controller.selectFrame(0); // a timeline volta ao começo
        QTest::qWait(50);
        QQuickItem* ruler = rig.visibleItem("timelineRuler");
        QVERIFY(ruler);
        const QPoint at = ruler->mapToScene(QPointF(150, ruler->height() / 2)).toPoint();
        QQuickItem* list = rig.visibleItem("timelineList");
        const int frameBefore = rig.timeline.frameAtX(150 + list->property("contentX").toDouble());
        QTest::mouseDClick(rig.window, Qt::LeftButton, Qt::NoModifier, at);
        QTRY_COMPARE(rig.timeline.cellWidth(), 40.0);
        QCOMPARE(rig.timeline.frameAtX(150 + list->property("contentX").toDouble()), frameBefore); // a região tocada ficou sob o dedo
        // linhas: maiores (com rolagem vertical) e automáticas
        for (int i = 0; i < 6; ++i)
            rig.controller.addLayer();
        QTRY_COMPARE(rig.controller.layerCount(), 10);
        if (!rig.visibleItem("timelineViewPanel")) QVERIFY(rig.click("timelineViewButton")); // fase 9: ajustes de vista num painel
        QVERIFY(rig.click("rowsMoreButton"));
        QVERIFY(rig.timeline.rowHeight() > 0);
        for (int i = 0; i < 12; ++i)
            rig.click("rowsMoreButton");
        QCOMPARE(rig.timeline.rowHeight(), TimelineController::kMaxRow);
        rig.timeline.setRowHeight(40); // várias linhas à vista, mas não todas
        QQuickItem* panel = rig.visibleItem("timelinePanel");
        QTRY_VERIFY(panel->property("maxRowsY").toDouble() > 0); // não cabem: rolam
        // escolher a camada de baixo rola até ela; tocar na célula dela escolhe a camada certa
        rig.controller.selectLayer(rig.controller.document()->layerAt(0).id);
        QTRY_VERIFY(panel->property("rowsY").toDouble() > 0);
        QQuickItem* cells = rig.visibleItem("timelineCells");
        const double rowsY = panel->property("rowsY").toDouble(), rowH = panel->property("rowH").toDouble();
        const int row = int(std::ceil(rowsY / rowH)); // primeira linha inteira à vista (linha 0 = camada do topo)
        QVERIFY((row + 1) * rowH - rowsY <= cells->height());
        const QPoint cell = cells->mapToScene(QPointF(10, (row * rowH - rowsY) + rowH / 2)).toPoint();
        rig.clickAt(cell);
        QCOMPARE(rig.controller.currentLayerIndex(), rig.controller.layerCount() - 1 - row);
        QVERIFY(rig.controller.currentLayerIndex() != 0); // mudou para a linha tocada (a timeline estava rolada)
        QVERIFY(row > 0);
        if (!rig.visibleItem("timelineViewPanel")) QVERIFY(rig.click("timelineViewButton")); // fase 9: ajustes de vista num painel
        QVERIFY(rig.click("rowsAutoButton"));
        QCOMPARE(rig.timeline.rowHeight(), 0.0);
        // a preferência fica gravada
        TimelineController again(&rig.controller, rig.dir.filePath(QStringLiteral("timeline.ini")));
        QCOMPARE(again.cellWidth(), 40.0);
    }

    void flipStripPlayFromStartAndCenteredPlayhead()
    {
        UiRig rig;
        QVERIFY(rig.window);
        for (int i = 0; i < 40; ++i)
            rig.timeline.addFrame();
        rig.controller.selectFrame(10);
        QQuickItem* strip = rig.visibleItem("flipStrip");
        QVERIFY(strip);
        const QPoint s = UiRig::center(strip);
        const int px = int(rig.gestures.flipPixels());
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, s);
        for (int i = 1; i <= 8; ++i)
            QTest::mouseMove(rig.window, s + QPoint(i * px * 3 / 8 + 1, 0));
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, s + QPoint(px * 3 + 1, 0));
        QCOMPARE(rig.controller.currentIndex(), 13); // três "páginas"
        rig.clickAt(s - QPoint(int(strip->width() / 4), 0)); // metade esquerda = anterior
        QTRY_COMPARE(rig.controller.currentIndex(), 12);
        // tocar do início
        QVERIFY(rig.click("playFromStartButton"));
        QVERIFY(rig.controller.isPlaying());
        QVERIFY(rig.controller.currentIndex() <= 1);
        // durante a reprodução o playhead fica no meio da timeline
        QTRY_VERIFY_WITH_TIMEOUT(rig.controller.currentIndex() >= 20, 6000);
        QQuickItem* playhead = rig.visibleItem("playhead");
        QQuickItem* list = rig.visibleItem("timelineList");
        QVERIFY(playhead && list);
        QTRY_VERIFY(qAbs(playhead->x() - list->width() / 2) < rig.timeline.frameWidth(rig.controller.currentIndex()) + 4);
        rig.controller.pause();
    }

    void flipbookModeKeepsTheEssentialsAndReturnsWithTheSameState()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.drag(rig.canvasPoint(200, 270), rig.canvasPoint(700, 270));
        rig.controller.selectFrame(1);
        rig.controller.selectLayer(rig.controller.document()->layerAt(1).id);
        rig.stage.selectTool(QStringLiteral("select"));
        rig.selection.selectAll();
        rig.stage.viewport()->rotateBy(30);
        rig.controller.setOnionSkin(true);
        const double zoom = rig.stage.viewport()->zoom();
        const int steps = rig.controller.undoStack()->count();
        QTest::keyClick(rig.window, Qt::Key_F); // atalho configurável "Modo Flipbook"
        QTRY_VERIFY(rig.stage.isFullscreen());
        QTRY_VERIFY(rig.visibleItem("flipbookBar"));
        QVERIFY(!rig.visibleItem("timelinePanel"));
        QVERIFY(!rig.visibleItem("topBar"));
        QVERIFY(!rig.visibleItem("toolPanel"));
        QVERIFY(!rig.visibleItem("brushPanel"));
        QVERIFY(!rig.visibleItem("frameCounter"));
        // o Stage ocupa a área principal (acima da barra)
        QQuickItem* canvas = rig.canvas();
        QVERIFY(canvas->width() > rig.window->width() - 60);
        QVERIFY(canvas->mapToScene(QPointF(0, canvas->height())).y() <= rig.visibleItem("flipbookBar")->mapToScene(QPointF(0, 0)).y());
        // ferramentas principais, quadros, reprodução, camada e onion pela barra
        QVERIFY(rig.click("fbEraser"));
        QCOMPARE(rig.stage.tool(), QStringLiteral("eraser"));
        QVERIFY(rig.click("fbPencil"));
        QVERIFY(rig.click("fbNext"));
        QCOMPARE(rig.controller.currentIndex(), 2);
        QVERIFY(rig.click("fbPrevious"));
        QCOMPARE(rig.controller.currentIndex(), 1);
        QVERIFY(rig.click("fbLayerChip"));
        QTRY_VERIFY(rig.visibleItem("fbLayerList"));
        QTRY_VERIFY(rig.visibleItem("fbLayer0"));
        rig.clickAt(UiRig::center(rig.visibleItem("fbLayer0")) - QPoint(40, 0));
        QTRY_COMPARE(rig.controller.currentLayerIndex(), 0);
        QVERIFY(rig.click("fbLayerChip"));
        QTRY_VERIFY(rig.visibleItem("fbLayer1"));
        rig.clickAt(UiRig::center(rig.visibleItem("fbLayer1")) - QPoint(40, 0));
        QTRY_COMPARE(rig.controller.currentLayerIndex(), 1);
        QVERIFY(rig.click("fbOnion"));
        QVERIFY(!rig.controller.onionSkin());
        QVERIFY(rig.click("fbOnion"));
        QVERIFY(rig.click("fbPlay"));
        QVERIFY(rig.controller.isPlaying());
        QVERIFY(rig.click("fbPlay"));
        QVERIFY(!rig.controller.isPlaying());
        rig.controller.selectFrame(1);
        // desenhar continua funcionando no modo Flipbook
        rig.drag(rig.canvasPoint(300, 150), rig.canvasPoint(500, 150));
        QCOMPARE(rig.controller.undoStack()->count(), steps + 1);
        QVERIFY(rig.click("fbUndo"));
        QCOMPARE(rig.controller.undoStack()->index(), steps);
        // volta ao editor completo: nada se perdeu
        rig.stage.selectTool(QStringLiteral("select"));
        QVERIFY(rig.click("fbExit"));
        QTRY_VERIFY(!rig.stage.isFullscreen());
        QTRY_VERIFY(rig.visibleItem("timelinePanel"));
        QVERIFY(rig.visibleItem("toolPanel"));
        QCOMPARE(rig.controller.currentIndex(), 1);
        QCOMPARE(rig.controller.currentLayerIndex(), 1);
        QCOMPARE(rig.stage.tool(), QStringLiteral("select"));
        QVERIFY(rig.selection.hasSelection());
        QCOMPARE(rig.stage.viewport()->rotation(), 30.0);
        QCOMPARE(rig.stage.viewport()->zoom(), zoom);
        QVERIFY(rig.controller.onionSkin());
        QCOMPARE(rig.controller.undoStack()->count(), steps + 1);
        QVERIFY(rig.controller.canRedo());
    }

    void shortcutsAreRecordedRefuseConflictsAndPersist()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QVERIFY(rig.click("settingsButton"));
        QTRY_VERIFY(rig.visibleItem("shortcutPrefsButton"));
        QVERIFY(rig.click("shortcutPrefsButton"));
        QTRY_VERIFY(rig.visibleItem("inputPanel"));
        QTRY_VERIFY(rig.visibleItem("shortcut_playPause"));
        QTest::qWait(150); // a lista termina de se arrumar (com sanitizadores, tudo é mais lento)
        QVERIFY(rig.click("shortcut_playPause"));
        QTRY_COMPARE(rig.keymap.recording(), QStringLiteral("playPause"));
        QTest::keyClick(rig.window, Qt::Key_Space); // gravando: Espaço não toca
        QVERIFY(!rig.controller.isPlaying());
        QCOMPARE(rig.keymap.sequence(QStringLiteral("playPause")), QStringLiteral("Space")); // o mesmo de antes: aceito
        QVERIFY(rig.click("shortcut_playPause"));
        QTest::keyClick(rig.window, Qt::Key_Shift); // modificador sozinho: continua esperando
        QCOMPARE(rig.keymap.recording(), QStringLiteral("playPause"));
        QTest::keyClick(rig.window, Qt::Key_P, Qt::ControlModifier);
        QTRY_COMPARE(rig.keymap.sequence(QStringLiteral("playPause")), QStringLiteral("Ctrl+P"));
        QVERIFY(rig.keymap.recording().isEmpty());
        // conflito com outra ação e com um atalho fixo: recusados, com o nome de quem usa
        QVERIFY(rig.click("shortcut_nextFrame"));
        QTest::keyClick(rig.window, Qt::Key_B);
        QCOMPARE(rig.keymap.sequence(QStringLiteral("nextFrame")), QStringLiteral("Right"));
        QVERIFY(rig.keymap.status().contains(QStringLiteral("Pincel")));
        QVERIFY(rig.click("shortcut_nextFrame"));
        QTest::keyClick(rig.window, Qt::Key_S, Qt::ControlModifier);
        QVERIFY(rig.keymap.status().contains(QStringLiteral("Salvar")));
        QVERIFY(rig.click("shortcut_nextFrame"));
        QTest::keyClick(rig.window, Qt::Key_Escape); // Esc cancela a gravação
        QVERIFY(rig.keymap.recording().isEmpty());
        QVERIFY(rig.click("inputTabGestures"));
        // o atalho novo funciona e o antigo não
        rig.click("inputPanel"); // tira o foco de qualquer campo
        QTest::keyClick(rig.window, Qt::Key_Space);
        QTest::qWait(30);
        QVERIFY(!rig.controller.isPlaying());
        QTest::keyClick(rig.window, Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(rig.controller.isPlaying());
        QTest::keyClick(rig.window, Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(!rig.controller.isPlaying());
        // gravado: outra instância lê o mesmo atalho; restaurar volta ao padrão
        Keymap reread(rig.dir.filePath(QStringLiteral("interface.ini")));
        QCOMPARE(reread.sequence(QStringLiteral("playPause")), QStringLiteral("Ctrl+P"));
        rig.keymap.reset(QStringLiteral("playPause"));
        QCOMPARE(rig.keymap.sequence(QStringLiteral("playPause")), QStringLiteral("Space"));
        // demais ações configuráveis da lista pedida, pelos atalhos padrão
        QTest::keyClick(rig.window, Qt::Key_N);
        QTRY_COMPARE(rig.controller.frameCount(), 4);                          // novo quadro
        QTest::keyClick(rig.window, Qt::Key_M);
        QCOMPARE(rig.stage.tool(), QStringLiteral("select"));                   // seleção
        QTest::keyClick(rig.window, Qt::Key_B);
        QCOMPARE(rig.stage.tool(), QStringLiteral("pencil"));                   // pincel
        const double z = rig.stage.viewport()->zoom();
        QTest::keyClick(rig.window, Qt::Key_Equal, Qt::ControlModifier);
        QVERIFY(rig.stage.viewport()->zoom() > z);                              // zoom +
        QTest::keyClick(rig.window, Qt::Key_0);
        QTRY_VERIFY(rig.stage.viewport()->autoFit());                           // ajustar à tela
        QTest::keyClick(rig.window, Qt::Key_O, Qt::ControlModifier);
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro"));            // Theater = o Teatro (projetos)
        QTRY_VERIFY(rig.visibleItem("createNewButton"));
    }

    void gesturePreferencesApplyAndPersist()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QVERIFY(rig.click("settingsButton"));
        QTRY_VERIFY(rig.visibleItem("gesturePrefsButton"));
        QVERIFY(rig.click("gesturePrefsButton"));
        QTRY_VERIFY(rig.visibleItem("prefRotate"));
        QVERIFY(rig.click("prefRotate"));
        QVERIFY(!rig.stage.viewport()->gestureSettings().rotate); // chega na hora ao canvas
        QVERIFY(rig.click("prefPalm"));
        QVERIFY(!rig.stage.viewport()->gestureSettings().palmRejection);
        QTRY_VERIFY(rig.visibleItem("redoGesture_doubletap2"));
        QVERIFY(rig.click("redoGesture_doubletap2"));
        QCOMPARE(rig.gestures.redoGesture(), QStringLiteral("doubletap2"));
        rig.gestures.zoomSensitivityControl()->press(1.0);
        rig.gestures.zoomSensitivityControl()->release();
        QCOMPARE(rig.stage.viewport()->gestureSettings().zoomSensitivity, 2.0);
        GesturePreferences reread(nullptr, rig.dir.filePath(QStringLiteral("interface.ini")));
        QVERIFY(!reread.rotate());
        QVERIFY(!reread.palmRejection());
        QCOMPARE(reread.redoGesture(), QStringLiteral("doubletap2"));
        QCOMPARE(reread.settings().zoomSensitivity, 2.0);
        rig.gestures.resetDefaults();
        QCOMPARE(rig.stage.viewport()->gestureSettings(), GestureSettings{});
        // reduzir animações desliga o "quique" dos botões
        rig.gestures.setReduceMotion(true);
        QVERIFY(rig.gestures.reduceMotion());
    }

    // ------------------------------------------------------------------------------------------ V.3 fase 7
    void theAddMenuOpensEachFlow()
    {
        g_messages.clear();
        const QtMessageHandler previous = qInstallMessageHandler(collectMessages);
        {
            UiRig rig;
            QVERIFY(rig.window);
            QVERIFY(rig.click("addButton"));
            QTRY_VERIFY(rig.visibleItem("addMenu"));
            for (const char* id : {"add_photo", "add_file", "add_gif", "add_text", "add_audio"})
                QVERIFY2(rig.visibleItem(id), id);
            QVERIFY(rig.click("add_text"));
            QTRY_VERIFY(!rig.visibleItem("addMenu"));
            QCOMPARE(rig.stage.tool(), QStringLiteral("text"));
            QVERIFY(rig.click("addButton"));
            QTRY_VERIFY(rig.visibleItem("add_audio"));
            QVERIFY(rig.click("add_audio"));
            QTRY_VERIFY(rig.visibleItem("audioArea"));
            QVERIFY(rig.visibleItem("audioAreaImport"));
            QVERIFY(rig.click("audioAreaClose"));
            QTRY_VERIFY(!rig.visibleItem("audioArea"));
            // Foto: o seletor de arquivos do sistema abre com o filtro de imagens desta plataforma
            QVERIFY(rig.click("addButton"));
            QTRY_VERIFY(rig.visibleItem("add_photo"));
            QVERIFY(rig.click("add_photo"));
            QObject* picker = rig.window->findChild<QObject*>("filePicker");
            QVERIFY(picker);
            QObject* dialog = qvariant_cast<QObject*>(picker->property("item"));
            QVERIFY2(dialog, "QtQuick.Dialogs indisponível");
            QCOMPARE(dialog->property("kind").toString(), QStringLiteral("photo"));
            QVERIFY(dialog->property("nameFilters").toStringList().first().contains("*.tga"));
            QTRY_VERIFY(dialog->property("visible").toBool());
            QMetaObject::invokeMethod(dialog, "reject");
            QTRY_VERIFY(!dialog->property("visible").toBool());
        }
        qInstallMessageHandler(previous);
        QVERIFY2(g_messages.isEmpty(), qPrintable("avisos:\n" + g_messages.join('\n')));
    }

    void anImageIsImportedThroughThePanelIntoEveryFrame()
    {
        UiRig rig;
        QVERIFY(rig.window);
        const int layers = rig.controller.layerCount();
        QVERIFY(rig.importer.openFile(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/alpha.png"), "photo"));
        QTRY_VERIFY(rig.visibleItem("importPanel"));
        QVERIFY(rig.click("imageAllFramesButton"));
        QVERIFY(rig.importer.allFrames());
        QVERIFY(rig.click("importConfirmButton")); // "Colocar"
        QTRY_VERIFY(rig.selection.placing());
        QTRY_VERIFY(!rig.visibleItem("importPanel"));
        QTRY_VERIFY(rig.visibleItem("transformConfirmButton"));
        QVERIFY(rig.click("rotateRightButton"));
        QVERIFY(rig.click("transformConfirmButton"));
        QTRY_COMPARE(rig.controller.layerCount(), layers + 1);
        const LayerId added = rig.controller.document()->currentLayerId();
        QCOMPARE(rig.controller.document()->frameAt(0).cel(added), rig.controller.document()->frameAt(2).cel(added));
    }

    void aGifReplacingDrawingAsksBeforeChangingAnything()
    {
        UiRig rig;
        QVERIFY(rig.window);
        AnimationDocument* doc = rig.controller.document();
        const LayerId layer = doc->currentLayerId();
        Stroke s;
        s.id = doc->allocateStrokeId();
        s.points = {StrokePoint{100, 100}, StrokePoint{200, 200}};
        const CelPtr drawing = CelContent::create(doc->allocateContentId(), {s});
        doc->setCel(doc->frameAt(0).id(), layer, drawing);
        QVERIFY(rig.importer.openFile(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/durations.gif"), "gif"));
        QTRY_VERIFY(rig.visibleItem("gifInfoText"));
        const QByteArray layerButton = "gifLayer_" + QByteArray::number(qulonglong(layer));
        QTest::qWait(100); // o Flow posiciona os botões das camadas depois de aparecer
        QVERIFY(rig.click(layerButton.constData()));
        QVERIFY(rig.click("gifReplaceButton"));
        while (rig.importer.gifAt() > 1)
            QVERIFY(rig.click("gifAtMinus"));
        QCOMPARE(rig.item("gifAtText")->property("text").toString(), QStringLiteral("1"));
        QVERIFY(rig.importer.gifReplace());
        QCOMPARE(rig.importer.gifLayer(), qulonglong(layer));
        QVERIFY(rig.click("importConfirmButton")); // "Importar"
        QVERIFY(rig.importer.waitForGif());
        QVERIFY2(rig.importer.mode() == QStringLiteral("confirm"), qPrintable(rig.importer.mode() + " | " + rig.importer.status()));
        QTRY_VERIFY(rig.visibleItem("importConfirmText"));
        QCOMPARE(doc->frameAt(0).cel(layer), drawing);
        QVERIFY(rig.click("importConfirmButton")); // "Substituir"
        QTRY_VERIFY(!rig.visibleItem("importPanel"));
        QVERIFY(doc->frameAt(0).cel(layer) != drawing);
        QCOMPARE(doc->frameCount(), 4);
        QTRY_VERIFY(rig.visibleItem("importStatusBanner"));
        QVERIFY(rig.click("importStatusBanner"));
        QTRY_VERIFY(!rig.visibleItem("importStatusBanner"));
    }

    void textIsTypedOnTheCanvasWithoutTriggeringShortcuts()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QVERIFY(rig.click("textToolButton"));
        QCOMPARE(rig.stage.tool(), QStringLiteral("text"));
        rig.clickAt(rig.canvasPoint(200, 150));
        QTRY_VERIFY(rig.textTool.editing());
        QTRY_VERIFY(rig.visibleItem("textPanel"));
        QQuickItem* input = rig.visibleItem("textInput");
        QVERIFY(input);
        rig.clickAt(UiRig::center(input));
        QTRY_VERIFY(input->hasActiveFocus());
        typeText(rig.window, QStringLiteral("THE sbv")); // T, H, S, B, V e espaço são atalhos fora do texto
        QTRY_COMPARE(rig.textTool.content(), QStringLiteral("THE sbv"));
        QCOMPARE(rig.stage.tool(), QStringLiteral("text"));
        QVERIFY(!rig.controller.isPlaying());
        QVERIFY(rig.click("textAlignCenter"));
        QCOMPARE(rig.textTool.align(), QStringLiteral("center"));
        QVERIFY(rig.click("textColor_2"));
        QVERIFY(rig.click("textConfirmButton"));
        QTRY_VERIFY(!rig.visibleItem("textPanel"));
        const CelPtr cel = rig.controller.document()->cel(rig.controller.document()->currentFrameId(), rig.controller.document()->currentLayerId());
        QVERIFY(cel && cel->strokes().last().isText());
        QCOMPARE(cel->strokes().last().text.content, QStringLiteral("THE sbv"));
        QVERIFY(std::abs(cel->strokes().last().text.transform.dx() - 200.0) < 2.0); // onde se tocou (arredondado ao pixel da tela)
        // Esc no meio de uma edição cancela sem gravar
        const int steps = rig.controller.undoStack()->count();
        rig.clickAt(rig.canvasPoint(600, 400));
        QTRY_VERIFY(rig.textTool.editing());
        QTest::keyClick(rig.window, Qt::Key_Escape);
        QTRY_VERIFY(!rig.textTool.editing());
        QCOMPARE(rig.controller.undoStack()->count(), steps);
    }

    void theAudioTrackShowsInTheTimelineAndItsPanel()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QVERIFY(!rig.visibleItem("timelineAudioRow"));
        QVERIFY(rig.audioTrack.importAudio(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/tone24.wav")));
        QTRY_VERIFY(rig.visibleItem("timelineAudioRow"));
        QQuickItem* wave = rig.visibleItem("timelineWaveform");
        QVERIFY(wave);
        QVERIFY(wave->property("peaks").toByteArray().size() > 10);
        QVERIFY(rig.click("timelineAudioHeader"));
        QTRY_VERIFY(rig.visibleItem("audioArea"));
        QVERIFY(rig.visibleItem("audioClip_0"));
        QVERIFY(rig.visibleItem("audioAreaProperties"));
        // a posição exata pelo campo do quadro (o clipe importado já está selecionado)
        QQuickItem* frame = rig.visibleItem("audioClipFrame");
        QVERIFY(frame);
        QVERIFY(QMetaObject::invokeMethod(frame, "committed", Q_ARG(int, 2)));
        QCOMPARE(rig.audioTrack.startFrameNumber(), 2);
        QVERIFY(rig.click("audioAreaDelete"));
        QTRY_VERIFY(!rig.visibleItem("timelineAudioRow"));
        rig.controller.undo();
        QTRY_VERIFY(rig.visibleItem("timelineAudioRow"));
        QCOMPARE(rig.audioTrack.startFrameNumber(), 2);
    }

    // Mega Update: a Área de Áudio com o mouse — selecionar, arrastar (com encaixe no quadro), aparar pela borda, botões da
    // barra, mudo/solo na faixa, volume da faixa por arraste (um passo), Albums (+ põe na agulha) e o seletor de arquivos.
    void theAudioAreaEditsWithTheMouse()
    {
        UiRig rig(QSize(1280, 800));
        QVERIFY(rig.window);
        rig.controller.setFps(10);
        for (int i = 0; i < 20; ++i)
            rig.controller.addFrame();
        rig.controller.selectFrame(0);
        QVERIFY(rig.audioTrack.importAudio(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/tone24.wav"))); // 0,25 s no quadro 1
        QVERIFY(rig.click("timelineAudioHeader"));
        QTRY_VERIFY(rig.visibleItem("audioArea"));
        QTRY_VERIFY(rig.visibleItem("soundLibraryPanel")); // computador: os Albums ficam abertos ao lado
        QQuickItem* clip = rig.visibleItem("audioClip_0");
        QVERIFY(clip);
        UiRig::waitUntilStill(clip);
        const double pps = rig.visibleItem("audioArea")->property("pps").toDouble();
        // arrastar 0,33 s para a direita: com o encaixe, cai no quadro 4 (0,3 s)
        const QPoint c = clip->mapToScene(QPointF(clip->width() / 2, clip->height() / 2)).toPoint();
        rig.dragSlowly(c, c + QPoint(int(0.33 * pps), 0));
        QTRY_COMPARE(rig.audioTrack.startFrameNumber(), 4);
        QCOMPARE(rig.audioTrack.window().startUs, qint64(300'000));
        QCOMPARE(rig.controller.undoText(), QStringLiteral("Mover clipe de áudio"));
        // aparar pela borda direita: arrastar 0,12 s para a esquerda; com o encaixe, a borda cai no quadro de 0,4 s (um passo só)
        const int steps = rig.controller.undoStack()->count();
        QQuickItem* edge = nullptr;
        for (QQuickItem* it : rig.visualItems())
            if (it->objectName() == QLatin1String("audioClipEdge_right") && it->isVisible())
                edge = it;
        QVERIFY(edge);
        const QPoint e = edge->mapToScene(QPointF(edge->width() / 2, edge->height() / 2)).toPoint();
        rig.dragSlowly(e, e - QPoint(int(0.12 * pps), 0));
        QTRY_VERIFY2(std::abs(rig.audioTrack.trimEnd() - 0.1) < 0.001, qPrintable(QString::number(rig.audioTrack.trimEnd())));
        QCOMPARE(rig.controller.undoStack()->count(), steps + 1);
        // botões: desfazer (o aparo), dividir na agulha, duplicar (logo depois), excluir, desfazer
        QVERIFY(rig.click("audioAreaUndo"));
        QTRY_VERIFY(std::abs(rig.audioTrack.trimEnd() - 0.25) < 0.001); // 0,3 a 0,55 s de novo
        rig.controller.selectFrame(4); // agulha em 0,4 s
        rig.audioTrack.clearSelection();
        QVERIFY(rig.click("audioAreaSplit"));
        QTRY_COMPARE(rig.audioTrack.clipsModel()->count(), 2);
        QCOMPARE(rig.controller.undoText(), QStringLiteral("Dividir clipe de áudio"));
        QVERIFY(rig.click("audioAreaDuplicate")); // a parte da direita (selecionada depois de dividir)
        QTRY_COMPARE(rig.audioTrack.clipsModel()->count(), 3);
        QVERIFY(rig.click("audioAreaDelete"));
        QTRY_COMPARE(rig.audioTrack.clipsModel()->count(), 2);
        QVERIFY(rig.click("audioAreaUndo"));
        QTRY_COMPARE(rig.audioTrack.clipsModel()->count(), 3);
        // faixa: mudo e solo pelo cabeçalho
        QVERIFY(rig.click("audioLaneMute_0"));
        QTRY_VERIFY(rig.audioTrack.arrangement().lanes.first().muted);
        QVERIFY(rig.click("audioLaneMute_0"));
        QTRY_VERIFY(!rig.audioTrack.arrangement().lanes.first().muted);
        QVERIFY(rig.click("audioLaneSolo_0"));
        QTRY_VERIFY(rig.audioTrack.arrangement().lanes.first().solo);
        // volume da faixa: um arraste = um passo
        QQuickItem* vol = rig.visibleItem("audioLaneVolume_0");
        QVERIFY(vol);
        const int before = rig.controller.undoStack()->count();
        const QPoint v0 = vol->mapToScene(QPointF(vol->width() * 0.5, vol->height() - 6)).toPoint();
        rig.dragSlowly(v0, v0 + QPoint(int(vol->width() * 0.25), 0));
        QTRY_VERIFY(rig.audioTrack.arrangement().lanes.first().volume > 1.3f);
        QCOMPARE(rig.controller.undoStack()->count(), before + 1);
        // Albums: "+" põe o som na agulha
        rig.controller.selectFrame(10);
        rig.sounds.setSearch(QStringLiteral("Ding"));
        QTRY_VERIFY(rig.visibleItem("soundAdd_Ding"));
        QVERIFY(rig.click("soundAdd_Ding"));
        QTRY_COMPARE(rig.audioTrack.clipsModel()->count(), 4);
        QCOMPARE(rig.audioTrack.name(), QStringLiteral("Ding"));
        QCOMPARE(rig.audioTrack.startFrameNumber(), 11);
        // o seletor de arquivos: o arquivo escolhido entra mesmo (antes do Mega Update o sinal não chegava a ninguém)
        QVERIFY(rig.click("audioAreaImport"));
        QObject* picker = rig.window->findChild<QObject*>("filePicker");
        QObject* dialog = picker ? qvariant_cast<QObject*>(picker->property("item")) : nullptr;
        if (dialog) {
            QCOMPARE(dialog->property("kind").toString(), QStringLiteral("audio"));
            QMetaObject::invokeMethod(dialog, "reject");
            QVERIFY(QMetaObject::invokeMethod(dialog, "picked", Q_ARG(QString, QUrl::fromLocalFile(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/tone.aiff")).toString()),
                                              Q_ARG(QString, QStringLiteral("audio"))));
            QTRY_COMPARE(rig.audioTrack.clipsModel()->count(), 5);
            QCOMPARE(rig.audioTrack.formatLabel(), QStringLiteral("AIFF"));
        } else {
            qWarning("QtQuick.Dialogs indisponível: o seletor de arquivos não foi testado");
        }
        QVERIFY(rig.click("audioAreaClose"));
        QTRY_VERIFY(!rig.visibleItem("audioArea"));
    }

    void theAudioAreaFitsAPhone()
    {
        g_messages.clear();
        const QtMessageHandler previous = qInstallMessageHandler(collectMessages);
        {
            UiRig rig(QSize(420, 820));
            QVERIFY(rig.window);
            QVERIFY(rig.audioTrack.importAudio(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/tone24.wav")));
            QMetaObject::invokeMethod(rig.window->findChild<QObject*>("timelinePanel"), "audioRequested");
            QTRY_VERIFY(rig.visibleItem("audioArea"));
            QVERIFY(!rig.visibleItem("soundLibraryPanel")); // celular: os Albums abrem por cima, pelo botão
            QVERIFY(rig.click("audioAreaLibraryToggle"));
            QTRY_VERIFY(rig.visibleItem("soundLibraryPanel"));
            for (const char* name : {"audioArea", "soundLibraryPanel", "audioAreaProperties", "audioClip_0"}) {
                QQuickItem* p = rig.visibleItem(name);
                QVERIFY2(p, name);
                const QRectF r = p->mapRectToScene(p->boundingRect());
                QVERIFY2(QRectF(0, 0, 420, 820).adjusted(-1, -1, 1, 1).contains(r),
                         qPrintable(QStringLiteral("%1 em %2,%3 %4x%5").arg(QString::fromLatin1(name)).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())));
            }
            QVERIFY(rig.click("audioAreaLibraryToggle"));
            QTRY_VERIFY(!rig.visibleItem("soundLibraryPanel"));
        }
        qInstallMessageHandler(previous);
        QStringList qml;
        for (const QString& m : std::as_const(g_messages))
            if (m.contains(QLatin1String(".qml")))
                qml << m;
        QVERIFY2(qml.isEmpty(), qPrintable(qml.join(QLatin1Char('\n'))));
    }

    void afterAGifImportTheCurrentFrameIsVisibleInTheTimeline()
    {
        UiRig rig;
        QVERIFY(rig.window);
        rig.controller.selectFrame(1);
        QTest::qWait(30);
        QQuickItem* layerList = rig.visibleItem("layerList");
        QVERIFY(layerList);
        QQuickItem* content = qvariant_cast<QQuickItem*>(layerList->property("contentItem"));
        QVERIFY(content);
        const auto visibleRows = [&] { int n = 0; for (QQuickItem* r : content->childItems()) n += r->isVisible(); return n; };
        const int rowsBefore = visibleRows();
        QVERIFY(rig.importer.openFile(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/long.gif"), "gif"));
        QVERIFY(rig.importer.startGif());
        QVERIFY(rig.importer.waitForGif());
        QTest::qWait(100);
        QCOMPARE(rig.controller.currentIndex(), 2);
        QQuickItem* box = rig.visibleItem("currentFrameBox");
        QQuickItem* list = rig.item("timelineList");
        QVERIFY(box && list);
        QVERIFY2(box->x() >= -1 && box->x() + box->width() <= list->width() + 1, "o quadro atual ficou fora da timeline");
        // a camada nova aparece inteira no painel de camadas (a animação de entrada termina)
        QTest::qWait(600);
        for (QQuickItem* row : content->childItems())
            if (row->isVisible())
                QVERIFY2(qFuzzyCompare(row->scale(), 1.0), qPrintable(QStringLiteral("linha da camada com escala %1").arg(row->scale())));
        QCOMPARE(visibleRows(), rowsBefore + 1);
    }

    void theExportWindowShowsTheRealPreviewNavigatesThumbnailsAndExports()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QVERIFY(rig.click("exportButton"));
        QTRY_VERIFY(rig.visibleItem("exportPanel"));
        QVERIFY(rig.exporter.isOpen());
        // a prévia carregada é a imagem do provedor, no tamanho de saída (não uma captura da janela)
        QQuickItem* preview = rig.item("exportPreviewImage");
        QVERIFY(preview);
        QTRY_COMPARE(preview->property("status").toInt(), 1); // Image.Ready
        QTRY_COMPARE(preview->property("sourceSize").toSize(), QSize(960, 540));
        QVERIFY(rig.click("exportChoice_kind_gif"));
        QVERIFY(rig.click("exportChoice_playback_pingpong"));
        QCOMPARE(rig.exporter.options().value("kind").toString(), QStringLiteral("gif"));
        QQuickItem* strip = rig.item("exportThumbnails");
        QVERIFY(strip);
        QTRY_COMPARE(strip->property("count").toInt(), 4); // 3 quadros em Ping Pong repetindo: 0 1 2 1
        // tocar numa miniatura escolhe o passo da prévia
        QQuickItem* content = qvariant_cast<QQuickItem*>(strip->property("contentItem"));
        QQuickItem* third = nullptr;
        for (QQuickItem* d : content->childItems())
            if (d->property("index").toInt() == 3)
                third = d;
        QVERIFY(third);
        rig.clickAt(UiRig::center(third));
        QTRY_COMPARE(rig.exporter.previewStep(), 3);
        QTRY_VERIFY(!rig.exporter.previewBusy());
        // com a janela aberta, as teclas não chegam aos atalhos do editor (ela é modal), nem digitando num campo
        const QString tool = rig.stage.tool();
        typeText(rig.window, QStringLiteral("bhs"));
        QCOMPARE(rig.stage.tool(), tool);
        QQuickItem* settingsList = rig.item("exportSettings");
        QVERIFY(settingsList);
        settingsList->setProperty("contentY", std::max(0.0, settingsList->property("contentHeight").toDouble() - settingsList->height()));
        QTest::qWait(30);
        QQuickItem* name = rig.item("exportFileName");
        QVERIFY(name);
        rig.clickAt(UiRig::center(name));
        typeText(rig.window, QStringLiteral("bhs"));
        QTest::keyClick(rig.window, Qt::Key_Return);
        QCOMPARE(rig.stage.tool(), tool);
        QCOMPARE(rig.exporter.options().value("fileName").toString(), QStringLiteral("bhs"));
        // exportar pelo botão
        QSignalSpy finished(&rig.exporter, &ExportController::finished);
        QVERIFY(rig.click("startExportButton"));
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 20000);
        QVERIFY2(finished.first().at(0).toBool(), qPrintable(finished.first().at(1).toString()));
        QVERIFY(rig.exporter.lastPath().endsWith(QStringLiteral("bhs.gif")));
        QTRY_VERIFY(rig.visibleItem("exportStatus"));
        QVERIFY(rig.click("closeExportButton"));
        QTRY_VERIFY(!rig.visibleItem("exportPanel"));
        QVERIFY(!rig.exporter.isOpen());
    }

    void theNewPanelsHaveSpokenNamesAndFitTheWindow_data() { loadsInEverySizeWithoutQmlWarningsAndWithinTheWindow_data(); }
    void theNewPanelsHaveSpokenNamesAndFitTheWindow()
    {
        QFETCH(QSize, size);
        g_messages.clear();
        const QtMessageHandler previous = qInstallMessageHandler(collectMessages);
        {
            UiRig rig(size);
            QVERIFY(rig.window);
            QVERIFY(rig.audioTrack.importAudio(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/tone24.wav")));
            for (int step = 0; step < 5; ++step) {
                if (step == 4)
                    QVERIFY(rig.click("exportButton")); // V.3 fase 8: a janela de exportação também
                else if (step == 0)
                    QVERIFY(rig.click("addButton"));
                else if (step == 1)
                    QVERIFY(rig.importer.openFile(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/durations.gif"), "gif"));
                else if (step == 2)
                    QVERIFY(rig.textTool.beginAt(100, 100));
                else
                    QMetaObject::invokeMethod(rig.window->findChild<QObject*>("timelinePanel"), "audioRequested");
                rig.settleMotion(); // o painel termina de desdobrar antes de medir
                QStringList missing;
                for (QQuickItem* it : rig.visualItems()) {
                    const QVariant name = it->property("spokenName");
                    if (name.isValid() && it->isVisible() && name.toString().isEmpty())
                        missing << QStringLiteral("%1 (ícone %2)").arg(it->objectName(), it->property("icon").toString());
                }
                QVERIFY2(missing.isEmpty(), qPrintable(QString::number(step) + ": " + missing.join(QStringLiteral(", "))));
                for (const char* panel : {"addMenu", "importPanel", "textPanel", "audioArea", "exportPanel", "startExportButton", "exportPreview"}) {
                    QQuickItem* p = rig.visibleItem(panel);
                    if (!p)
                        continue;
                    const QRectF r(p->mapToScene(QPointF(0, 0)), QSizeF(p->width(), p->height()));
                    QVERIFY2(QRectF(QPointF(0, 0), QSizeF(size)).adjusted(-1, -1, 1, 1).contains(r), qPrintable(QStringLiteral("%1 em %2,%3 %4x%5").arg(QString::fromLatin1(panel)).arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())));
                }
                if (step == 0)
                    QVERIFY(rig.click("addButton"));
                else if (step == 1)
                    rig.importer.cancel();
                else if (step == 2)
                    rig.textTool.cancel();
                else if (step == 3)
                    QVERIFY(rig.click("audioAreaClose")); // a Área de Áudio cobre o editor
                else if (step == 4)
                    QVERIFY(rig.click("closeExportButton"));
            }
        }
        qInstallMessageHandler(previous);
        QVERIFY2(g_messages.isEmpty(), qPrintable("avisos:\n" + g_messages.join('\n')));
    }

    // Parte 3 (achado no CI): com outra fonte do sistema (DejaVu no Ubuntu do GitHub, Segoe no Windows, Roboto no
    // Android...) os textos ficam mais largos. Um botão que estoura a largura do painel fica cortado e não dá para tocar.
    // Aqui, em cada tamanho de janela e com os painéis abertos (inclusive o de efeitos com chaves), nenhum botão visível
    // pode ficar cortado na horizontal pelo painel que o recorta (rolar na vertical é normal; numa faixa que rola na
    // horizontal, também). Vale rodar com a fonte de outro sistema: FONTCONFIG_FILE apontando para um fonts.conf.
    void noButtonIsCutOffSidewaysByItsPanel_data() { loadsInEverySizeWithoutQmlWarningsAndWithinTheWindow_data(); }
    void noButtonIsCutOffSidewaysByItsPanel()
    {
        QFETCH(QSize, size);
        UiRig rig(size);
        QVERIFY(rig.window);
        QVERIFY(rig.audioTrack.importAudio(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/tone24.wav")));
        rig.drag(rig.canvasPoint(200, 150), rig.canvasPoint(420, 260));
        const auto cutOff = [&](const QString& where) {
            rig.settleMotion();
            QSignalSpy swapped(rig.window, &QQuickWindow::frameSwapped);
            rig.window->update();
            swapped.wait(300);
            QTest::qWait(30);
            QStringList bad;
            for (QQuickItem* it : rig.visualItems()) {
                if (!it->property("spokenName").isValid() || !it->isVisible() || it->width() <= 0)
                    continue;
                bool shown = true;     // invisível por algum ancestral (painel fechado): não conta
                bool scrolls = false;  // numa faixa que rola de lado: dá para trazer com o dedo
                for (QQuickItem* p = it->parentItem(); p; p = p->parentItem()) {
                    shown = shown && p->isVisible() && p->opacity() > 0.01;
                    scrolls = scrolls || (p->inherits("QQuickFlickable") && p->property("contentWidth").toDouble() > p->width() + 1);
                }
                if (!shown || scrolls)
                    continue;
                const QRectF r = it->mapRectToScene(QRectF(0, 0, it->width(), it->height()));
                QString why;
                if (r.left() < -1 || r.right() > size.width() + 1)
                    why = QStringLiteral("fora da janela");
                for (QQuickItem* p = it->parentItem(); p && why.isEmpty(); p = p->parentItem()) {
                    if (!p->clip())
                        continue;
                    const QRectF clip = p->mapRectToScene(QRectF(0, 0, p->width(), p->height()));
                    if (r.left() < clip.left() - 1 || r.right() > clip.right() + 1)
                        why = QStringLiteral("cortado por %1 \"%2\" (%3..%4)")
                                  .arg(QString::fromLatin1(p->metaObject()->className()), p->objectName())
                                  .arg(clip.left()).arg(clip.right());
                }
                if (!why.isEmpty())
                    bad << QStringLiteral("%1 [%2..%3] %4").arg(it->objectName().isEmpty() ? it->property("text").toString() : it->objectName())
                               .arg(r.left()).arg(r.right()).arg(why);
            }
            QVERIFY2(bad.isEmpty(), qPrintable(where + QStringLiteral(": ") + bad.join(QStringLiteral("; "))));
        };
        cutOff(QStringLiteral("editor"));
        // efeitos: um efeito na camada, ajustando com duas chaves (a seção de chaves inteira aparece)
        QVERIFY(rig.click("filtersButton"));
        QTRY_VERIFY(rig.visibleItem("filterPanel"));
        cutOff(QStringLiteral("efeitos"));
        QVERIFY(rig.selection.beginFilter(QStringLiteral("gaussian")) || rig.selection.filtering());
        QVERIFY(rig.selection.confirmFilter());
        QVERIFY(rig.selection.editLayerEffect(0));
        QVERIFY(rig.selection.recordKey());
        rig.controller.selectFrame(2);
        QVERIFY(rig.selection.recordKey());
        cutOff(QStringLiteral("efeitos com chaves"));
        for (const QString& type : {QStringLiteral("noise"), QStringLiteral("outline"), QStringLiteral("boil")}) {
            rig.selection.cancelFilter();
            QVERIFY(rig.selection.beginFilter(type));
            cutOff(QStringLiteral("efeito ") + type);
        }
        rig.selection.cancelFilter();
        QVERIFY(rig.click("filtersButton"));
        // pincéis (com a linha viva e um grupo de ajustes aberto)
        if (rig.click("presetButton") && QTest::qWaitFor([&] { return rig.visibleItem("brushLibraryPanel") != nullptr; }, 2000)) {
            cutOff(QStringLiteral("pincéis"));
            rig.click("presetButton");
        }
        // ajustes (com as licenças), exportar e o menu de adicionar
        if (rig.click("settingsButton")) {
            rig.click("licensesButton");
            cutOff(QStringLiteral("ajustes"));
            rig.click("settingsButton");
        }
        if (rig.click("exportButton")) {
            cutOff(QStringLiteral("exportar"));
            rig.click("closeExportButton");
        }
        if (rig.click("addButton")) {
            cutOff(QStringLiteral("adicionar"));
            rig.click("addButton");
        }
        // a Área de Áudio
        QMetaObject::invokeMethod(rig.window->findChild<QObject*>("timelinePanel"), "audioRequested");
        if (QTest::qWaitFor([&] { return rig.visibleItem("audioArea") != nullptr; }, 2000)) {
            cutOff(QStringLiteral("área de áudio"));
            rig.click("audioAreaClose");
        }
        // o Teatro (com projetos) e a lixeira
        QVERIFY(rig.click("projectsButton"));
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro"));
        for (const QString& n : {QStringLiteral("Caminhada de um personagem bem comprido"), QStringLiteral("Bola")}) {
            QVariantMap spec;
            spec.insert(QStringLiteral("name"), n);
            rig.library.createProject(spec);
        }
        rig.library.refresh();
        cutOff(QStringLiteral("teatro"));
        rig.library.setView(QStringLiteral("todos"));
        QVERIFY(rig.library.removeProject(rig.library.data(rig.library.index(0), ProjectLibrary::PathRole).toString()));
        rig.library.setView(QStringLiteral("lixeira"));
        cutOff(QStringLiteral("lixeira"));
    }

    void everyVisibleButtonHasASpokenName_data() { loadsInEverySizeWithoutQmlWarningsAndWithinTheWindow_data(); }
    void everyVisibleButtonHasASpokenName()
    {
        QFETCH(QSize, size);
        UiRig rig(size);
        QVERIFY(rig.window);
        rig.stage.selectTool(QStringLiteral("select")); // a barra de seleção também
        QTest::qWait(50);
        QStringList missing;
        int buttons = 0;
        for (QQuickItem* it : rig.visualItems()) {
            const QVariant name = it->property("spokenName");
            if (!name.isValid() || !it->isVisible())
                continue;
            ++buttons;
            if (name.toString().isEmpty())
                missing << QStringLiteral("%1 (ícone %2)").arg(it->objectName(), it->property("icon").toString());
        }
        QVERIFY(buttons > 30);
        QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QStringLiteral(", "))));
    }

    // V.3.1, rastros fantasmas no editor de verdade. Abre e fecha o Backstage várias vezes (pelos Ajustes e com o mouse
    // sobre o desenho) e dá zoom pela roda. Depois de cada passo, a área do desenho na janela tem de ser igual à mesma
    // vista pintada do zero: diferença = imagem de um estado anterior que ficou na tela.
    void backstageAndZoomInTheEditorLeaveNoGhost()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QQuickItem* canvas = rig.item("stageCanvas");
        QVERIFY(canvas);
        const QPoint c = UiRig::center(canvas);
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, c + QPoint(-90, -40));
        QTest::mouseMove(rig.window, c + QPoint(0, 10));
        QTest::mouseMove(rig.window, c + QPoint(90, 40));
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, c + QPoint(90, 40));
        const QPoint mouse = c + QPoint(40, -20);
        const auto leftovers = [&rig] { return rig.canvasLeftovers(); };
        const auto wheel = [&](int angle) {
            QWheelEvent event(mouse, rig.window->mapToGlobal(mouse), QPoint(), QPoint(0, angle), Qt::NoButton,
                              Qt::NoModifier, Qt::NoScrollPhase, false);
            QGuiApplication::sendEvent(rig.window, &event);
        };
        const char* margins[] = {"backstage10", "backstage0", "backstage20", "backstage5", "backstage0"};
        const double values[] = {1.0, 0.0, 2.0, 0.5, 0.0};
        for (int round = 0; round < int(std::size(margins)); ++round) {
            // pelos Ajustes, como o usuário faz
            QVERIFY(rig.click("settingsButton"));
            QVERIFY(rig.click(margins[round]));
            QCOMPARE(rig.stage.workspaceExpansion(), values[round]);
            QVERIFY(rig.click("settingsButton"));
            QTest::qWait(400); // o painel termina de sair
            QTest::mouseMove(rig.window, mouse);
            int n = leftovers();
            QVERIFY2(n == 0, qPrintable(QStringLiteral("Ajustes %1: %2 pixels sobrando").arg(QLatin1String(margins[round])).arg(n)));
            // com o mouse sobre o desenho (o caso dos rastros): a margem muda e a vista acompanha
            rig.stage.setWorkspaceExpansion(values[(round + 2) % 5]);
            n = leftovers();
            QVERIFY2(n == 0, qPrintable(QStringLiteral("margem %1 com o mouse sobre o desenho: %2 pixels sobrando").arg(values[(round + 2) % 5]).arg(n)));
            for (int step = 0; step < 3; ++step) {
                wheel(round % 2 ? 120 : -120);
                n = leftovers();
                QVERIFY2(n == 0, qPrintable(QStringLiteral("rodada %1, zoom %2: %3 pixels sobrando").arg(round).arg(step).arg(n)));
            }
        }
    }

    // V.3.1: MP3 pelo menu Adicionar → Áudio (o mesmo caminho do seletor de arquivos). Decodificado pelo próprio FlipPad,
    // aparece na timeline com a forma de onda (tom, pausa, tom), dentro do painel, e continua lá depois de salvar e abrir.
    void anMp3ImportedFromTheMenuShowsItsTrackInTheTimeline()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QVERIFY(!rig.visibleItem("timelineAudioRow"));
        QVERIFY(rig.importer.openFile(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/tom-pausa-tom.mp3"), QStringLiteral("audio")));
        QTRY_VERIFY_WITH_TIMEOUT(rig.audioTrack.decoded() && rig.visibleItem("timelineAudioRow"), 10000);
        QVERIFY2(!rig.audioTrack.status().startsWith(QStringLiteral("Lendo")), qPrintable(rig.audioTrack.status()));
        QCOMPARE(rig.audioTrack.duration(), 1.5);
        const auto checkTrack = [&rig] {
            QQuickItem* panel = rig.visibleItem("timelinePanel");
            QQuickItem* row = rig.visibleItem("timelineAudioRow");
            QQuickItem* wave = rig.visibleItem("timelineWaveform");
            if (!panel || !row || !wave)
                return QStringLiteral("faltou painel, linha ou forma de onda");
            const QRectF p = panel->mapRectToScene(panel->boundingRect());
            const QRectF r = row->mapRectToScene(row->boundingRect());
            if (r.height() < 20 || !p.contains(r.adjusted(1, 1, -1, -1)))
                return QStringLiteral("a linha do áudio sai do painel da timeline: %1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
            const QByteArray peaks = wave->property("peaks").toByteArray();
            if (peaks.size() != 150) // um pico a cada 10 ms
                return QStringLiteral("%1 picos").arg(peaks.size());
            if (uchar(peaks[25]) < 150 || uchar(peaks[75]) > 5 || uchar(peaks[125]) < 150)
                return QStringLiteral("a forma de onda não mostra tom, pausa e tom");
            return QString();
        };
        QString problem = checkTrack();
        QVERIFY2(problem.isEmpty(), qPrintable(problem));

        const QString saved = rig.dir.filePath(QStringLiteral("com-mp3.flipad"));
        QVERIFY(rig.controller.saveProject(saved));
        QVERIFY(rig.controller.newProject());
        QTRY_VERIFY(!rig.visibleItem("timelineAudioRow"));
        QVERIFY(rig.controller.openProject(saved));
        QTRY_VERIFY_WITH_TIMEOUT(rig.audioTrack.decoded() && rig.visibleItem("timelineAudioRow"), 10000);
        problem = checkTrack();
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
    }

    // V.3.1: "imagens importadas deixaram de aparecer". A imagem entrava no quadro (a miniatura da camada mostrava), mas o
    // desenho na tela continuava o de antes: confirmar com o mouse sobre o desenho pedia um repinte inteiro que virava
    // parcial (a mesma causa dos rastros). Agora ela aparece ao colocar, ao confirmar, ao voltar ao quadro e ao reabrir.
    void anImportedImageAppearsOnTheCanvasAndAfterReopening()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QImage picture(320, 180, QImage::Format_RGB32); // vermelho | azul, com um círculo amarelo no meio
        picture.fill(QColor(220, 30, 30));
        {
            QPainter p(&picture);
            p.fillRect(160, 0, 160, 180, QColor(30, 60, 220));
            p.setBrush(QColor(250, 210, 0));
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(160, 90), 50, 50);
        }
        const QString file = rig.dir.filePath(QStringLiteral("figura.png"));
        QVERIFY(picture.save(file));
        QQuickItem* canvas = rig.item("stageCanvas");
        QVERIFY(canvas);
        const QPoint middle = UiRig::center(canvas);
        const QPoint mouse = middle + QPoint(-150, 60); // sobre o desenho, fora da imagem
        const auto yellowInTheMiddle = [&] { // um pouco abaixo do centro: no centro fica o pivô da caixa de transformação
            const QColor c = rig.window->grabWindow().pixelColor(middle + QPoint(0, 16));
            return c.red() > 220 && c.green() > 180 && c.blue() < 60;
        };
        QTest::mouseMove(rig.window, mouse);
        QVERIFY(rig.importer.openFile(file, QStringLiteral("photo")));
        QVERIFY(rig.click("importConfirmButton")); // "Colocar": abre a caixa de transformação
        QTRY_VERIFY(rig.selection.placing());
        QTest::mouseMove(rig.window, mouse);
        QTRY_VERIFY2(yellowInTheMiddle(), "a imagem não aparece enquanto é colocada");
        QCOMPARE(rig.canvasLeftovers(), 0);
        QTest::keyClick(rig.window, Qt::Key_Return); // confirma pelo teclado, com o mouse parado sobre o desenho
        QTRY_VERIFY(!rig.selection.placing());
        QCOMPARE(rig.controller.undoText(), QStringLiteral("Importar imagem"));
        QVERIFY2(yellowInTheMiddle(), "a imagem sumiu do desenho depois de confirmar");
        QCOMPARE(rig.canvasLeftovers(), 0);
        // Mega Update: virou uma camada de imagem, da agulha até o fim (aparece no quadro 2 também); limitada a 1 quadro
        // pelo painel da camada, o quadro 2 fica vazio e voltar ao 1 mostra a imagem de novo
        QVERIFY(rig.mediaLayer.active());
        QTRY_VERIFY(rig.visibleItem("mediaLayerPanel"));
        QVERIFY(rig.controller.document()->setCurrentIndex(1));
        QTRY_VERIFY(yellowInTheMiddle());
        QVERIFY(rig.controller.document()->setCurrentIndex(0));
        QVERIFY(rig.mediaLayer.setFrames(1, 1));
        QVERIFY(rig.controller.document()->setCurrentIndex(1));
        QTRY_VERIFY(!yellowInTheMiddle());
        QVERIFY(rig.controller.document()->setCurrentIndex(0));
        QTRY_VERIFY(yellowInTheMiddle());
        QCOMPARE(rig.canvasLeftovers(), 0);
        // salva, abre outro projeto e reabre: a imagem continua lá
        const QString saved = rig.dir.filePath(QStringLiteral("com-imagem.flipad"));
        QVERIFY(rig.controller.saveProject(saved));
        QVERIFY(rig.controller.newProject());
        QTRY_VERIFY(!yellowInTheMiddle());
        QVERIFY(rig.controller.openProject(saved));
        QTRY_VERIFY2(yellowInTheMiddle(), "a imagem não voltou ao reabrir o projeto");
        QCOMPARE(rig.canvasLeftovers(), 0);
    }

    // V.3.1 (pendente até o Mega Update): a miniatura de cada camada cabe na linha em 16:9, 21:9, 1:1 e 9:16 — antes, em
    // 1:1 e 9:16, ela ficava mais alta que a linha (46 px) e invadia a camada de baixo.
    void layerThumbnailsFitTheirRowInEveryAspectRatio()
    {
        UiRig rig;
        QVERIFY(rig.window);
        for (const QSize size : {QSize(1920, 1080), QSize(2560, 1080), QSize(1080, 1080), QSize(1080, 1920)}) {
            const QString path = rig.library.createProject({{"nome", QStringLiteral("p%1x%2").arg(size.width()).arg(size.height())},
                                                            {"largura", size.width()}, {"altura", size.height()}});
            QVERIFY(!path.isEmpty());
            QVERIFY(rig.controller.openProject(path));
            QCOMPARE(QSize(rig.controller.canvasWidth(), rig.controller.canvasHeight()), size);
            if (rig.sortedByY("layerThumb").isEmpty())
                rig.click("layersButton");
            QTRY_VERIFY(!rig.sortedByY("layerThumb").isEmpty());
            const double aspect = double(size.width()) / size.height();
            for (QQuickItem* thumb : rig.sortedByY("layerThumb")) {
                QTRY_VERIFY(thumb->width() > 0);
                QVERIFY2(thumb->width() <= 52 && thumb->height() <= 34,
                         qPrintable(QStringLiteral("%1 × %2").arg(thumb->width()).arg(thumb->height())));
                QVERIFY2(std::abs(thumb->width() / thumb->height() - aspect) <= 0.08 * aspect, qPrintable(QString::number(aspect)));
                // inteira dentro da própria linha
                QQuickItem* rowItem = thumb;
                while (rowItem && rowItem->height() < 40)
                    rowItem = rowItem->parentItem();
                QVERIFY(rowItem);
                const QRectF inRow = thumb->mapRectToItem(rowItem, QRectF(0, 0, thumb->width(), thumb->height()));
                QVERIFY2(inRow.top() >= 0 && inRow.bottom() <= rowItem->height(),
                         qPrintable(QStringLiteral("%1..%2 de %3").arg(inRow.top()).arg(inRow.bottom()).arg(rowItem->height())));
            }
        }
    }

    // Mega Update: um vídeo entra pelo painel de importação e cada quadro do flipbook mostra o quadro do vídeo; o painel da
    // camada diz a posição no vídeo e prepara a rotoscopia. Sem FFmpeg, a opção aparece apagada, com o motivo.
    void anImportedVideoShowsItsFramesOnTheCanvas()
    {
        UiRig rig;
        QVERIFY(rig.window);
        QVariantMap videoOption;
        for (const QVariant& v : rig.importer.addOptions())
            if (v.toMap().value(QStringLiteral("id")) == QLatin1String("video"))
                videoOption = v.toMap();
        QCOMPARE(videoOption.value(QStringLiteral("available")).toBool(), rig.importer.videoSupported());
        if (!rig.importer.videoSupported())
            QSKIP("compilado sem FFmpeg: a opção Vídeo aparece apagada");
        QQuickItem* canvas = rig.item("stageCanvas");
        QVERIFY(canvas);
        const QPoint middle = UiRig::center(canvas);
        const auto grayInTheMiddle = [&] {
            const QColor c = rig.window->grabWindow().pixelColor(middle + QPoint(0, 16));
            return (c.red() + c.green() + c.blue()) / 3;
        };
        QVERIFY(rig.importer.openFile(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/video-frames.mp4"), QStringLiteral("video")));
        QTRY_VERIFY(rig.visibleItem("videoFramesToggle"));
        QVERIFY(rig.visibleItem("videoAudioToggle")); // o vídeo de teste tem som
        QVERIFY(rig.click("importConfirmButton"));    // "Colocar"
        QTRY_COMPARE(rig.controller.undoText(), QStringLiteral("Importar vídeo"));
        QVERIFY(rig.mediaLayer.active());
        QCOMPARE(rig.controller.document()->currentIndex(), 0); // a agulha fica no começo do vídeo
        QTRY_VERIFY(rig.visibleItem("mediaLayerPanel"));
        QTRY_VERIFY(rig.visibleItem("mediaVideoTime"));
        // quadro 0 do vídeo: quase preto; 1 s depois (quadro 10 do vídeo): cinza médio
        QTRY_VERIFY2(grayInTheMiddle() < 60, qPrintable(QString::number(grayInTheMiddle())));
        const int oneSecond = rig.controller.document()->framesPerSecond();
        QVERIFY(rig.controller.document()->setCurrentIndex(oneSecond));
        QTRY_VERIFY2(grayInTheMiddle() > 90 && grayInTheMiddle() < 150, qPrintable(QString::number(grayInTheMiddle())));
        QTRY_VERIFY2(rig.mediaLayer.videoTime().startsWith(QStringLiteral("0:01")), qPrintable(rig.mediaLayer.videoTime()));
        // rotoscopia: o vídeo fica a 50% e bloqueado, com uma camada de desenho nova por cima, já selecionada
        const int layers = rig.controller.document()->layerCount();
        QVERIFY(rig.click("mediaRotoscope"));
        QTRY_COMPARE(rig.controller.document()->layerCount(), layers + 1);
        QCOMPARE(rig.controller.undoText(), QStringLiteral("Preparar rotoscopia"));
        QTRY_VERIFY(!rig.visibleItem("mediaLayerPanel")); // a camada atual agora é de desenho
        QCOMPARE(rig.controller.drawBlockReason(), QString());
        QCOMPARE(rig.canvasLeftovers(), 0);
    }
};

QTEST_MAIN(TstUi)
#include "tst_ui.moc"
