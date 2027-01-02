// Ferramenta de desenvolvimento: grava a PaperCraft de verdade QUADRO A QUADRO, no passo de um filme (60 por segundo),
// qualquer que seja a velocidade da máquina. As animações do Qt andam por um relógio próprio (StepDriver), e as ações são
// eventos de mouse reais na janela. Serve para revisar o movimento e para as imagens da documentação.
//
//   papercraft_filme --out quadros/ [--cena abertura|montagem|uso|tudo] [--size 1344x756] [--poses 100,300,...] [--projeto x.flipad]
//
// Sem mais nada, desenha por software. Com uma placa de vídeo (ou o OpenGL do Mesa): QT_QUICK_BACKEND=rhi QT_QPA_PLATFORM=xcb.
//   ffmpeg -framerate 60 -i quadros/%05d.png -pix_fmt yuv420p filme.mp4
#include <QAnimationDriver>
#include <QCommandLineParser>
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

#include "AssemblyClock.h"
#include "DioramaItem.h"
#include "app/AppShell.h"
#include "app/AudioController.h"
#include "app/AudioLibrary.h"
#include "app/BrushController.h"
#include "app/EditorController.h"
#include "app/ExportController.h"
#include "app/FontLibrary.h"
#include "app/GesturePreferences.h"
#include "app/ImportController.h"
#include "app/IncubationDriver.h"
#include "app/Keymap.h"
#include "app/MediaLayerController.h"
#include "app/QmlTypes.h"
#include "app/SelectionController.h"
#include "app/StageController.h"
#include "app/TextController.h"
#include "app/TimelineController.h"
#include "app/WorkspaceLayout.h"
#include "library/ProjectLibrary.h"

using namespace flippad;

namespace {

class StepDriver : public QAnimationDriver {
public:
    void step(int ms)
    {
        now_ += ms;
        advanceAnimation();
    }
    void advance() override { advanceAnimation(); }
    qint64 elapsed() const override { return now_ - from_; } // desde a partida, como o Qt pede (senão a animação pula para o fim)
    qint64 now() const { return now_; }

protected:
    void start() override
    {
        from_ = now_;
        QAnimationDriver::start();
    }

private:
    qint64 now_ = 0, from_ = 0;
};

void allItems(QQuickItem* root, QList<QQuickItem*>* out)
{
    for (QQuickItem* c : root->childItems()) {
        out->append(c);
        allItems(c, out);
    }
}

struct Film {
    QQuickWindow* window = nullptr;
    StepDriver driver;
    QString dir;
    int count = 0;
    double carry = 0;
    QPointF pointer{-100, -100}; // o cursor desenhado no filme
    bool down = false, showPointer = false, finger = false; // (no celular, a ponta do dedo no lugar da seta)
    qint64 slowest = 0, total = 0;

    void frame()
    {
        QElapsedTimer t;
        t.start();
        carry += 1000.0 / 60.0;
        const int ms = int(carry);
        carry -= ms;
        driver.step(ms);
        QCoreApplication::processEvents();
        QImage shot = window->grabWindow().convertToFormat(QImage::Format_RGB32);
        const qint64 took = t.nsecsElapsed();
        slowest = std::max(slowest, took);
        total += took;
        const double k = shot.width() / (window->width() * shot.devicePixelRatio()); // na densidade da imagem
        if (showPointer && finger) {
            QPainter p(&shot);
            p.scale(k, k);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(QColor(255, 255, 255, 220), 2));
            p.setBrush(QColor(40, 90, 160, down ? 150 : 60));
            p.drawEllipse(pointer, down ? 14 : 17, down ? 14 : 17);
        } else if (showPointer) {
            QPainter p(&shot);
            p.scale(k, k);
            p.setRenderHint(QPainter::Antialiasing);
            p.translate(pointer);
            QPainterPath arrow;
            arrow.addPolygon(QPolygonF{{0, 0}, {0, 19}, {4.6, 14.8}, {7.6, 21.6}, {10.8, 20.2}, {7.8, 13.6}, {13.6, 13.4}});
            arrow.closeSubpath();
            if (down)
                p.setBrush(QColor(255, 210, 90)), p.setPen(Qt::NoPen), p.drawEllipse(QPointF(0, 0), 9, 9);
            p.setPen(QPen(Qt::white, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(QColor(30, 30, 34));
            p.drawPath(arrow);
        }
        if (!dir.isEmpty())
            shot.save(QStringLiteral("%1/%2.png").arg(dir).arg(count, 5, 10, QLatin1Char('0')));
        ++count;
    }
    void wait(int frames)
    {
        for (int i = 0; i < frames; ++i)
            frame();
    }
    QQuickItem* item(const char* name) const
    {
        QList<QQuickItem*> all;
        allItems(window->contentItem(), &all);
        for (QQuickItem* i : std::as_const(all))
            if (i->objectName() == QLatin1String(name) && i->isVisible())
                return i;
        return nullptr;
    }
    static QPointF center(QQuickItem* i) { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)); }
    void send(QEvent::Type type, Qt::MouseButton button)
    {
        QMouseEvent e(type, pointer, window->mapToGlobal(pointer), button,
                      type == QEvent::MouseButtonRelease ? Qt::NoButton : (down ? Qt::LeftButton : Qt::NoButton), Qt::NoModifier);
        e.setTimestamp(1000 + driver.now()); // o tempo do filme (dois cliques distantes não viram duplo clique)
        QCoreApplication::sendEvent(window, &e);
    }
    void moveTo(QPointF to, int frames)
    {
        const QPointF from = pointer.x() < 0 ? QPointF(window->width() * 0.5, window->height() * 0.62) : pointer;
        for (int i = 1; i <= frames; ++i) {
            const double x = double(i) / frames, k = x * x * (3 - 2 * x);
            pointer = from + (to - from) * k;
            send(QEvent::MouseMove, Qt::NoButton);
            frame();
        }
    }
    void press()
    {
        down = true;
        send(QEvent::MouseButtonPress, Qt::LeftButton);
    }
    void release()
    {
        send(QEvent::MouseButtonRelease, Qt::LeftButton);
        down = false;
    }
    bool click(const char* name, int after = 26, int travel = 16)
    {
        QQuickItem* i = item(name);
        if (!i) {
            qWarning("filme: não achei \"%s\"", name);
            return false;
        }
        moveTo(center(i), travel);
        press();
        wait(4);
        release();
        wait(after);
        return true;
    }
    void drag(const char* name, QPointF by, int frames)
    {
        QQuickItem* i = item(name);
        if (!i) {
            qWarning("filme: não achei \"%s\"", name);
            return;
        }
        moveTo(center(i), 14);
        press();
        wait(5);
        moveTo(pointer + by, frames);
        wait(4);
        release();
        wait(14);
    }
};

} // namespace

