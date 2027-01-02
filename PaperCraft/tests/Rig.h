#pragma once
// O FlipPad inteiro numa janela de teste: os controladores de verdade e as telas da PaperCraft, com tudo o que grava em
// pastas descartáveis. Usado por tst_papercraft (o editor), tst_abertura (a abertura 3D) e tst_pinceis (a coleção Papercraft).
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <initializer_list>
#include <memory>
#include <utility>

#include "AssemblyClock.h"
#include "LanguageService.h"
#include "Microphone.h"
#include "SplitMotion.h"
#include "app/AppShell.h"
#include "app/AudioController.h"
#include "app/AudioLibrary.h"
#include "app/BrushController.h"
#include "app/EditorController.h"
#include "app/ExportController.h"
#include "app/FontLibrary.h"
#include "app/GesturePreferences.h"
#include "app/ImportController.h"
#include "app/Keymap.h"
#include "app/MediaLayerController.h"
#include "app/SelectionController.h"
#include "app/StageController.h"
#include "app/TextController.h"
#include "app/TimelineController.h"
#include "app/WorkspaceLayout.h"
#include "library/ProjectLibrary.h"

namespace flippad::papercraft::testing {

inline QStringList g_messages;
inline void collectMessages(QtMsgType type, const QMessageLogContext&, const QString& message)
{
    if (message.startsWith(QLatin1String("PulseAudioService:")))
        return; // a máquina de testes não tem servidor de som
    if (type != QtDebugMsg && type != QtInfoMsg)
        g_messages << message;
}

inline QString sharedSounds()
{
    static QTemporaryDir dir;
    return dir.filePath(QStringLiteral("Sons"));
}

// O editor de verdade, com os controladores do FlipPad e as telas da PaperCraft.
struct Rig {
    QTemporaryDir dir;
    QString prefs = dir.filePath(QStringLiteral("papercraft.ini"));
    EditorController editor{AnimationSettings{}, 3};
    StageController stage{&editor, prefs};
    ExportController exporter{&editor};
    BrushController brushes{&editor, &stage, dir.filePath(QStringLiteral("pinceis"))};
    TimelineController timeline{&editor, prefs};
    SelectionController selection{&editor, &stage};
    GesturePreferences gestures{stage.viewport(), prefs};
    Keymap keymap{prefs};
    FontLibrary fonts{dir.filePath(QStringLiteral("Fontes"))};
    TextController textTool{&editor, &stage, &fonts};
    AudioController audioTrack;
    AudioLibrary sounds{sharedSounds(), &audioTrack};
    ImportController importer{&editor, &stage, &selection, &textTool, &audioTrack};
    MediaLayerController mediaLayer{&editor};
    ProjectLibrary library{dir.filePath(QStringLiteral("projetos"))};
    AppShell shell{&editor, &library, prefs};
    WorkspaceLayout workspace{shell.settings(), &stage};
    QQmlApplicationEngine engine;
    QQuickWindow* window = nullptr;

    // `assembly`: deixa a montagem acontecer (senão, já entra montado); `theater`: começa no Teatro, como o aplicativo
    explicit Rig(bool assembly = false, QSize size = QSize(1180, 720), bool theater = false,
                 AudioBackend audio = createAudioBackend())
        : audioTrack(&editor, std::move(audio))
    {
        if (assembly)
            qunsetenv("FLIPPAD_SEM_MONTAGEM");
        else
            qputenv("FLIPPAD_SEM_MONTAGEM", "1");
        editor.setProjectsFolder(dir.filePath(QStringLiteral("projetos")));
        selection.setTimeline(&timeline);
        mediaLayer.setAudio(&audioTrack);
        const std::initializer_list<std::pair<const char*, QObject*>> context = {
            {"shell", &shell}, {"library", &library}, {"editor", &editor}, {"stage", &stage}, {"workspace", &workspace},
            {"exporter", &exporter}, {"brushes", &brushes}, {"timeline", &timeline}, {"selection", &selection},
            {"gestures", &gestures}, {"keymap", &keymap}, {"importer", &importer}, {"textTool", &textTool},
            {"audioTrack", &audioTrack}, {"soundLibrary", &sounds}, {"mediaLayer", &mediaLayer}};
        for (const auto& [name, object] : context)
            engine.rootContext()->setContextProperty(QString::fromLatin1(name), object);
        ExportController::installImageProvider(&engine, &exporter);
        BrushController::installImageProvider(&engine, &brushes);
        if (LanguageService::inUse() != QLatin1String("pt_BR")) // como no aplicativo: o idioma ligado é o que está gravado
            shell.settings()->setValue(QStringLiteral("idioma/codigo"), LanguageService::inUse());
        if (theater)
            shell.showTheater();
        engine.load(QUrl::fromLocalFile(QStringLiteral(FLIPPAD_QML_DIR "/Main.qml")));
        window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
        if (!window)
            return;
        window->resize(size);
        window->show();
        static_cast<void>(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        if (!assembly)
            QTest::qWait(80);
    }
    void items(QQuickItem* root, QList<QQuickItem*>* out) const
    {
        for (QQuickItem* c : root->childItems()) {
            out->append(c);
            items(c, out);
        }
    }
    QQuickItem* item(const char* name, bool visible = true) const
    {
        QList<QQuickItem*> all;
        items(window->contentItem(), &all);
        for (QQuickItem* i : std::as_const(all))
            if (i->objectName() == QString::fromUtf8(name) && (!visible || i->isVisible()))
                return i;
        return nullptr;
    }
    static QPoint center(QQuickItem* i) { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint(); }
    bool click(const char* name)
    {
        QQuickItem* i = item(name);
        if (!i)
            return false;
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(i));
        QTest::qWait(5);
        return true;
    }
    // As Configurações do editor (a janela já aberta) numa categoria e, dentro dela, numa parte
    bool settingsAt(const char* page, const char* part)
    {
        QTest::qWait(60);
        if (!click((QByteArray("settingsTab_") + page).constData()))
            return false;
        QTest::qWait(30);
        return click((QByteArray("settingsSection_") + part).constData());
    }
    AssemblyClock* assembly() const { return window->findChild<AssemblyClock*>(QStringLiteral("assemblyClock")); }
    SplitMotion* split() const { return window->findChild<SplitMotion*>(QStringLiteral("splitMotion")); }
    // a posição na janela sem os deslocamentos de animação
    static QPointF layoutPos(QQuickItem* i) { return QPointF(i->x(), i->y()); }
    // o deslocamento visual (transform) neste instante
    static QPointF shift(QQuickItem* i) { return i->mapToItem(i->parentItem(), QPointF(0, 0)) - QPointF(i->x(), i->y()); }
};

} // namespace flippad::papercraft::testing
