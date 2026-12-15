// StageController e ExportController (sem QML): divisor Stage/timeline, tela cheia, preferências de interface,
// limites do Backstage, timecode, ferramentas, "mover desenho" no histórico real e exportação em segundo plano.
#include <QDir>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "app/ExportController.h"
#include "app/StageController.h"
#include "drawing/Paper.h"

using namespace flippad;

namespace {

InputSample sample(double x, double y)
{
    InputSample s;
    s.position = QPointF(x, y);
    return s;
}

AnimationSettings small()
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 100;
    s.framesPerSecond = 12;
    return s;
}

struct Rig {
    QTemporaryDir dir;
    EditorController editor{small(), 3};
    std::unique_ptr<StageController> stage;

    Rig()
    {
        editor.setProjectsFolder(dir.filePath(QStringLiteral("projetos")));
        stage = std::make_unique<StageController>(&editor, ini());
    }
    QString ini() const { return dir.filePath(QStringLiteral("interface.ini")); }
    void line(QPointF a, QPointF b)
    {
        DrawingEngine* e = editor.engine();
        e->beginStroke(sample(a.x(), a.y()));
        for (int i = 1; i <= 6; ++i)
            e->addSample(sample(a.x() + (b.x() - a.x()) * i / 6.0, a.y() + (b.y() - a.y()) * i / 6.0));
        e->endStroke(); // o controlador registra o traço no histórico
    }
    CelPtr cel() const { return editor.document()->cel(editor.document()->currentFrameId(), editor.document()->currentLayerId()); }
};

} // namespace

class TstStageController : public QObject {
    Q_OBJECT
private slots:
    // ------------------------------------------------------------------------------------------ divisor
    void theDividerSplitsTheAvailableHeightAndRespectsTheMinimums()
    {
        Rig r;
        r.stage->setMinimumHeights(200, 150);
        r.stage->setAvailableHeight(722); // útil = 722 - 22 = 700
        const int usable = 700;
        QCOMPARE(r.stage->stageHeight() + r.stage->timelineHeight(), usable);
        QCOMPARE(r.stage->stageHeight(), int(std::lround(UiPreferences::kDefaultDivider * usable)));
        QSignalSpy layout(r.stage.get(), &StageController::layoutChanged);
        r.stage->beginDividerDrag();
        QVERIFY(r.stage->isDraggingDivider());
        r.stage->dragDividerBy(-1000); // para cima até o mínimo do Stage
        QCOMPARE(r.stage->stageHeight(), 200);
        r.stage->dragDividerBy(+5000); // para baixo até o mínimo da timeline
        QCOMPARE(r.stage->timelineHeight(), 150);
        QCOMPARE(r.stage->stageHeight(), usable - 150);
        r.stage->dragDividerBy(30); // a partir do início do arrasto
        r.stage->endDividerDrag();
        QVERIFY(!r.stage->isDraggingDivider());
        QVERIFY(layout.count() >= 4);
        QCOMPARE(r.stage->stageHeight() + r.stage->timelineHeight(), usable);
        // janela pequena demais para os dois mínimos: divide na proporção dos mínimos, sem altura negativa
        r.stage->setAvailableHeight(22 + 100);
        QCOMPARE(r.stage->stageHeight() + r.stage->timelineHeight(), 100);
        QVERIFY(r.stage->stageHeight() > 0 && r.stage->timelineHeight() > 0);
        r.stage->setAvailableHeight(0);
        QCOMPARE(r.stage->stageHeight(), 0);
        QCOMPARE(r.stage->timelineHeight(), 0);
    }

    void theDividerPositionIsPreservedInTheInterfacePreferences()
    {
        Rig r;
        r.stage->setMinimumHeights(100, 100);
        r.stage->setAvailableHeight(1022); // útil 1000
        r.stage->beginDividerDrag();
        r.stage->dragDividerBy(1000 * (0.80 - UiPreferences::kDefaultDivider));
        r.stage->endDividerDrag();
        QVERIFY(qAbs(r.stage->dividerRatio() - 0.80) < 0.002);
        StageController again(&r.editor, r.ini()); // reabrir o app
        QVERIFY2(qAbs(again.dividerRatio() - 0.80) < 0.002, "a posição escolhida volta na próxima vez");
        again.resetDivider();
        QCOMPARE(again.dividerRatio(), UiPreferences::kDefaultDivider);
        StageController third(&r.editor, r.ini());
        QCOMPARE(third.dividerRatio(), UiPreferences::kDefaultDivider);
        // dragDividerBy sem arrasto iniciado, ou com número inválido, não faz nada
        third.setAvailableHeight(500);
        const int h = third.stageHeight();
        third.dragDividerBy(100);
        third.beginDividerDrag();
        third.dragDividerBy(std::nan(""));
        third.endDividerDrag();
        QCOMPARE(third.stageHeight(), h);
    }

