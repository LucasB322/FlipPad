// Entrada configurável (V.3 fase 6), sem interface: atalhos (padrões do sistema, variações, conflitos com ações e com
// atalhos fixos, gravação de teclas, persistência e arquivo editado à mão), preferências de gestos (troca de gestos,
// faixas, persistência) e as contas da timeline (folhear, zoom em torno do dedo, duplo toque, escala das linhas).
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include "app/EditorController.h"
#include "app/GesturePreferences.h"
#include "app/Keymap.h"
#include "app/StageController.h"
#include "app/TimelineController.h"

using namespace flippad;

class TstInput : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void defaultsFollowTheSystemAndCoverTheRequestedActions()
    {
        QTemporaryDir dir;
        Keymap k(dir.filePath(QStringLiteral("i.ini")));
        for (const char* id : {"playPause", "newFrame", "nextFrame", "previousFrame", "undo", "redo", "brush", "eraser", "select",
                               "transform", "zoomIn", "zoomOut", "fit", "fullscreen", "theater"})
            QVERIFY2(!k.sequence(QLatin1String(id)).isEmpty(), id);
        QCOMPARE(k.sequence(QStringLiteral("undo")), QKeySequence(QKeySequence::Undo).toString(QKeySequence::PortableText));
        // refazer: o padrão do sistema + as variações dele (ex.: Ctrl+Y e Ctrl+Shift+Z) enquanto for o padrão
        const QStringList redo = k.bindingsOf(QStringLiteral("redo"));
        QVERIFY(!redo.isEmpty());
        for (const QKeySequence& s : QKeySequence::keyBindings(QKeySequence::Redo)) {
            const QString t = Keymap::normalized(s.toString(QKeySequence::PortableText));
            if (!Keymap::reserved().contains(t))
                QVERIFY2(redo.contains(t), qPrintable(t));
        }
        // nenhuma ação começa com a tecla de outra nem com um atalho fixo
        QSet<QString> used;
        for (const QString& id : Keymap::actionIds())
            for (const QString& s : k.bindingsOf(id)) {
                QVERIFY2(!used.contains(s), qPrintable(s));
                QVERIFY2(!Keymap::reserved().contains(s), qPrintable(s));
                used.insert(s);
            }
    }

    void assignRefusesConflictsAndPersistsOnlyChanges()
    {
        QTemporaryDir dir;
        const QString ini = dir.filePath(QStringLiteral("i.ini"));
        {
            Keymap k(ini);
            QSignalSpy changed(&k, &Keymap::changed);
            QVERIFY(k.assign(QStringLiteral("playPause"), QStringLiteral("ctrl+p"))); // normaliza
            QCOMPARE(k.sequence(QStringLiteral("playPause")), QStringLiteral("Ctrl+P"));
            QCOMPARE(changed.count(), 1);
            QVERIFY(!k.assign(QStringLiteral("nextFrame"), QStringLiteral("B")));       // é do Pincel
            QVERIFY(k.status().contains(QStringLiteral("Pincel")));
            QVERIFY(!k.assign(QStringLiteral("nextFrame"), QStringLiteral("Ctrl+C")));  // fixo: copiar quadros
            QVERIFY(k.status().contains(QStringLiteral("Copiar")));
            QVERIFY(!k.assign(QStringLiteral("nextFrame"), QStringLiteral("Ctrl+K, Ctrl+L"))); // duas combinações: não
            QVERIFY(!k.assign(QStringLiteral("nextFrame"), QStringLiteral("blá")));
            QVERIFY(!k.assign(QStringLiteral("inexistente"), QStringLiteral("K")));
            // a variação do sistema de refazer também está ocupada enquanto refazer está no padrão
            const QStringList redo = k.bindingsOf(QStringLiteral("redo"));
            if (redo.size() > 1)
                QVERIFY(!k.assign(QStringLiteral("nextFrame"), redo.last()));
            k.clear(QStringLiteral("theater"));
            QVERIFY(k.sequence(QStringLiteral("theater")).isEmpty());
            QVERIFY(k.bindingsOf(QStringLiteral("theater")).isEmpty());
        }
        QSettings raw(ini, QSettings::IniFormat);
        QCOMPARE(raw.value(QStringLiteral("atalhos/playPause")).toString(), QStringLiteral("Ctrl+P"));
        QCOMPARE(raw.value(QStringLiteral("atalhos/theater")).toString(), QStringLiteral("none"));
        QVERIFY(!raw.contains(QStringLiteral("atalhos/brush"))); // só o que mudou
        Keymap again(ini);
        QCOMPARE(again.sequence(QStringLiteral("playPause")), QStringLiteral("Ctrl+P"));
        QVERIFY(again.sequence(QStringLiteral("theater")).isEmpty());
        // restaurar
        again.reset(QStringLiteral("playPause"));
        QCOMPARE(again.sequence(QStringLiteral("playPause")), QStringLiteral("Space"));
        // restaurar o padrão que agora é de outra ação: avisa e não duplica
        QVERIFY(again.assign(QStringLiteral("newFrame"), QStringLiteral("B")) == false);
        again.clear(QStringLiteral("brush"));
        QVERIFY(again.assign(QStringLiteral("newFrame"), QStringLiteral("B")));
        again.reset(QStringLiteral("brush"));
        QVERIFY(again.sequence(QStringLiteral("brush")).isEmpty());
        QVERIFY(again.status().contains(QStringLiteral("Novo quadro")));
        again.resetAll();
        QCOMPARE(again.sequence(QStringLiteral("brush")), QStringLiteral("B"));
        QCOMPARE(again.sequence(QStringLiteral("newFrame")), QStringLiteral("N"));
    }

    void recordingKeys()
    {
        QTemporaryDir dir;
        Keymap k(dir.filePath(QStringLiteral("i.ini")));
        QVERIFY(!k.recordKey(Qt::Key_A, 0)); // sem gravar: não consome
        k.startRecording(QStringLiteral("eraser"));
        QVERIFY(k.recordKey(Qt::Key_Control, Qt::ControlModifier)); // modificador sozinho: espera
        QCOMPARE(k.recording(), QStringLiteral("eraser"));
        QVERIFY(k.recordKey(Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier | Qt::KeypadModifier));
        QCOMPARE(k.sequence(QStringLiteral("eraser")), QStringLiteral("Ctrl+Shift+K"));
        QVERIFY(k.recording().isEmpty());
        // símbolos que já pedem Shift: o Shift não entra no atalho
        QCOMPARE(Keymap::fromKey(Qt::Key_Plus, Qt::ShiftModifier), QStringLiteral("+"));
        QCOMPARE(Keymap::fromKey(Qt::Key_Shift, Qt::ShiftModifier), QString());
        // Esc cancela sem mudar
        k.startRecording(QStringLiteral("eraser"));
        QVERIFY(k.recordKey(Qt::Key_Escape, 0));
        QVERIFY(k.recording().isEmpty());
        QCOMPARE(k.sequence(QStringLiteral("eraser")), QStringLiteral("Ctrl+Shift+K"));
        // nomes de tecla em português na lista
        QCOMPARE(Keymap::nativeText(QStringLiteral("Space")), QStringLiteral("Espaço"));
        QCOMPARE(Keymap::nativeText(QStringLiteral("Right")), QStringLiteral("→"));
    }

    void handEditedFilesFallBackSafely()
    {
        QTemporaryDir dir;
        const QString ini = dir.filePath(QStringLiteral("i.ini"));
        {
            QSettings raw(ini, QSettings::IniFormat);
            raw.setValue(QStringLiteral("atalhos/playPause"), QStringLiteral("B"));       // igual ao Pincel
            raw.setValue(QStringLiteral("atalhos/newFrame"), QStringLiteral("$$$+&&"));    // lixo
            raw.setValue(QStringLiteral("atalhos/fit"), QStringLiteral("Ctrl+S"));         // atalho fixo
            raw.setValue(QStringLiteral("gestos/sensibilidadeZoom"), QStringLiteral("9")); // fora da faixa
            raw.setValue(QStringLiteral("gestos/desfazer"), QStringLiteral("tap3"));
            raw.setValue(QStringLiteral("gestos/refazer"), QStringLiteral("tap3"));       // os dois iguais
            raw.setValue(QStringLiteral("gestos/girar"), QStringLiteral("talvez"));
        }
        Keymap k(ini);
        QCOMPARE(k.sequence(QStringLiteral("newFrame")), QStringLiteral("N"));
        QCOMPARE(k.sequence(QStringLiteral("fit")), QStringLiteral("0"));
        QSet<QString> used; // nunca duas ações com a mesma tecla
        for (const QString& id : Keymap::actionIds())
            for (const QString& s : k.bindingsOf(id)) {
                QVERIFY2(!used.contains(s), qPrintable(s));
                used.insert(s);
            }
        GesturePreferences g(nullptr, ini);
        QCOMPARE(g.settings().zoomSensitivity, 1.0);
        QCOMPARE(g.undoGesture(), QStringLiteral("tap2"));
        QCOMPARE(g.redoGesture(), QStringLiteral("tap3"));
        QVERIFY(g.rotate());
    }

    void gesturePreferencesSwapAndReachTheViewport()
    {
        QTemporaryDir dir;
        EditorController editor(AnimationSettings{}, 2);
        StageController stage(&editor, dir.filePath(QStringLiteral("i.ini")));
        GesturePreferences g(stage.viewport(), dir.filePath(QStringLiteral("i.ini")));
        QCOMPARE(stage.viewport()->gestureSettings(), GestureSettings{});
        g.setRedoGesture(QStringLiteral("tap2")); // era o do desfazer: troca
        QCOMPARE(g.undoGesture(), QStringLiteral("tap3"));
        QCOMPARE(stage.viewport()->gestureSettings().redoGesture, QStringLiteral("tap2"));
        g.setUndoGesture(QStringLiteral("bogus"));
        QCOMPARE(g.undoGesture(), QStringLiteral("tap3"));
        g.setUndoGesture(QStringLiteral("none"));
        g.setRedoGesture(QStringLiteral("none")); // os dois desligados é permitido
        QCOMPARE(g.undoGesture(), QStringLiteral("none"));
        g.flipSensitivityControl()->setValue(2.0);
        g.flipSensitivityControl()->press(1.0); // arrastar até o fim = 3
        g.flipSensitivityControl()->release();
        QCOMPARE(g.flipPixels(), GesturePreferences::kFlipBasePixels / 3.0);
        g.setFingerDraws(false);
        QVERIFY(!stage.viewport()->gestureSettings().fingerDraws);
    }

    void timelineGestureMath()
    {
        QTemporaryDir dir;
        EditorController editor(AnimationSettings{}, 10);
        TimelineController t(&editor, dir.filePath(QStringLiteral("t.ini")));
        // folhear: um quadro a cada `px`, para frente e para trás, limitado
        QCOMPARE(t.scrubIndex(4, 0, 28), 4);
        QCOMPARE(t.scrubIndex(4, 27, 28), 4);
        QCOMPARE(t.scrubIndex(4, 56, 28), 6);
        QCOMPARE(t.scrubIndex(4, -84, 28), 1);
        QCOMPARE(t.scrubIndex(4, 10000, 28), 9);
        QCOMPARE(t.scrubIndex(4, -10000, 28), 0);
        // zoom em torno do dedo: o tick sob ele continua sob ele
        t.setCellWidth(20);
        const double x = t.zoomAtX(2.0, 50, 30, 100); // tick (30+50)/20 = 4
        QCOMPARE(t.cellWidth(), 40.0);
        QCOMPARE((x + 50) / t.cellWidth(), 4.0);
        // limitado ao conteúdo
        QCOMPARE(t.zoomAtX(2.0, 0, 1e9, 100), 10 * 80.0 - 100);
        // duplo toque: dobra; no máximo, volta a ver tudo
        t.setCellWidth(TimelineController::kMaxCellWidth);
        QCOMPARE(t.doubleTapZoom(10, 200, 500), 0.0);
        QCOMPARE(t.cellWidth(), 50.0); // 500 px / 10 ticks
        // linhas: escala a partir da altura na tela; automática = 0
        QCOMPARE(t.rowHeight(), 0.0);
        t.scaleRows(2.0, 30);
        QCOMPARE(t.rowHeight(), 60.0);
        t.scaleRows(10.0, 30);
        QCOMPARE(t.rowHeight(), TimelineController::kMaxRow);
        t.scaleRows(0.01, 30);
        QCOMPARE(t.rowHeight(), TimelineController::kMinRow);
        t.autoRows();
        QCOMPARE(t.rowHeight(), 0.0);
        // tocar do início
        editor.selectFrame(7);
        t.playFromStart();
        QVERIFY(editor.isPlaying());
        QCOMPARE(editor.currentIndex(), 0);
        editor.pause();
    }
};

QTEST_MAIN(TstInput)
#include "tst_input.moc"
