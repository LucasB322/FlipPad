// FlipPad — versão PaperCraft. A estrutura de inicialização é a MESMA do aplicativo atual (src/app/main.cpp): os
// mesmos controladores, na mesma ordem, com os mesmos nomes no QML; muda só a interface carregada (a pasta PaperCraft/qml)
// e o arquivo de preferências da interface (papercraft.ini), para uma versão não mexer na organização da outra. Projetos,
// pincéis, sons e fontes são os mesmos no computador.
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QScreen>
#include <QSGRendererInterface>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QDir>

#include <algorithm>
#include <cstdio>

#include "app/AudioController.h"
#include "app/AudioLibrary.h"
#include "app/MediaLayerController.h"
#include "app/BrushController.h"
#include "app/FontLibrary.h"
#include "app/ImportController.h"
#include "app/TextController.h"
#include "app/TimelineController.h"
#include "app/EditorController.h"
#include "app/ExportController.h"
#include "app/AutosaveController.h"

#include <optional>
#include "app/StageController.h"
#include "app/QmlTypes.h"
#include "app/SelectionController.h"
#include "app/GesturePreferences.h"
#include "app/Keymap.h"
#include "app/SelfTest.h"
#include "app/AppShell.h"
#include "app/IncubationDriver.h"
#include "app/StartupLog.h"
#include "app/WorkspaceLayout.h"
#include "domain/SimdState.h"
#include "library/ProjectLibrary.h"
#include "LanguageService.h"
#include "Microphone.h"
#include "PaperCraftTypes.h"

namespace {

QString graphicsApiName(QSGRendererInterface::GraphicsApi api)
{
    switch (api) {
    case QSGRendererInterface::Software: return QStringLiteral("software");
    case QSGRendererInterface::OpenGL: return QStringLiteral("OpenGL/OpenGL ES");
    case QSGRendererInterface::Direct3D11: return QStringLiteral("Direct3D 11");
    case QSGRendererInterface::Vulkan: return QStringLiteral("Vulkan");
    case QSGRendererInterface::Metal: return QStringLiteral("Metal");
    default: return QStringLiteral("outra (%1)").arg(int(api));
    }
}

// `--startup-check[=segundos]`: abre como sempre e sai com 0 quando a abertura termina (Teatro ou editor na tela),
// 3 se a interface não montar e 4 se o tempo acabar; o registro da abertura vai para a saída padrão. Usado pelo
// tst_startup (a inicialização de verdade, deste main) e por quem quiser conferir uma instalação.
int startupCheckSeconds(const QStringList& args)
{
    for (const QString& a : args) {
        if (a == QLatin1String("--startup-check"))
            return 60;
        if (a.startsWith(QLatin1String("--startup-check=")))
            return std::max(1, a.mid(16).toInt());
    }
    return 0;
}

// O registro sai em UTF-8 em todo sistema (qPrintable, no Windows, usa a página de código antiga: os acentos chegavam
// quebrados a quem lê a saída, como o tst_startup).
void printLog(const flippad::StartupLog& log)
{
    std::fprintf(stdout, "%s\n", log.text().toUtf8().constData());
    std::fflush(stdout);
}

} // namespace


