#include "PaperCraftTypes.h"

#include <QCoreApplication>
#include <QQmlContext>
#include <QtQml>

#include "AccessService.h"
#include "Announcer.h"
#include "AssemblyClock.h"
#include "AtelierSounds.h"
#include "CraftSurface.h"
#include "DioramaItem.h"
#include "FocusGuide.h"
#include "LanguageService.h"
#include "PanelMotion.h"
#include "PaperCraftPrefs.h"
#include "SceneReader.h"
#include "SolidPiece.h"
#include "SpeechService.h"
#include "SplitMotion.h"
#include "Theme.h"
#include "TutorialService.h"
#include "app/AppShell.h"
#include "app/BrushController.h"
#include "app/EditorController.h"
#include "app/GesturePreferences.h"
#include "app/StageController.h"
#include "app/TimelineController.h"
#include "brushes/BrushCollections.h"
#include "library/ProjectLibrary.h"

namespace flippad::papercraft {

namespace {
// Os controladores que o main pôs no contexto do QML, pelo nome.
template <class T>
T* fromContext(QQmlEngine* engine, const char* name)
{
    return qobject_cast<T*>(engine->rootContext()->contextProperty(QLatin1String(name)).value<QObject*>());
}

QSettings* settingsOf(QQmlEngine* engine)
{
    auto* shell = fromContext<AppShell>(engine, "shell");
    return shell ? shell->settings() : nullptr;
}
} // namespace

void registerTypes()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    brushcollections::addPapercraft(); // os pincéis de papel entram na biblioteca (antes de ela ser criada)
    qmlRegisterType<CraftCard>("PaperCraft", 1, 0, "CraftCard");
    qmlRegisterType<CraftSurface>("PaperCraft", 1, 0, "CraftSurface");
    qmlRegisterType<StageFrame>("PaperCraft", 1, 0, "StageFrame");
    qmlRegisterType<CraftWedge>("PaperCraft", 1, 0, "CraftWedge");
    qmlRegisterType<PanelMotion>("PaperCraft", 1, 0, "PanelMotion");
    qmlRegisterType<AssemblyClock>("PaperCraft", 1, 0, "AssemblyClock");
    qmlRegisterType<SplitMotion>("PaperCraft", 1, 0, "SplitMotion");
    qmlRegisterType<SolidPiece>("PaperCraft", 1, 0, "SolidPiece");
    qmlRegisterType<DioramaItem>("PaperCraft", 1, 0, "Diorama");
    qmlRegisterType<Theme>("PaperCraft", 1, 0, "Theme");
    // os serviços e as preferências usam o arquivo do AppShell (o mesmo das outras), que o main já pôs no contexto do QML
    qmlRegisterSingletonType<PaperCraftPrefs>("PaperCraft", 1, 0, "CraftPrefs", [](QQmlEngine* engine, QJSEngine*) -> QObject* {
        return new PaperCraftPrefs(settingsOf(engine));
    });
    qmlRegisterSingletonType<AccessService>("PaperCraft", 1, 0, "Access", [](QQmlEngine* engine, QJSEngine*) -> QObject* {
        auto* access = new AccessService(settingsOf(engine));
        const auto look = [access] {
            Theme::setLook(access->theme(), access->textScale());
            Announcer::instance()->setEnabled(access->announce());
        };
        look();
        QObject::connect(access, &AccessService::changed, access, look);
        // "Reduzir animações" já era uma preferência dos gestos: o tema só a acompanha
        if (auto* gestures = fromContext<GesturePreferences>(engine, "gestures")) {
            Theme::setReduceMotion(gestures->reduceMotion());
            QObject::connect(gestures, &GesturePreferences::changed, access, [gestures] { Theme::setReduceMotion(gestures->reduceMotion()); });
        }
        return access;
    });
    qmlRegisterSingletonType<AtelierSounds>("PaperCraft", 1, 0, "Sounds", [](QQmlEngine* engine, QJSEngine*) -> QObject* { return new AtelierSounds(settingsOf(engine)); });
    qmlRegisterSingletonType<FocusGuide>("PaperCraft", 1, 0, "Guide", [](QQmlEngine*, QJSEngine*) -> QObject* { return new FocusGuide; });
    qmlRegisterSingletonType<SpeechService>("PaperCraft", 1, 0, "Speech", [](QQmlEngine*, QJSEngine*) -> QObject* { return new SpeechService; });
    qmlRegisterSingletonType<Announcer>("PaperCraft", 1, 0, "Announce", [](QQmlEngine*, QJSEngine*) -> QObject* {
        QQmlEngine::setObjectOwnership(Announcer::instance(), QQmlEngine::CppOwnership);
        return Announcer::instance();
    });
    qmlRegisterSingletonType<SceneReader>("PaperCraft", 1, 0, "Reader", [](QQmlEngine* engine, QJSEngine*) -> QObject* {
        return new SceneReader(fromContext<EditorController>(engine, "editor"), fromContext<StageController>(engine, "stage"),
                               fromContext<TimelineController>(engine, "timeline"), fromContext<BrushController>(engine, "brushes"));
    });
    qmlRegisterSingletonType<TutorialService>("PaperCraft", 1, 0, "Tutorial", [](QQmlEngine* engine, QJSEngine*) -> QObject* {
        return new TutorialService(settingsOf(engine), fromContext<EditorController>(engine, "editor"), fromContext<AppShell>(engine, "shell"),
                                   fromContext<ProjectLibrary>(engine, "library"));
    });
    qmlRegisterSingletonType<LanguageService>("PaperCraft", 1, 0, "Language", [](QQmlEngine* engine, QJSEngine*) -> QObject* {
        return new LanguageService(settingsOf(engine), engine);
    });
}

} // namespace flippad::papercraft

// Assim que o QCoreApplication nasce, antes de qualquer outra coisa do main (e nos testes, que têm outro main).
static void flippadPaperCraftStartup() { flippad::papercraft::registerTypes(); }
Q_COREAPP_STARTUP_FUNCTION(flippadPaperCraftStartup)
