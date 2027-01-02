// Ferramenta de desenvolvimento (não faz parte do produto): o PROTÓTIPO 3D do editor (dez/2026) — qml/Prototipo3D.qml.
//
//   flippad_prototipo                         abre a janela (ao vivo: a demonstração toca e os botões respondem)
//   flippad_prototipo --out a.png --at 4.5    um quadro da demonstração (determinístico)
//   flippad_prototipo --video pasta --fps 30  todos os quadros da demonstração em JPEG (o vídeo sai com o ffmpeg)
//
// Sem tela (servidor, testes), use QT_QPA_PLATFORM=offscreen e QT_QUICK_BACKEND=software.
#include <QCommandLineParser>
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QUrl>

#include <cmath>
#include <cstdio>

#include "app/QmlTypes.h"

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Protótipo 3D do editor do FlipPad (papercraft)"));
    parser.addOption({"out", "grava um quadro (PNG)", "arquivo"});
    parser.addOption({"at", "instante da demonstração (s) para --out", "t", "1.8"});
    parser.addOption({"size", "tamanho da janela (LxA)", "tamanho", "1344x756"});
    parser.addOption({"video", "grava os quadros da demonstração (JPEG) nesta pasta", "pasta"});
    parser.addOption({"fps", "quadros por segundo do --video", "n", "30"});
    parser.addOption({"from", "começo do --video (s)", "t", "0"});
    parser.addOption({"to", "fim do --video (s; -1 = a demonstração inteira)", "t", "-1"});
    parser.addOption({"time", "mede o tempo de cada quadro (ms) no --video"});
    parser.addHelpOption();
    parser.process(app);

    flippad::registerQmlTypes();
    QQuickView view;
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    const QStringList wh = parser.value("size").split(u'x');
    view.resize(wh.value(0).toInt(), wh.value(1).toInt());
    view.setColor(QColor(0xE9, 0xD5, 0xB1));
    view.setSource(QUrl::fromLocalFile(QStringLiteral(FLIPPAD_QML_DIR "/Prototipo3D.qml")));
    if (view.status() != QQuickView::Ready || !view.rootObject()) {
        for (const QQmlError& e : view.errors())
            std::fprintf(stderr, "%s\n", qPrintable(e.toString()));
        return 2;
    }
    QObject* root = view.rootObject();
    QObject::connect(root, SIGNAL(closeRequested()), &app, SLOT(quit()));

    const auto frameAt = [&](double t) {
        root->setProperty("demoTime", t);
        QCoreApplication::processEvents();
        return view.grabWindow();
    };
    if (parser.isSet("out")) {
        view.show();
        frameAt(parser.value("at").toDouble()); // a primeira pintura de cada peça fica fora da medida
        const QImage img = frameAt(parser.value("at").toDouble());
        return img.save(parser.value("out")) ? 0 : 1;
    }
    if (parser.isSet("video")) {
        view.show();
        const QString dir = parser.value("video");
        QDir().mkpath(dir);
        const double fps = std::max(1.0, parser.value("fps").toDouble());
        const double from = parser.value("from").toDouble();
        double to = parser.value("to").toDouble();
        if (to < 0)
            to = root->property("demoLength").toDouble();
        const int frames = int(std::floor((to - from) * fps)) + 1;
        double total = 0, worst = 0;
        for (int i = 0; i < frames; ++i) {
            QElapsedTimer clock;
            clock.start();
            const QImage img = frameAt(from + i / fps);
            const double ms = clock.nsecsElapsed() / 1e6;
            total += ms;
            worst = std::max(worst, ms);
            if (!img.save(QStringLiteral("%1/q%2.jpg").arg(dir).arg(i, 5, 10, QLatin1Char('0')), "JPG", 92))
                return 1;
        }
        if (parser.isSet("time"))
            std::printf("%d quadros; média %.1f ms, pior %.1f ms (pintura + captura, renderizador de software)\n", frames,
                        total / std::max(1, frames), worst);
        return 0;
    }
    view.show();
    return app.exec();
}
