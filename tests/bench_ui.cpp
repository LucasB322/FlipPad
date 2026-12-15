// Medições com a INTERFACE COMPLETA (QML + cena gráfica de verdade): latência do evento de entrada até o quadro
// desenhado e FPS efetivo da reprodução. Só imprime números medidos (não é um teste). Uso (Release):
//   QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ./bench_ui [--frames 100] [--strokes 20] [--fps 12,24,30]
//                                                                   [--samples 300] [--no-prefetch]
// Num aparelho/GPU real rode com a plataforma nativa (sem essas variáveis) e compare: os números daqui valem só para
// o equipamento identificado na primeira linha da saída (renderização por software, sem GPU).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include <QCommandLineParser>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QThread>
#include <QTimer>

#include "app/EditorController.h"
#include "app/QmlTypes.h"
#include "rendering/DrawingCanvasItem.h"

using namespace flippad;

namespace {

struct Stats {
    double mean = 0, p50 = 0, p95 = 0, max = 0;
    size_t n = 0;
};

Stats stats(std::vector<double> v)
{
    Stats s;
    s.n = v.size();
    if (v.empty())
        return s;
    std::sort(v.begin(), v.end());
    double sum = 0;
    for (double x : v)
        sum += x;
    s.mean = sum / double(v.size());
    s.p50 = v[v.size() / 2];
    s.p95 = v[size_t(double(v.size() - 1) * 0.95)];
    s.max = v.back();
    return s;
}

QString fmt(const Stats& s)
{
    return QStringLiteral("média %1 · p50 %2 · p95 %3 · máx %4 ms (n=%5)")
        .arg(s.mean, 0, 'f', 2).arg(s.p50, 0, 'f', 2).arg(s.p95, 0, 'f', 2).arg(s.max, 0, 'f', 2).arg(s.n);
}

void say(const QString& line) { std::fprintf(stdout, "%s\n", qPrintable(line)); std::fflush(stdout); }

double rssMiB()
{
    QFile f(QStringLiteral("/proc/self/status")); // Linux; nos outros sistemas fica zerado
    if (f.open(QIODevice::ReadOnly)) {
        for (const QByteArray& l : f.readAll().split('\n'))
            if (l.startsWith("VmRSS:"))
                return l.mid(6).trimmed().split(' ').first().toDouble() / 1024.0;
    }
    return 0;
}

void fillProject(EditorController& c, int frames, int strokesPerCel)
{
    while (c.frameCount() < frames)
        c.addFrame();
    AnimationDocument* d = c.document();
    QRandomGenerator rng(2026);
    for (int f = 0; f < d->frameCount(); ++f) {
        for (int l = 1; l < 4; ++l) {
            QList<Stroke> list;
            for (int i = 0; i < strokesPerCel; ++i) {
                Stroke st;
                st.id = d->allocateStrokeId();
                st.brush.width = float(3 + i % 7);
                st.brush.color = QColor::fromRgb(int(rng.bounded(256u)), int(rng.bounded(256u)), int(rng.bounded(256u)));
                double x = 100 + rng.bounded(760u), y = 80 + rng.bounded(380u);
                for (int k = 0; k < 25; ++k) {
                    x += int(rng.bounded(17u)) - 8;
                    y += int(rng.bounded(17u)) - 8;
                    st.points.append(StrokePoint{float(x), float(y), 0.5f});
                }
                list.append(std::move(st));
            }
            d->setCel(d->frameAt(f).id(), d->layerAt(l).id, CelContent::create(d->allocateContentId(), std::move(list)));
        }
    }
}

} // namespace