    void corruptedPreferencesFallBackToDefaults()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("interface.ini");
        {
            QSettings s(path, QSettings::IniFormat);
            s.setValue("layout/dividerRatio", "abc");
            s.setValue("stage/showTimecode", "talvez");
            s.setValue("stage/showUndoRedo", 7);
            s.setValue("stage/workspaceExpansion", 1e9);
        }
        UiPreferences p(path);
        QCOMPARE(p.dividerRatio(), UiPreferences::kDefaultDivider);
        QVERIFY(p.showTimecode());
        QVERIFY(p.showUndoRedo());
        QCOMPARE(p.workspaceExpansion(), UiPreferences::kDefaultExpansion);
        {
            QSettings s(path, QSettings::IniFormat);
            s.setValue("layout/dividerRatio", 0.01); // fora da faixa
        }
        QCOMPARE(UiPreferences(path).dividerRatio(), UiPreferences::kDefaultDivider);
    }

    // ------------------------------------------------------------------------------------------ tela cheia
    void fullscreenHidesTheTimelineAndRestoresEverythingOnTheWayBack()
    {
        Rig r;
        r.stage->setAvailableHeight(722);
        r.editor.nextFrame();
        r.editor.selectLayer(r.editor.document()->layerAt(1).id);
        r.stage->selectTool(QStringLiteral("hand"));
        r.stage->viewport()->setViewportSize(QSizeF(800, 400));
        r.stage->viewport()->setView(2.5, QPointF(40, 30)); // vista manual
        const int stageBefore = r.stage->stageHeight();
        const double zoom = r.stage->viewport()->zoom();
        const QPointF center = r.stage->viewport()->view().center();

        r.stage->toggleFullscreen();
        QVERIFY(r.stage->isFullscreen());
        QCOMPARE(r.stage->stageHeight(), 722); // o Stage ocupa tudo
        QCOMPARE(r.stage->timelineHeight(), 0);
        r.stage->beginDividerDrag(); // sem divisor na tela cheia
        QVERIFY(!r.stage->isDraggingDivider());

        r.stage->toggleFullscreen();
        QVERIFY(!r.stage->isFullscreen());
        QCOMPARE(r.stage->stageHeight(), stageBefore);
        QCOMPARE(r.editor.currentIndex(), 1);                                 // o quadro selecionado
        QCOMPARE(r.editor.document()->currentLayerIndex(), 1);                // a camada
        QCOMPARE(r.stage->tool(), QStringLiteral("hand"));                    // a ferramenta
        QCOMPARE(r.stage->viewport()->zoom(), zoom);                          // e a vista
        QCOMPARE(r.stage->viewport()->view().center(), center);
    }

    // ------------------------------------------------------------------------------------------ preferências
    void timecodeAndUndoRedoVisibilityArePersisted()
    {
        Rig r;
        QVERIFY(r.stage->showTimecode());
        QVERIFY(r.stage->showUndoRedo());
        QSignalSpy prefs(r.stage.get(), &StageController::prefsChanged);
        r.stage->setShowTimecode(false);
        r.stage->setShowUndoRedo(false);
        r.stage->setShowUndoRedo(false); // repetir não notifica
        QCOMPARE(prefs.count(), 2);
        StageController again(&r.editor, r.ini());
        QVERIFY(!again.showTimecode());
        QVERIFY(!again.showUndoRedo());
    }

    // ------------------------------------------------------------------------------------------ Backstage
    void theWorkspaceExpansionIsAppliedToTheEngineAndNeverDeletesDrawings()
    {
        Rig r;
        QCOMPARE(r.stage->workspaceRect(), QRect(-200, -100, 600, 300)); // padrão: 1 quadro por lado
        QCOMPARE(r.editor.engine()->workspaceRect(), r.stage->workspaceRect());
        r.line({-150, -50}, {-60, -40}); // no Backstage
        const QList<Stroke> strokes = r.cel()->strokes();
        r.stage->setWorkspaceExpansion(0); // desliga o Backstage
        QCOMPARE(r.editor.engine()->workspaceRect(), QRect(0, 0, 200, 100));
        QCOMPARE(r.cel()->strokes(), strokes); // nada foi apagado
        r.stage->setWorkspaceExpansion(2);
        QCOMPARE(r.stage->workspaceWidth(), 200 * 5);
        r.stage->setWorkspaceExpansion(std::nan("")); // inválido: ignorado
        QCOMPARE(r.stage->workspaceWidth(), 200 * 5);
        r.stage->setWorkspaceExpansion(99); // limitado ao máximo
        QCOMPARE(r.stage->workspaceExpansion(), WorkspaceLimits::kMaxExpansion);
        StageController again(&r.editor, r.ini());
        QCOMPARE(again.workspaceExpansion(), WorkspaceLimits::kMaxExpansion); // persistido
    }

    void aNewOrOpenedProjectGetsTheWorkspaceAndAFittedView()
    {
        Rig r;
        r.stage->setWorkspaceExpansion(0.5);
        r.stage->viewport()->setViewportSize(QSizeF(800, 600));
        r.stage->viewport()->setView(4, QPointF(10, 10));
        r.line({-60, 20}, {260, 20});
        const QString path = r.dir.filePath("p.flippad.json");
        QVERIFY(r.editor.saveProject(path));
        QVERIFY(r.editor.newProject());
        QCOMPARE(r.editor.engine()->workspaceRect(), r.stage->workspaceRect()); // o motor novo recebeu a área
        QVERIFY(r.stage->viewport()->autoFit());                               // e a vista foi ajustada
        QVERIFY(r.editor.openProject(path));
        QCOMPARE(r.editor.engine()->workspaceRect(), QRect(-100, -50, 400, 200));
        QVERIFY(r.cel() && r.cel()->bounds().left() < 0); // o Backstage voltou junto com o projeto
    }

    // ------------------------------------------------------------------------------------------ timecode
    void theTimecodeFollowsTheCurrentFrameAndTheFps()
    {
        Rig r; // 12 fps, 3 quadros
        QSignalSpy tc(r.stage.get(), &StageController::timecodeChanged);
        QCOMPARE(r.stage->timecode(), QStringLiteral("00:00:00:00"));
        QCOMPARE(r.stage->frameLabel(), QStringLiteral("Quadro 1 de 3"));
        r.editor.nextFrame();
        r.editor.nextFrame();
        QCOMPARE(r.stage->timecode(), QStringLiteral("00:00:00:02"));
        for (int i = 0; i < 12; ++i)
            r.editor.addFrame();
        r.editor.selectFrame(13);
        QCOMPARE(r.stage->timecode(), QStringLiteral("00:00:01:01")); // 13 ticks a 12 fps
        QCOMPARE(r.stage->frameLabel(), QStringLiteral("Quadro 14 de 15"));
        r.editor.setFps(6);
        QCOMPARE(r.stage->timecode(), QStringLiteral("00:00:02:01")); // 13 ticks a 6 fps
        QVERIFY(tc.count() >= 4);
    }

    // ------------------------------------------------------------------------------------------ ferramentas
    void toolsMapToTheEngineAndTheViewportMode()
    {
        Rig r;
        QCOMPARE(r.stage->tool(), QStringLiteral("pencil"));
        r.stage->selectTool(QStringLiteral("eraser"));
        QVERIFY(r.editor.isEraser());
        QCOMPARE(r.stage->viewport()->mode(), StageViewport::Draw);
        r.stage->selectTool(QStringLiteral("move"));
        QCOMPARE(r.stage->viewport()->mode(), StageViewport::Move);
        QCOMPARE(r.stage->tool(), QStringLiteral("move"));
        r.stage->selectTool(QStringLiteral("hand"));
        QCOMPARE(r.stage->tool(), QStringLiteral("hand"));
        r.stage->selectTool(QStringLiteral("qualquer"));
        QCOMPARE(r.stage->tool(), QStringLiteral("hand"));
        r.stage->selectTool(QStringLiteral("pencil"));
        QVERIFY(!r.editor.isEraser());
        QCOMPARE(r.stage->tool(), QStringLiteral("pencil"));
        r.editor.setEraser(true); // o atalho antigo (editor.eraser) também se reflete
        QCOMPARE(r.stage->tool(), QStringLiteral("eraser"));
    }

    // ------------------------------------------------------------------------------------------ mover desenho
    void movingTheDrawingGoesThroughTheRealHistory()
    {
        Rig r;
        r.line({20, 50}, {80, 50});
        const CelPtr before = r.cel();
        r.editor.undoStack()->setClean();
        QVERIFY(r.stage->moveCurrentDrawingBy(-150, 0)); // para o Backstage
        const CelPtr after = r.cel();
        QVERIFY(after.get() != before.get());
        QCOMPARE(after->bounds(), before->bounds().translated(-150, 0));
        QVERIFY(after->bounds().right() < 0);                  // saiu inteiro do Stage
        QVERIFY(r.editor.isModified());
        QCOMPARE(r.editor.undoText(), QStringLiteral("Mover desenho"));
        r.editor.undo();
        QCOMPARE(r.cel().get(), before.get());
        r.editor.redo();
        QCOMPARE(r.cel().get(), after.get());
        // limitado à área de trabalho (-200..399): o desenho para exatamente na borda
        QVERIFY(r.stage->moveCurrentDrawingBy(-100000, 0));
        QCOMPARE(r.cel()->bounds().left(), -200);
        // via viewport (o que o Stage confirma ao soltar)
        const CelPtr beforeCommit = r.cel();
        r.stage->viewport()->setMovePreview(QPoint(40, 0));
        r.stage->viewport()->commitMove();
        QVERIFY(r.cel().get() != beforeCommit.get());
        QCOMPARE(r.cel()->bounds().left(), beforeCommit->bounds().left() + 40);
    }

    void movingIsRefusedWhenThereIsNothingToMoveOrEditingIsBlocked()
    {
        Rig r;
        QVERIFY(!r.stage->moveCurrentDrawingBy(10, 10)); // célula vazia
        r.line({20, 50}, {80, 50});
        QVERIFY(!r.stage->moveCurrentDrawingBy(0, 0));   // nada a mover
        const quint64 layer = r.editor.document()->currentLayerId();
        r.editor.setLayerLocked(layer, true);
        QVERIFY(!r.stage->moveCurrentDrawingBy(10, 10)); // camada bloqueada
        r.editor.setLayerLocked(layer, false);
        r.editor.play();
        QVERIFY(!r.stage->moveCurrentDrawingBy(10, 10)); // reproduzindo
        r.editor.pause();
        QVERIFY(r.stage->moveCurrentDrawingBy(10, 10));
    }

    // ------------------------------------------------------------------------------------------ exportação
    void exportingWritesOnlyTheStageInTheBackgroundWhileEditingContinues()
    {
        Rig r;
        ExportController exporter(&r.editor);
        exporter.setExportFolder(r.dir.filePath("export"));
        r.editor.engine()->setColor(Qt::red);
        r.line({-150, -60}, {-40, -20}); // só no Backstage
        r.line({-50, 50}, {250, 50});    // atravessa o Stage
        QSignalSpy finished(&exporter, &ExportController::finished);
        QVERIFY(exporter.exportCurrentFrame());
        QVERIFY(!exporter.exportSequence()); // uma por vez
        r.line({10, 10}, {190, 10});          // editar continua liberado (o instantâneo não muda)
        QVERIFY(finished.wait(10000));
        QVERIFY2(finished.first().at(0).toBool(), qPrintable(finished.first().at(1).toString()));
        QVERIFY(!exporter.isBusy());
        QCOMPARE(exporter.progress(), 1.0);
        const QStringList files = QDir(exporter.lastFolder()).entryList({"*.png"}, QDir::Files);
        QCOMPARE(files.size(), 1); // V.3 fase 8: "<projeto> - quadro 0001.png" direto na pasta de exportação
        QVERIFY(files.first().endsWith(QStringLiteral("quadro 0001.png")));
        QCOMPARE(QFileInfo(exporter.lastPath()).fileName(), files.first());
        const QImage png(QDir(exporter.lastFolder()).filePath(files.first()));
        QCOMPARE(png.size(), QSize(200, 100));                 // tamanho do Stage, não da área de trabalho
        QCOMPARE(png.pixelColor(100, 50), QColor(Qt::red));    // o traço que atravessa o Stage
        QCOMPARE(png.pixelColor(100, 10), paperColor());       // o traço feito DEPOIS de exportar não aparece

        finished.clear();
        exporter.setTransparentBackground(true);
        QVERIFY(exporter.exportSequence());
        QVERIFY(finished.wait(10000));
        QVERIFY(finished.first().at(0).toBool());
        const QStringList seq = QDir(exporter.lastFolder()).entryList({"*.png"}, QDir::Files, QDir::Name);
        QCOMPARE(seq.size(), 3); // 3 quadros de 1 tick
        QCOMPARE(QImage(QDir(exporter.lastFolder()).filePath(seq.first())).pixelColor(5, 5).alpha(), 0); // fundo transparente
    }

    void exportFailuresAreReported()
    {
        Rig r;
        ExportController exporter(&r.editor);
        QFile blocker(r.dir.filePath("bloqueio"));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        exporter.setExportFolder(r.dir.filePath("bloqueio")); // é um arquivo: não dá para criar pastas dentro
        QSignalSpy finished(&exporter, &ExportController::finished);
        QVERIFY(exporter.exportSequence());
        QVERIFY(finished.wait(10000));
        QVERIFY(!finished.first().at(0).toBool());
        QVERIFY(exporter.status().contains(QStringLiteral("falhou")));
    }
};

QTEST_MAIN(TstStageController)
#include "tst_stagecontroller.moc"
