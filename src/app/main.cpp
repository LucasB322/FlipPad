#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTimer>

#include "app/AudioController.h"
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
#include "library/ProjectLibrary.h"

#include <QRandomGenerator>

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("FlipPad"));
    QGuiApplication::setOrganizationName(QStringLiteral("FlipPad"));

    flippad::registerQmlTypes();
    flippad::EditorController editor; // documento novo: 960x540, 12 fps, 3 quadros, 4 camadas
    flippad::StageController stage(&editor);  // Stage/Backstage, divisor, tela cheia, timecode, preferências de interface
    flippad::ExportController exporter(&editor);
    // `flippad --self-test captura.png`: teste de aceitação embutido (usado para validar os pacotes). Ele usa pincéis
    // de fábrica numa pasta descartável: os pincéis e cores salvos do usuário não mudam o resultado nem são alterados.
    const QStringList args = QCoreApplication::arguments();
    const int selfTestAt = int(args.indexOf(QStringLiteral("--self-test")));
    QTemporaryDir selfTestBrushes;
    // timeline: seleção, operações em lote, onion skin e modo de reprodução (no autoteste, preferências descartáveis)
    flippad::TimelineController timeline(&editor, selfTestAt >= 0 ? selfTestBrushes.filePath(QStringLiteral("timeline.ini")) : QString());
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
    flippad::AudioController audioTrack(&editor);
    flippad::ImportController importer(&editor, &stage, &selection, &textTool, &audioTrack);
    // salvamento automático (fase 9): fora do autoteste, que não deve gravar na pasta de projetos do usuário
    std::optional<flippad::AutosaveController> autosave;
    if (selfTestAt < 0)
        autosave.emplace(&editor);

    // V.3: o Teatro (biblioteca de projetos da pasta de projetos) e as telas (abertura -> Teatro -> editor)
    flippad::ProjectLibrary library(selfTestAt >= 0 ? selfTestBrushes.filePath(QStringLiteral("projetos")) : editor.projectsFolder());
    library.setIgnoredFolders({QStringLiteral("Pincéis")}); // a pasta de troca de pincéis mora ali, mas não é de projetos
    flippad::AppShell shell(&editor, &library, inputPrefs);
    if (selfTestAt < 0) {
        QString startupProject;
        for (int k = 1; k < args.size(); ++k)
            if (!args.at(k).startsWith(u'-') && (args.at(k).endsWith(QLatin1String(".flipad")) || args.at(k).endsWith(QLatin1String(".json"))))
                startupProject = args.at(k);
        shell.start(QRandomGenerator::global()->generate(), startupProject);
    }

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("shell"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("library"), &library);
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &editor);
    engine.rootContext()->setContextProperty(QStringLiteral("stage"), &stage);
    engine.rootContext()->setContextProperty(QStringLiteral("exporter"), &exporter);
    engine.rootContext()->setContextProperty(QStringLiteral("brushes"), &brushes);
    engine.rootContext()->setContextProperty(QStringLiteral("timeline"), &timeline);
    engine.rootContext()->setContextProperty(QStringLiteral("selection"), &selection);
    engine.rootContext()->setContextProperty(QStringLiteral("gestures"), &gestures);
    engine.rootContext()->setContextProperty(QStringLiteral("keymap"), &keymap);
    engine.rootContext()->setContextProperty(QStringLiteral("importer"), &importer);
    engine.rootContext()->setContextProperty(QStringLiteral("textTool"), &textTool);
    engine.rootContext()->setContextProperty(QStringLiteral("audioTrack"), &audioTrack);
    flippad::ExportController::installImageProvider(&engine, &exporter); // prévia e miniaturas da exportação
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;

    if (selfTestAt >= 0) {
        const QString png = selfTestAt + 1 < args.size() ? args.at(selfTestAt + 1) : QString();
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        QTimer::singleShot(1200, &app, [&app, window, &editor, png] { app.exit(flippad::runSelfTest(window, editor, png)); });
    }
    return app.exec();
}