int main(int argc, char* argv[])
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCommandLineParser parser;
    parser.addOption({"frames", "número de quadros", "n", "100"});
    parser.addOption({"strokes", "traços por célula (camadas 2-4)", "n", "20"});
    parser.addOption({"fps", "taxas de reprodução a medir, separadas por vírgula", "lista", "12,24,30"});
    parser.addOption({"samples", "amostras de caneta para a latência", "n", "300"});
    parser.addOption({"no-prefetch", "desliga a pré-carga em segundo plano"});
    parser.addOption({"prefetch", "força a pré-carga ligada (por padrão só liga com 2 ou mais núcleos)"});
    parser.process(app);

    QString cpu;
    QFile ci(QStringLiteral("/proc/cpuinfo"));
    if (ci.open(QIODevice::ReadOnly)) {
        for (const QByteArray& l : ci.readAll().split('\n'))
            if (l.startsWith("model name")) {
                cpu = QString::fromUtf8(l.mid(l.indexOf(':') + 1).trimmed());
                break;
            }
    }
    AnimationSettings settings; // 960x540
    EditorController controller(settings, 1);
    controller.setProjectsFolder(QDir::tempPath() + QStringLiteral("/flippad-bench-ui"));
    const double rss0 = rssMiB();
    fillProject(controller, parser.value("frames").toInt(), parser.value("strokes").toInt());
    controller.selectFrame(0);
    if (parser.isSet("no-prefetch"))
        controller.renderer()->setPrefetchEnabled(false);
    else if (parser.isSet("prefetch"))
        controller.renderer()->setPrefetchEnabled(true);

    say(QString("== FlipPad interface completa | %1 quadros, %2 traços/célula | janela 1180x720 | canvas 960x540 | CPU: %3 | núcleos: %4 |"
                " Qt %5 | plataforma %6 | backend Qt Quick: %7 | pré-carga %8 ==")
            .arg(parser.value("frames")).arg(parser.value("strokes")).arg(cpu).arg(QThread::idealThreadCount())
            .arg(QString::fromLatin1(qVersion())).arg(QGuiApplication::platformName())
            .arg(qEnvironmentVariableIsEmpty("QT_QUICK_BACKEND") ? "padrão" : QString::fromLocal8Bit(qgetenv("QT_QUICK_BACKEND")))
            .arg(controller.renderer()->prefetchEnabled() ? "ligada" : "DESLIGADA"));


    registerQmlTypes();
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &controller);
    engine.load(QUrl::fromLocalFile(QStringLiteral(FLIPPAD_QML_DIR "/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 2;
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    window->resize(1180, 720);
    window->show();

    QElapsedTimer clock;
    clock.start();
    int swaps = 0;
    qint64 lastSwapNs = 0;
    QObject::connect(window, &QQuickWindow::frameSwapped, window, [&] {
        ++swaps;
        lastSwapNs = clock.nsecsElapsed();
    });
    const auto pump = [&](int ms) { // processa eventos (e portanto desenha) por `ms`
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    };
    for (int i = 0; i < 100 && swaps < 2; ++i)
        pump(50); // 1º quadro (carrega a interface e o 1º raster)
    if (swaps < 2) {
        say("FALHOU: a janela não desenhou quadros (frameSwapped não foi emitido)");
        return 3;
    }
    say(QString("M interface carregada: RSS +%1 MiB sobre o início (projeto de %2 quadros + QML)").arg(rssMiB() - rss0, 0, 'f', 0).arg(controller.frameCount()));

    // ------------------------------------------------------------------ latência caneta -> imagem
    auto* canvas = window->findChild<DrawingCanvasItem*>();
    if (!canvas) {
        say("FALHOU: item de desenho não encontrado");
        return 4;
    }
    const QPointF center = canvas->mapToScene(QPointF(canvas->width() / 2, canvas->height() / 2));
    const double radius = std::min(canvas->width(), canvas->height()) * 0.35;
    const auto send = [&](QEvent::Type type, QPointF p) {
        const Qt::MouseButton button = Qt::LeftButton;
        const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
        QMouseEvent ev(type, p, p, window->mapToGlobal(p), button, buttons, Qt::NoModifier);
        QCoreApplication::sendEvent(window, &ev);
    };
    std::vector<double> toEngine, toImage, release;
    int timeouts = 0;
    const int total = parser.value("samples").toInt();
    const int strokes = 3, perStroke = std::max(10, total / strokes);
    controller.setBrushWidth(8);
    for (int s = 0; s < strokes; ++s) {
        const double phase = s * 1.7;
        auto at = [&](int i) {
            const double a = phase + double(i) * 0.09;
            return center + QPointF(std::cos(a) * radius * (0.4 + 0.6 * std::fabs(std::sin(a * 0.5))), std::sin(a) * radius * 0.8);
        };
        send(QEvent::MouseButtonPress, at(0));
        pump(30);
        for (int i = 1; i < perStroke; ++i) {
            const int before = swaps;
            QElapsedTimer t;
            t.start();
            const qint64 t0 = clock.nsecsElapsed();
            send(QEvent::MouseMove, at(i));
            toEngine.push_back(double(t.nsecsElapsed()) / 1e6); // despacho do evento + motor (addSample)
            while (swaps == before && clock.nsecsElapsed() - t0 < 500'000'000)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 2);
            if (swaps == before)
                ++timeouts;
            else
                toImage.push_back(double(lastSwapNs - t0) / 1e6); // até o quadro com o novo trecho do traço
        }
        QElapsedTimer t;
        t.start();
        send(QEvent::MouseButtonRelease, at(perStroke));
        release.push_back(double(t.nsecsElapsed()) / 1e6);
        pump(50);
    }
    say(QString("L caneta -> imagem (%1 amostras em %2 traços; %3 sem quadro em 500 ms): %4").arg(toImage.size()).arg(strokes).arg(timeouts).arg(fmt(stats(toImage))));
    say(QString("L evento -> motor (despacho + addSample, sem desenhar): %1").arg(fmt(stats(toEngine))));
    say(QString("L soltar a caneta (fechar o traço: conteúdo novo, histórico, raster): %1").arg(fmt(stats(release))));

    // ------------------------------------------------------------------ reprodução
    controller.playback()->setLoop(true);
    for (const QString& token : parser.value("fps").split(',', Qt::SkipEmptyParts)) {
        const int fps = token.trimmed().toInt();
        if (fps <= 0)
            continue;
        controller.setFps(fps);
        controller.selectFrame(0);
        pump(200);
        std::vector<double> gaps;
        qint64 lastChange = 0;
        int changes = 0;
        QObject::connect(controller.document(), &AnimationDocument::currentFrameChanged, window, [&](quint64, int) {
            const qint64 now = clock.nsecsElapsed();
            if (lastChange)
                gaps.push_back(double(now - lastChange) / 1e6);
            lastChange = now;
            ++changes;
        });
        const int swapsBefore = swaps;
        QElapsedTimer run;
        run.start();
        controller.play();
        pump(4000);
        controller.pause();
        const double seconds = double(run.nsecsElapsed()) / 1e9;
        const double period = 1000.0 / fps;
        const Stats g = stats(gaps);
        say(QString("F %1 fps (período %2 ms): quadros avançados %3 em %4 s = %5 fps efetivos | imagens desenhadas %6 (%7/s) |"
                    " intervalo entre quadros: %8 | ticks pulados pelo relógio: %9")
                .arg(fps).arg(period, 0, 'f', 1).arg(changes).arg(seconds, 0, 'f', 1).arg(changes / seconds, 0, 'f', 1)
                .arg(swaps - swapsBefore).arg((swaps - swapsBefore) / seconds, 0, 'f', 1).arg(fmt(g))
                .arg(controller.playback()->skippedTicks()));
        QObject::disconnect(controller.document(), &AnimationDocument::currentFrameChanged, window, nullptr);
    }
    say(QString("M ao final: RSS +%1 MiB sobre o início").arg(rssMiB() - rss0, 0, 'f', 0));
    return 0;
}