int main(int argc, char* argv[])
{
    if (qEnvironmentVariableIsEmpty("QT_QUICK_BACKEND"))
        qputenv("QT_QUICK_BACKEND", "software");
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCommandLineParser parser;
    parser.addOption({"out", "pasta dos quadros (PNG)", "pasta", "quadros"});
    parser.addOption({"size", "tamanho da janela (LxA)", "tamanho", "1344x756"});
    parser.addOption({"cena", "abertura, montagem, uso ou tudo (montagem e uso)", "cena", "tudo"});
    parser.addOption({"poses", "em vez do filme, para a montagem nestes instantes (ms, separados por vírgula)", "lista"});
    parser.addOption({"projeto", "projeto .flipad a abrir", "arquivo", FLIPPAD_EXAMPLES_DIR "/01-personagem-e-camadas.flipad"});
    parser.process(app);

    QTemporaryDir tmp; // nada do usuário é lido nem gravado
    const auto at = [&](const char* n) { return tmp.filePath(QString::fromUtf8(n)); };
    const QString prefs = at("papercraft.ini");
    EditorController controller(AnimationSettings{}, 3);
    controller.setProjectsFolder(at("projetos"));
    if (!controller.openProject(parser.value("projeto")))
        qWarning("filme: não abri %s", qPrintable(parser.value("projeto")));
    StageController stage(&controller, prefs);
    ExportController exporter(&controller);
    BrushController brushes(&controller, &stage, at("pinceis"));
    TimelineController timeline(&controller, at("timeline.ini"));
    SelectionController selection(&controller, &stage);
    selection.setTimeline(&timeline);
    GesturePreferences gestures(stage.viewport(), prefs);
    Keymap keymap(prefs);
    FontLibrary fonts(at("Fontes"));
    TextController textTool(&controller, &stage, &fonts);
    AudioController audioTrack(&controller);
    AudioLibrary sounds(at("Sons"), &audioTrack);
    ImportController importer(&controller, &stage, &selection, &textTool, &audioTrack);
    MediaLayerController mediaLayer(&controller);
    mediaLayer.setAudio(&audioTrack);
    ProjectLibrary library(at("projetos"));
    AppShell shell(&controller, &library, prefs);
    WorkspaceLayout workspace(shell.settings(), &stage);
    registerQmlTypes();

    const bool opening = parser.value("cena") == QLatin1String("abertura");
    if (opening) { // o Teatro com alguns projetos, como o de quem já usa
        QDir().mkpath(at("projetos"));
        const QDir examples(QStringLiteral(FLIPPAD_EXAMPLES_DIR));
        for (const QString& f : examples.entryList({QStringLiteral("*.flipad")}, QDir::Files, QDir::Name))
            QFile::copy(examples.filePath(f), at("projetos") + u'/' + f);
        library.refresh();
        library.waitForThumbnails(30000);
        shell.start();
    }

    Film film;
    film.driver.install();
    IncubationDriver incubator; // (vive mais que o motor)
    QQmlApplicationEngine engine;
    if (opening) // a interface monta por trás da abertura, em fatias, como no aplicativo
        engine.setIncubationController(&incubator);
    const std::initializer_list<std::pair<const char*, QObject*>> context = {
        {"shell", &shell}, {"library", &library}, {"editor", &controller}, {"stage", &stage}, {"workspace", &workspace},
        {"exporter", &exporter}, {"brushes", &brushes}, {"timeline", &timeline}, {"selection", &selection}, {"gestures", &gestures},
        {"keymap", &keymap}, {"importer", &importer}, {"textTool", &textTool}, {"audioTrack", &audioTrack}, {"soundLibrary", &sounds},
        {"mediaLayer", &mediaLayer}};
    for (const auto& [name, object] : context)
        engine.rootContext()->setContextProperty(QString::fromLatin1(name), object);
    ExportController::installImageProvider(&engine, &exporter);
    BrushController::installImageProvider(&engine, &brushes);
    engine.load(QUrl::fromLocalFile(QStringLiteral(FLIPPAD_QML_DIR "/Main.qml")));
    film.window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
    if (!film.window)
        return 2;
    const QStringList size = parser.value("size").split(u'x');
    film.window->resize(size.value(0).toInt(), size.value(1).toInt());
    film.window->show();
    QDir().mkpath(parser.value("out"));
    if (opening) {
        film.dir = parser.value("out");
        auto* model = film.window->findChild<papercraft::DioramaItem*>(QStringLiteral("splashModel"));
        if (!model)
            return 3;
        int readyAt = -1;
        while (shell.screen() == QLatin1String("abertura") && film.count < 1200) {
            film.frame();
            if (readyAt < 0 && shell.interfaceReady())
                readyAt = film.count;
        }
        const int frames = film.count;
        film.wait(45); // o Teatro
        std::printf("abertura: %d quadros (%.2f s), interface pronta no quadro %d, %d texturas; média %.1f ms, pior %.1f ms por quadro\n",
                    frames, frames / 60.0, readyAt, model->texturesMade(), film.total / 1e6 / film.count, film.slowest / 1e6);
        return shell.screen() == QLatin1String("teatro") ? 0 : 4;
    }
    auto* assembly = film.window->findChild<papercraft::AssemblyClock*>(QStringLiteral("assemblyClock"));
    if (!assembly)
        return 3;

    if (parser.isSet("poses")) {
        QCoreApplication::processEvents();
        for (const QString& ms : parser.value("poses").split(u',')) {
            assembly->pose(ms.toDouble());
            film.window->grabWindow().save(QStringLiteral("%1/pose-%2.png").arg(parser.value("out"), ms));
        }
        return 0;
    }
    const QString scene = parser.value("cena");
    // antes do filme: pinta tudo uma vez (os moldes ficam prontos), com as peças fora da mesa
    assembly->pose(0);
    film.window->grabWindow();
    film.dir = parser.value("out");
    if (scene != QLatin1String("uso")) {
        film.wait(12);
        film.slowest = film.total = 0;
        const int first = film.count;
        assembly->prepare();
        assembly->start();
        film.wait(int(std::ceil(papercraft::AssemblyClock::kTotalMs / 1000.0 * 60)) + 2);
        std::printf("montagem: %d quadros, média %.1f ms, pior %.1f ms\n", film.count - first, film.total / 1e6 / (film.count - first), film.slowest / 1e6);
        film.wait(50);
    }
    assembly->finish();
    film.finger = film.window->width() < 700;
    if (scene != QLatin1String("montagem") && film.finger) {
        film.showPointer = true;
        film.wait(8);
        film.click("presetButton", 34);                // a biblioteca de pincéis
        film.drag("pinceisTab", QPointF(12, 70), 26);  // segue o dedo
        film.click("pinceisMinimize", 24);             // recolhe para a ficha...
        film.click("trayTab_pinceis", 30);             // ...e volta
        film.click("pinceisMinimize", 24);
        film.click("layersButton", 30);                // as camadas, abertas e fechadas
        film.click("layersButton", 24);
        film.drag("timelinePullTab", QPointF(0, 70), 26);
        film.click("timelineFoldButton", 34);
        film.click("timelineFoldButton", 40);
        film.wait(16);
    } else if (scene != QLatin1String("montagem")) {
        film.showPointer = true;
        film.wait(8);
        film.click("presetButton", 34);              // a biblioteca de pincéis sai do lugar de encaixe
        film.drag("pinceisTab", QPointF(260, 60), 34); // segue o cursor
        film.click("settingsButton", 30);            // outra janela, por cima
        film.click("pinceisTab", 14);                // a tocada vem para a frente
        film.drag("pinceisResize", QPointF(60, -70), 24);
        film.click("pinceisMinimize", 24);           // recolhe para a ficha...
        film.click("trayTab_pinceis", 30);           // ...e volta
        film.click("settingsButton", 5, 16);         // abre e fecha depressa, no meio do movimento
        film.click("settingsButton", 5, 1);
        film.click("settingsButton", 22, 1);
        film.click("presetButton", 26);
        film.drag("timelinePullTab", QPointF(0, 60), 26); // a divisa segue o gesto
        film.click("timelineFoldButton", 34);        // o caderno desce para fora da mesa
        film.click("timelineFoldButton", 34);        // e volta
        film.click("layersButton", 24);
        film.click("layersButton", 30);
        film.wait(20);
    }
    std::printf("filme: %d quadros em %s\n", film.count, qPrintable(film.dir));
    return 0;
}