int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    flippad::resetSimdState(); // as linhas criadas daqui em diante começam sem a penalidade do AVX "sujo" (SimdState.h)
    QGuiApplication::setApplicationName(QStringLiteral("FlipPad"));
    QGuiApplication::setOrganizationName(QStringLiteral("FlipPad"));
    QGuiApplication::setApplicationVersion(QStringLiteral(FLIPPAD_APP_VERSION));
    const QStringList args = QCoreApplication::arguments();
    const int selfTestAt = int(args.indexOf(QStringLiteral("--self-test")));
    const int checkSeconds = startupCheckSeconds(args);
    QTemporaryDir selfTestBrushes;
    if (selfTestAt >= 0)
        qputenv("FLIPPAD_SEM_MONTAGEM", "1"); // o autoteste captura a tela logo: sem a montagem do ateliê

    // Correção do Android (dez/2026): cada etapa da abertura fica registrada (console/logcat e arquivo), com os erros
    // do QML. No autoteste o arquivo vai para a pasta descartável.
    flippad::StartupLog startupLog(selfTestAt >= 0 ? selfTestBrushes.filePath(QStringLiteral("abertura.txt"))
                                                   : flippad::StartupLog::defaultPath());
    startupLog.mark(QStringLiteral("FlipPad PaperCraft %1 iniciando · Qt %2 · %3 · %4")
                        .arg(QStringLiteral(FLIPPAD_APP_VERSION), QString::fromLatin1(qVersion()),
                             QSysInfo::prettyProductName(), QSysInfo::buildCpuArchitecture()));

    flippad::papercraft::registerTypes(); // (já rodou na partida; aqui fica explícito)
    flippad::registerQmlTypes();
    // preferências desta interface num arquivo próprio, ao lado do da versão anterior
    const QString prefsDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(prefsDir);
    const QString prefsPath = selfTestAt >= 0 ? selfTestBrushes.filePath(QStringLiteral("papercraft.ini"))
                                              : prefsDir + QStringLiteral("/papercraft.ini");
    flippad::papercraft::LanguageService::applySaved(prefsPath); // antes dos controladores: o projeto novo já nasce no idioma
    flippad::EditorController editor; // documento novo: 960x540, 12 fps, 3 quadros, 4 camadas
    flippad::StageController stage(&editor, prefsPath); // Stage/Backstage, divisor, tela cheia, timecode, preferências de interface
    flippad::ExportController exporter(&editor);
    // `flippad --self-test captura.png`: teste de aceitação embutido (usado para validar os pacotes). Ele usa pincéis
    // de fábrica numa pasta descartável: os pincéis e cores salvos do usuário não mudam o resultado nem são alterados.
    // timeline: seleção, operações em lote, onion skin e modo de reprodução (no autoteste, preferências descartáveis)
    flippad::TimelineController timeline(&editor, selfTestAt >= 0 ? selfTestBrushes.filePath(QStringLiteral("timeline.ini")) : prefsPath);
    flippad::BrushController brushes(&editor, &stage, selfTestAt >= 0 ? selfTestBrushes.path() : QString()); // pincéis, cores, conta-gotas, soltar cor
    flippad::SelectionController selection(&editor, &stage); // seleção, transformação, filtros, efeitos e máscaras (fase 5)
    selection.setTimeline(&timeline);
    // gestos e atalhos configuráveis (fase 6): no autoteste, preferências descartáveis
    const QString inputPrefs = selfTestAt >= 0 ? selfTestBrushes.filePath(QStringLiteral("entrada.ini")) : stage.preferences().path();
    flippad::GesturePreferences gestures(stage.viewport(), inputPrefs);
    flippad::Keymap keymap(inputPrefs);
    // importação, texto e áudio (fase 7): no autoteste, a pasta de fontes é descartável
    flippad::FontLibrary fonts(selfTestAt >= 0 ? selfTestBrushes.filePath(QStringLiteral("Fontes")) : QString());
    flippad::TextController textTool(&editor, &stage, &fonts);
    flippad::AudioController audioTrack(&editor, flippad::papercraft::createAudioBackend()); // (no Android, ver Microphone.h)
    // Mega Update: biblioteca de sons (Albums), fora dos projetos, na pasta de dados do FlipPad. Na primeira vez os sons
    // iniciais são sintetizados numa linha separada (antes a síntese segurava a janela por segundos no Android).
    flippad::AudioLibrary sounds(selfTestAt >= 0 ? selfTestBrushes.filePath(QStringLiteral("Sons"))
                                                 : QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                                                       + QStringLiteral("/Sons"),
                                 &audioTrack, flippad::AudioLibrary::Seeding::InBackground);
    if (sounds.preparingBuiltins()) {
        startupLog.note(QStringLiteral("sons iniciais da biblioteca: sintetizando em segundo plano (primeira vez)"));
        QObject::connect(&sounds, &flippad::AudioLibrary::countChanged, &startupLog, [&sounds, &startupLog] {
            static bool done = false;
            if (!done && !sounds.preparingBuiltins()) {
                done = true;
                startupLog.note(QStringLiteral("sons iniciais prontos (%1 na biblioteca)").arg(sounds.total()));
            }
        });
    }
    flippad::ImportController importer(&editor, &stage, &selection, &textTool, &audioTrack);
    flippad::MediaLayerController mediaLayer(&editor); // Mega Update: camadas de imagem e vídeo
    mediaLayer.setAudio(&audioTrack);
    // salvamento automático (fase 9): fora do autoteste, que não deve gravar na pasta de projetos do usuário
    std::optional<flippad::AutosaveController> autosave;
    if (selfTestAt < 0)
        autosave.emplace(&editor);

    // V.3: o Teatro (biblioteca de projetos da pasta de projetos) e as telas (abertura -> Teatro -> editor)
    flippad::ProjectLibrary library(selfTestAt >= 0 ? selfTestBrushes.filePath(QStringLiteral("projetos")) : editor.projectsFolder());
    library.setIgnoredFolders({QStringLiteral("Pincéis")}); // a pasta de troca de pincéis mora ali, mas não é de projetos
    flippad::AppShell shell(&editor, &library, inputPrefs);
    flippad::WorkspaceLayout workspace(shell.settings(), &stage); // ateliê de papel: janelas, abas e modos de trabalho
    shell.setStartupLog(&startupLog);
    startupLog.mark(QStringLiteral("controladores e bibliotecas prontos"));
    // `--editor`: abre direto no editor, com um projeto novo, sem a abertura e o Teatro (para ver ou medir a montagem do
    // ateliê num aparelho; é o que o workflow do emulador usa)
    if (selfTestAt < 0 && !args.contains(QStringLiteral("--editor"))) {
        QString startupProject;
        for (int k = 1; k < args.size(); ++k)
            if (!args.at(k).startsWith(u'-') && (args.at(k).endsWith(QLatin1String(".flipad")) || args.at(k).endsWith(QLatin1String(".json"))))
                startupProject = args.at(k);
        shell.start(startupProject);
    }

    // A interface pesada monta por trás da abertura em fatias de tempo, sem depender dos quadros (ver IncubationDriver.h:
    // era a causa do "Montando o ateliê…" sem fim no Android). Instalado antes do load: a janela do QML não troca.
    // Declarado antes do motor: vive mais que ele.
    flippad::IncubationDriver incubator;
    QQmlApplicationEngine engine;
    engine.setIncubationController(&incubator);
    startupLog.watch(&engine);
    engine.rootContext()->setContextProperty(QStringLiteral("shell"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("library"), &library);
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.rootContext()->setContextProperty(QStringLiteral("stage"), &stage);
    engine.rootContext()->setContextProperty(QStringLiteral("workspace"), &workspace);
    engine.rootContext()->setContextProperty(QStringLiteral("exporter"), &exporter);
    engine.rootContext()->setContextProperty(QStringLiteral("brushes"), &brushes);
    engine.rootContext()->setContextProperty(QStringLiteral("timeline"), &timeline);
    engine.rootContext()->setContextProperty(QStringLiteral("selection"), &selection);
    engine.rootContext()->setContextProperty(QStringLiteral("gestures"), &gestures);
    engine.rootContext()->setContextProperty(QStringLiteral("keymap"), &keymap);
    engine.rootContext()->setContextProperty(QStringLiteral("importer"), &importer);
    engine.rootContext()->setContextProperty(QStringLiteral("textTool"), &textTool);
    engine.rootContext()->setContextProperty(QStringLiteral("audioTrack"), &audioTrack);
    engine.rootContext()->setContextProperty(QStringLiteral("soundLibrary"), &sounds);
    engine.rootContext()->setContextProperty(QStringLiteral("mediaLayer"), &mediaLayer);
    flippad::ExportController::installImageProvider(&engine, &exporter); // prévia e miniaturas da exportação
    flippad::BrushController::installImageProvider(&engine, &brushes);    // Mega Update: a prévia do traço de cada pincel
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        startupLog.mark(QStringLiteral("ERRO: o Main.qml não carregou (veja os erros do QML acima)"));
        if (checkSeconds > 0)
            printLog(startupLog);
        return 1;
    }
    auto* mainWindow = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    startupLog.mark(QStringLiteral("Main.qml carregado"));
    if (mainWindow) {
        QObject::connect(mainWindow, &QQuickWindow::frameSwapped, &startupLog, [&startupLog, mainWindow, &incubator] {
            static bool first = true;
            if (!first)
                return;
            first = false;
            const QScreen* screen = mainWindow->screen();
            startupLog.mark(QStringLiteral("primeiro quadro desenhado · gráficos: %1 · janela %2x%3 · escala %4 · tela a %5 Hz"
                                           " · montagem em fatias de %6 ms")
                                .arg(graphicsApiName(mainWindow->rendererInterface()->graphicsApi()))
                                .arg(mainWindow->width()).arg(mainWindow->height())
                                .arg(mainWindow->effectiveDevicePixelRatio(), 0, 'f', 2)
                                .arg(screen ? screen->refreshRate() : 0.0, 0, 'f', 0)
                                .arg(incubator.sliceMs()));
        }); // o sinal vem da linha de desenho; o contexto (registro) traz a anotação para a linha principal
    }
    // a montagem da interface: quanto tempo de fato levou; depois dela, fatias menores (a rolagem fica lisa)
    QObject::connect(&shell, &flippad::AppShell::splashChanged, &startupLog, [&shell, &startupLog, &incubator] {
        static bool reported = false;
        if (reported || !shell.interfaceReady())
            return;
        reported = true;
        startupLog.note(QStringLiteral("montagem: %1 ms em %2 fatias de até %3 ms")
                            .arg(incubator.busyMs()).arg(incubator.slices()).arg(incubator.sliceMs()));
        incubator.setSliceMs(flippad::IncubationDriver::kIdleSliceMs);
    });
    QObject::connect(&shell, &flippad::AppShell::screenChanged, &startupLog, [&shell, &startupLog] {
        if (shell.screen() != QLatin1String("abertura"))
            startupLog.stopStallWatch();
    });
    if (checkSeconds > 0) {
        const auto finish = [&app, &startupLog](int code, const QString& why) {
            startupLog.mark(QStringLiteral("verificação da abertura: %1").arg(why));
            printLog(startupLog);
            app.exit(code);
        };
        QObject::connect(&shell, &flippad::AppShell::screenChanged, &app, [&shell, finish] {
            if (shell.screen() == QLatin1String("teatro") || shell.screen() == QLatin1String("editor"))
                finish(0, QStringLiteral("OK"));
        });
        QObject::connect(&shell, &flippad::AppShell::splashChanged, &app, [&shell, finish] {
            if (!shell.startupError().isEmpty())
                finish(3, QStringLiteral("a interface não montou"));
        });
        QTimer::singleShot(checkSeconds * 1000, &app, [finish, checkSeconds] {
            finish(4, QStringLiteral("tempo esgotado (%1 s)").arg(checkSeconds));
        });
    }

    if (selfTestAt >= 0) {
        const QString png = selfTestAt + 1 < args.size() ? args.at(selfTestAt + 1) : QString();
        QTimer::singleShot(1200, &app, [&app, mainWindow, &editor, &startupLog, png] {
            const int code = flippad::runSelfTest(mainWindow, editor, png);
            startupLog.mark(code == 0 ? QStringLiteral("autoteste: APROVADO") : QStringLiteral("autoteste: REPROVADO")); // logcat
            app.exit(code);
        });
    }
    // a partir daqui a linha principal deve responder sempre: se travar durante a abertura, o registro anota
    if (shell.screen() == QLatin1String("abertura"))
        startupLog.startStallWatch();
    const int code = app.exec();
    // A janela sai da tela antes de tudo ser desmontado. Sem placa de vídeo e com a linha de desenho separada (é assim que o
    // tst_startup roda uma das vezes), o Qt às vezes espera para sempre por essa linha: se ela ainda está acordada quando
    // recebe o aviso de saída, dorme sem conferir que devia terminar (qsgsoftwarethreadedrenderloop.cpp, run(); o laço com
    // placa de vídeo confere). Com a janela escondida e um instante de descanso, o aviso já a encontra dormindo.
    if (mainWindow) {
        const bool software = mainWindow->rendererInterface()->graphicsApi() == QSGRendererInterface::Software;
        mainWindow->hide();
        if (software)
            QThread::msleep(40);
    }
    return code;
}
