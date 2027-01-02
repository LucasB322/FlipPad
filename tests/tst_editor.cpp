#include <limits>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "app/EditorController.h"
#include "persistence/ProjectSerializer.h"

using namespace flippad;

namespace {

AnimationSettings smallCanvas()
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 100;
    return s;
}

InputSample sample(double x, double y)
{
    InputSample s;
    s.position = QPointF(x, y);
    return s;
}

// Desenha como a interface faz: pelo motor (o controlador registra o traço no histórico).
void drawLine(EditorController& c, QPointF a, QPointF b, int steps = 8)
{
    c.engine()->beginStroke(sample(a.x(), a.y()));
    for (int i = 1; i <= steps; ++i) {
        const double t = double(i) / steps;
        c.engine()->addSample(sample(a.x() + (b.x() - a.x()) * t, a.y() + (b.y() - a.y()) * t));
    }
    c.engine()->endStroke();
}

struct Rig {
    QTemporaryDir dir;
    EditorController c{smallCanvas(), 3};
    Rig() { c.setProjectsFolder(dir.path()); }
    AnimationDocument* doc() { return c.document(); }
    CelPtr cel(int frameIndex, int layerIndex)
    {
        return doc()->cel(doc()->frameAt(frameIndex).id(), doc()->layerAt(layerIndex).id);
    }
    LayerId layerId(int index) { return doc()->layerAt(index).id; }
    int steps() { return c.undoStack()->count(); }
};

// Projeto grande o bastante para que gravar/abrir leve um tempo que dê para medir.
void makeHeavy(Rig& r, int frames, int strokesPerCel)
{
    while (r.c.frameCount() < frames)
        r.c.addFrame();
    AnimationDocument* d = r.doc();
    QRandomGenerator rng(5);
    for (int f = 0; f < d->frameCount(); ++f) {
        for (int l = 1; l < 4; ++l) {
            QList<Stroke> list;
            for (int i = 0; i < strokesPerCel; ++i) {
                Stroke st;
                st.id = d->allocateStrokeId();
                st.brush.width = float(3 + i % 7);
                st.brush.color = QColor::fromRgb(int(rng.bounded(256u)), int(rng.bounded(256u)), int(rng.bounded(256u)));
                double x = rng.bounded(150), y = rng.bounded(80);
                for (int k = 0; k < 25; ++k) {
                    x += int(rng.bounded(9u)) - 4;
                    y += int(rng.bounded(9u)) - 4;
                    st.points.append(StrokePoint{float(x), float(y), 0.5f});
                }
                list.append(std::move(st));
            }
            d->setCel(d->frameAt(f).id(), d->layerAt(l).id, CelContent::create(d->allocateContentId(), std::move(list)));
        }
    }
}

QStringList layerSummary(AnimationDocument* d)
{
    QStringList out;
    for (int i = 0; i < d->layerCount(); ++i) {
        const Layer& l = d->layerAt(i);
        out << QStringLiteral("%1:%2:%3:%4:%5").arg(l.id).arg(l.name).arg(l.visible).arg(l.opacity).arg(l.locked);
    }
    return out;
}

} // namespace

class TstEditor : public QObject {
    Q_OBJECT
private slots:
    void startsWithFourLayersThreeFramesAndTheCharacterLayerSelected()
    {
        Rig r;
        QCOMPARE(r.c.frameCount(), 3);
        QCOMPARE(r.c.layerCount(), 4);
        QCOMPARE(r.c.currentLayerId(), qulonglong(r.layerId(2)));
        QVERIFY(r.c.canDraw());
        QCOMPARE(r.c.drawBlockReason(), QString());
        QVERIFY(!r.c.canUndo() && !r.c.canRedo());
        QVERIFY(!r.c.isModified());
        QVERIFY(r.c.currentCelEmpty());
        QCOMPARE(r.c.projectName(), QStringLiteral("Sem título"));
        QCOMPARE(r.c.canvasWidth(), 200);
        QVERIFY(r.c.timeline() && r.c.layers() && r.c.renderer());
    }

    void aStrokeIsOneUndoStepOnTheSelectedCellOnly()
    {
        Rig r;
        QSignalSpy history(&r.c, &EditorController::historyChanged);
        drawLine(r.c, {20, 50}, {180, 50});
        QVERIFY(r.cel(0, 2));
        QCOMPARE(r.cel(0, 2)->strokeCount(), 1);
        for (int f = 0; f < 3; ++f) {
            for (int l = 0; l < 4; ++l)
                QCOMPARE(bool(r.cel(f, l)), f == 0 && l == 2); // nenhuma outra célula foi tocada
        }
        QCOMPARE(r.steps(), 1);
        QVERIFY(r.c.canUndo());
        QCOMPARE(r.c.undoText(), QStringLiteral("Traço"));
        QVERIFY(r.c.isModified());
        QVERIFY(!r.c.currentCelEmpty());
        QVERIFY(history.count() > 0);

        r.c.undo();
        QVERIFY(!r.cel(0, 2));
        QVERIFY(r.c.canRedo());
        QVERIFY(!r.c.isModified());
        r.c.redo();
        QCOMPARE(r.cel(0, 2)->strokeCount(), 1);
    }

    void eraserStrokesAreNamedAndUndoable()
    {
        Rig r;
        drawLine(r.c, {20, 50}, {180, 50});
        r.c.setEraser(true);
        drawLine(r.c, {100, 10}, {100, 90});
        QCOMPARE(r.c.undoText(), QStringLiteral("Borracha"));
        QCOMPARE(r.cel(0, 2)->strokeCount(), 2);
        r.c.undo();
        QCOMPARE(r.cel(0, 2)->strokeCount(), 1);
    }

    void drawingFollowsTheSelectedLayerAndFrame()
    {
        Rig r;
        r.c.selectLayer(r.layerId(0));
        r.c.selectFrame(1);
        drawLine(r.c, {20, 50}, {180, 50});
        for (int f = 0; f < 3; ++f) {
            for (int l = 0; l < 4; ++l)
                QCOMPARE(bool(r.cel(f, l)), f == 1 && l == 0);
        }
    }

    void lockedLayersBlockDrawingAndClearingButNotOtherEdits()
    {
        Rig r;
        const LayerId id = r.layerId(2);
        drawLine(r.c, {20, 50}, {180, 50});
        const CelPtr before = r.cel(0, 2);

        QSignalSpy state(&r.c, &EditorController::layerStateChanged);
        r.c.setLayerLocked(id, true);
        QVERIFY(state.count() > 0);
        QVERIFY(!r.c.canDraw());
        QCOMPARE(r.c.drawBlockReason(), QStringLiteral("locked"));
        drawLine(r.c, {20, 20}, {180, 20});
        QVERIFY(r.cel(0, 2).get() == before.get()); // nada foi desenhado
        r.c.clearCel();
        QVERIFY(r.cel(0, 2).get() == before.get()); // nem limpo

        QVERIFY(r.c.renameLayer(id, QStringLiteral("Trancada"))); // propriedades continuam editáveis
        r.c.setLayerOpacity(id, 0.5);
        r.c.setLayerVisible(id, false);
        r.c.setLayerVisible(id, true);

        r.c.setLayerLocked(id, false);
        QVERIFY(r.c.canDraw());
        drawLine(r.c, {20, 20}, {180, 20});
        QCOMPARE(r.cel(0, 2)->strokeCount(), 2);
        r.c.clearCel();
        QVERIFY(!r.cel(0, 2));
        r.c.undo();
        QCOMPARE(r.cel(0, 2)->strokeCount(), 2);
    }

    void hiddenLayersBlockDrawing()
    {
        Rig r;
        r.c.setLayerVisible(r.layerId(2), false);
        QVERIFY(!r.c.canDraw());
        QCOMPARE(r.c.drawBlockReason(), QStringLiteral("hidden"));
        drawLine(r.c, {20, 50}, {180, 50});
        QVERIFY(!r.cel(0, 2));
        r.c.setLayerVisible(r.layerId(2), true);
        drawLine(r.c, {20, 50}, {180, 50});
        QVERIFY(r.cel(0, 2));
    }

    void drawingIsBlockedWhilePlaying()
    {
        Rig r;
        r.c.play();
        QVERIFY(r.c.isPlaying());
        QVERIFY(!r.c.canDraw());
        QCOMPARE(r.c.drawBlockReason(), QStringLiteral("playing"));
        drawLine(r.c, {20, 50}, {180, 50});
        QCOMPARE(r.steps(), 0);
        r.c.pause();
        QVERIFY(r.c.canDraw());
        drawLine(r.c, {20, 50}, {180, 50});
        QCOMPARE(r.steps(), 1);
    }

    void layerLifecycleWithUndo()
    {
        Rig r;
        const QStringList initial = layerSummary(r.doc());
        const LayerId start = r.c.currentLayerId();

        r.c.addLayer();
        QCOMPARE(r.c.layerCount(), 5);
        const LayerId first = r.c.currentLayerId(); // a nova camada é selecionada, logo acima da anterior
        QCOMPARE(r.doc()->indexOfLayer(first), r.doc()->indexOfLayer(start) + 1);
        QCOMPARE(r.doc()->layerById(first)->name, QStringLiteral("Camada 1"));
        r.c.addLayer();
        QCOMPARE(r.doc()->layerById(r.c.currentLayerId())->name, QStringLiteral("Camada 2"));

        QVERIFY(r.c.renameLayer(first, QStringLiteral("  Neve  ")));
        QCOMPARE(r.doc()->layerById(first)->name, QStringLiteral("Neve"));
        QVERIFY(!r.c.renameLayer(first, QStringLiteral("   ")));
        QVERIFY(!r.c.renameLayer(424242, QStringLiteral("x")));
        QCOMPARE(r.doc()->layerById(first)->name, QStringLiteral("Neve"));

        const int top = r.doc()->layerCount() - 1;
        const LayerId topId = r.layerId(top);
        const int stepsBefore = r.steps();
        r.c.moveLayerBy(topId, +1); // já está no topo: nada acontece
        QCOMPARE(r.steps(), stepsBefore);
        r.c.moveLayerBy(topId, -1);
        QCOMPARE(r.doc()->indexOfLayer(topId), top - 1);
        r.c.moveLayerBy(r.layerId(0), -1); // já está na base
        QCOMPARE(r.steps(), stepsBefore + 1);

        r.c.deleteLayer(first);
        QCOMPARE(r.c.layerCount(), 5);
        QVERIFY(!r.doc()->layerById(first));

        while (r.c.canUndo())
            r.c.undo();
        QCOMPARE(layerSummary(r.doc()), initial);
        QCOMPARE(r.c.currentLayerId(), qulonglong(start));
    }

    void deletingALayerWithContentAndUndoingRestoresEveryFrame()
    {
        Rig r;
        const LayerId layer = r.layerId(1);
        r.c.selectLayer(layer);
        r.c.selectFrame(0);
        drawLine(r.c, {20, 20}, {180, 20});
        r.c.selectFrame(2);
        drawLine(r.c, {20, 60}, {180, 60});
        const CelPtr a = r.cel(0, 1), b = r.cel(2, 1);

        r.c.deleteLayer(layer);
        QCOMPARE(r.c.layerCount(), 3);
        for (int f = 0; f < 3; ++f)
            QVERIFY(r.doc()->frameAt(f).cels().isEmpty());

        r.c.undo();
        QCOMPARE(r.c.layerCount(), 4);
        QCOMPARE(r.c.currentLayerId(), qulonglong(layer));
        QVERIFY(r.cel(0, 1).get() == a.get()); // os MESMOS conteúdos voltam
        QVERIFY(r.cel(2, 1).get() == b.get());
        QVERIFY(!r.cel(1, 1));
        r.c.redo();
        QVERIFY(!r.doc()->layerById(layer));
    }

    void deletingAFrameAndUndoingRestoresItWithAllItsLayers()
    {
        Rig r;
        r.c.selectFrame(1);
        for (int l = 0; l < 4; ++l) {
            r.c.selectLayer(r.layerId(l));
            drawLine(r.c, {20, 20.0 + l * 15}, {180, 20.0 + l * 15});
        }
        const FrameId frame = r.doc()->currentFrameId();
        QList<CelPtr> cels;
        for (int l = 0; l < 4; ++l)
            cels << r.cel(1, l);

        r.c.deleteFrame();
        QCOMPARE(r.c.frameCount(), 2);
        QVERIFY(!r.doc()->frameById(frame));
        QVERIFY(r.c.currentIndex() >= 0 && r.c.currentIndex() < r.c.frameCount());

        r.c.undo();
        QCOMPARE(r.c.frameCount(), 3);
        QCOMPARE(r.doc()->currentFrameId(), frame);
        for (int l = 0; l < 4; ++l)
            QVERIFY(r.cel(1, l).get() == cels[l].get());
    }

    void theLastFrameAndTheLastLayerCannotBeDeleted()
    {
        Rig r;
        while (r.c.canDeleteFrame())
            r.c.deleteFrame();
        while (r.c.canDeleteLayer())
            r.c.deleteLayer(r.c.currentLayerId());
        QCOMPARE(r.c.frameCount(), 1);
        QCOMPARE(r.c.layerCount(), 1);
        const int steps = r.steps();
        r.c.deleteFrame();
        r.c.deleteLayer(r.c.currentLayerId());
        QCOMPARE(r.steps(), steps);
        QVERIFY(!r.c.canDeleteFrame() && !r.c.canDeleteLayer());
        drawLine(r.c, {20, 50}, {180, 50}); // o documento mínimo continua utilizável
        QVERIFY(r.cel(0, 0));
    }

    void draggingTheOpacityControlIsASingleUndoStep()
    {
        Rig r;
        const LayerId id = r.layerId(1);
        const int base = r.steps();
        r.c.setLayerOpacity(id, 0.8, true);
        r.c.setLayerOpacity(id, 0.6, true);
        r.c.setLayerOpacity(id, 0.4, true);
        r.c.endLayerOpacityDrag();
        QCOMPARE(r.steps(), base + 1);
        QCOMPARE(r.doc()->layerById(id)->opacity, 0.4);
        r.c.undo();
        QCOMPARE(r.doc()->layerById(id)->opacity, 1.0);
        r.c.redo();
        QCOMPARE(r.doc()->layerById(id)->opacity, 0.4);

        r.c.setLayerOpacity(id, 0.2, true); // outro arraste: outro passo
        r.c.endLayerOpacityDrag();
        QCOMPARE(r.steps(), base + 2);
        r.c.undo();
        QCOMPARE(r.doc()->layerById(id)->opacity, 0.4);

        r.c.setLayerOpacity(id, 0.9); // valores digitados: um passo para cada
        r.c.setLayerOpacity(id, 0.8);
        QCOMPARE(r.steps(), base + 3);
        r.c.setLayerOpacity(id, 5.0); // limitado a [0,1]
        QCOMPARE(r.doc()->layerById(id)->opacity, 1.0);
        const int steps = r.steps();
        r.c.setLayerOpacity(id, std::numeric_limits<double>::quiet_NaN()); // ignorado
        r.c.setLayerOpacity(id, 1.0);                                      // não mudou: sem passo
        QCOMPARE(r.steps(), steps);
    }

    void visibilityAndLockAreUndoable()
    {
        Rig r;
        const LayerId id = r.layerId(0);
        r.c.setLayerVisible(id, false);
        r.c.setLayerLocked(id, true);
        QVERIFY(!r.doc()->layerById(id)->visible && r.doc()->layerById(id)->locked);
        r.c.undo();
        QVERIFY(!r.doc()->layerById(id)->locked);
        r.c.undo();
        QVERIFY(r.doc()->layerById(id)->visible);
        r.c.redo();
        QVERIFY(!r.doc()->layerById(id)->visible);
    }

    void duplicatingAFrameSharesContentAndEditsDiverge()
    {
        Rig r;
        drawLine(r.c, {20, 50}, {180, 50});
        const CelPtr original = r.cel(0, 2);
        r.c.duplicateFrame();
        QCOMPARE(r.c.frameCount(), 4);
        QCOMPARE(r.c.currentIndex(), 1);
        QVERIFY(r.cel(1, 2).get() == original.get()); // nada foi copiado
        drawLine(r.c, {20, 20}, {180, 20});          // edita só a cópia
        QVERIFY(r.cel(0, 2).get() == original.get());
        QCOMPARE(r.cel(0, 2)->strokeCount(), 1);
        QCOMPARE(r.cel(1, 2)->strokeCount(), 2);
    }

    void editingActionsPauseThePlayback()
    {
        Rig r;
        const auto playThen = [&](auto action, const char* what) {
            r.c.play();
            QVERIFY2(r.c.isPlaying(), what);
            action();
            QVERIFY2(!r.c.isPlaying(), what);
        };
        playThen([&] { r.c.addFrame(); }, "addFrame");
        playThen([&] { r.c.selectFrame(0); }, "selectFrame");
        playThen([&] { r.c.addLayer(); }, "addLayer");
        playThen([&] { r.c.undo(); }, "undo");
        playThen([&] { r.c.setLayerVisible(r.layerId(0), false); }, "visibilidade");
        playThen([&] { r.c.duplicateFrame(); }, "duplicateFrame");
        r.c.play();
        r.c.togglePlayback();
        QVERIFY(!r.c.isPlaying());
    }

    void aStrokeInProgressIsCommittedBeforeAnotherEdit()
    {
        Rig r;
        r.c.engine()->beginStroke(sample(20, 50));
        r.c.engine()->addSample(sample(100, 50));
        QVERIFY(r.c.engine()->isStroking());
        r.c.addFrame(); // qualquer edição finaliza o traço antes
        QVERIFY(!r.c.engine()->isStroking());
        QCOMPARE(r.steps(), 2);
        QCOMPARE(r.cel(0, 2)->strokeCount(), 1); // o traço ficou no quadro de origem
        r.c.undo();
        QCOMPARE(r.c.frameCount(), 3);
        r.c.undo();
        QVERIFY(!r.cel(0, 2));
    }

    void invalidArgumentsAreIgnored()
    {
        Rig r;
        const int steps = r.steps();
        r.c.selectFrame(-1);
        r.c.selectFrame(99);
        r.c.selectLayer(424242);
        r.c.moveFrame(0, 0);
        r.c.moveFrame(-1, 2);
        r.c.moveFrame(0, 9);
        r.c.moveCurrentFrame(-1); // já está no primeiro
        r.c.previousFrame();
        r.c.moveLayerBy(424242, 1);
        r.c.deleteLayer(424242);
        r.c.setLayerVisible(424242, false);
        r.c.setLayerLocked(424242, true);
        r.c.setLayerOpacity(424242, 0.5);
        r.c.clearCel(); // célula vazia: nada a limpar
        QCOMPARE(r.steps(), steps);
        QCOMPARE(r.c.currentIndex(), 0);
        r.c.nextFrame();
        r.c.nextFrame();
        r.c.nextFrame(); // não passa do último
        QCOMPARE(r.c.currentIndex(), 2);
        r.c.moveCurrentFrame(+1);
        QCOMPARE(r.steps(), steps);
    }

    void fpsIsClampedAndMarksTheProjectModified()
    {
        Rig r;
        QSignalSpy fps(&r.c, &EditorController::fpsChanged);
        r.c.setFps(24);
        QCOMPARE(r.c.fps(), 24);
        QCOMPARE(fps.count(), 1);
        QVERIFY(r.c.isModified());
        r.c.setFps(0);
        QCOMPARE(r.c.fps(), AnimationSettings::kMinFps);
        r.c.setFps(500);
        QCOMPARE(r.c.fps(), AnimationSettings::kMaxFps);
    }

    // ------------------------------------------------------------------------ projeto
    void saveAndOpenRestoreAMultiLayerProject()
    {
        Rig r;
        for (int l = 0; l < 3; ++l) {
            r.c.selectLayer(r.layerId(l));
            for (int f = 0; f < 2; ++f) {
                r.c.selectFrame(f);
                drawLine(r.c, {20, 20.0 + l * 20 + f * 5}, {180, 30.0 + l * 20});
            }
        }
        r.c.duplicateFrame(); // conteúdo compartilhado
        r.c.setLayerOpacity(r.layerId(1), 0.4);
        r.c.setLayerLocked(r.layerId(0), true);
        r.c.setLayerVisible(r.layerId(3), false);
        QVERIFY(r.c.renameLayer(r.layerId(2), QStringLiteral("Heroína — ação")));
        r.c.setFps(18);
        r.c.selectFrame(1);
        r.c.selectLayer(r.layerId(1));
        QVERIFY(r.c.isModified());

        const QString path = r.dir.filePath(QStringLiteral("meu.flippad.json"));
        QVERIFY2(r.c.saveProject(path), qPrintable(r.c.lastError()));
        QVERIFY(QFile::exists(path));
        QVERIFY(!r.c.isModified());
        QCOMPARE(r.c.projectName(), QStringLiteral("meu"));
        const QByteArray saved = ProjectSerializer::toJson(*r.doc()).toJson();

        r.c.addFrame(); // mexe depois de salvar...
        drawLine(r.c, {5, 5}, {50, 50});
        QVERIFY(r.c.isModified());

        QSignalSpy session(&r.c, &EditorController::sessionChanged);
        TimelineModel* oldTimeline = r.c.timeline();
        QVERIFY2(r.c.openProject(path), qPrintable(r.c.lastError())); // ... e reabre
        QCOMPARE(session.count(), 1);
        QVERIFY(r.c.timeline() != oldTimeline); // sessão nova: peças novas ligadas ao documento novo
        QCOMPARE(ProjectSerializer::toJson(*r.doc()).toJson(), saved);
        QCOMPARE(r.c.fps(), 18);
        QVERIFY(!r.c.canUndo()); // o histórico recomeça
        QVERIFY(!r.c.isModified());
        QCOMPARE(r.c.layerCount(), 4);
        QCOMPARE(r.doc()->layerById(r.layerId(2))->name, QStringLiteral("Heroína — ação"));
        QCOMPARE(r.c.timeline()->rowCount(), r.c.frameCount());
        QCOMPARE(r.c.layers()->rowCount(), 4);

        drawLine(r.c, {5, 5}, {50, 50}); // o projeto reaberto está totalmente utilizável
        QCOMPARE(r.steps(), 1);
        r.c.undo();
        QVERIFY(!r.c.isModified());
    }

    void openingAnInvalidOrMissingFileKeepsTheCurrentProject()
    {
        Rig r;
        drawLine(r.c, {20, 50}, {180, 50});
        const CelPtr before = r.cel(0, 2);
        QSignalSpy session(&r.c, &EditorController::sessionChanged);

        QVERIFY(!r.c.openProject(r.dir.filePath(QStringLiteral("nao-existe.flippad.json"))));
        QVERIFY(!r.c.lastError().isEmpty());

        QFile bad(r.dir.filePath(QStringLiteral("lixo.flippad.json")));
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("isto não é um projeto");
        bad.close();
        QVERIFY(!r.c.openProject(bad.fileName()));
        QVERIFY(r.c.lastError().contains(QStringLiteral("inválido")));

        QCOMPARE(session.count(), 0); // nada foi trocado
        QVERIFY(r.cel(0, 2).get() == before.get());
        QVERIFY(r.c.canUndo());
    }

    void theModifiedFlagTracksEditsUndoAndSaves()
    {
        Rig r;
        QVERIFY(!r.c.isModified());
        drawLine(r.c, {20, 50}, {180, 50});
        QVERIFY(r.c.isModified());
        QVERIFY(r.c.saveProject()); // sem caminho: cria "Projeto 1" na pasta de projetos
        QVERIFY(!r.c.isModified());
        QCOMPARE(r.c.projectName(), QStringLiteral("Projeto 1"));
        drawLine(r.c, {20, 20}, {180, 20});
        QVERIFY(r.c.isModified());
        r.c.undo();
        QVERIFY(!r.c.isModified()); // voltou ao estado salvo
        r.c.redo();
        QVERIFY(r.c.isModified());
    }

    // ------------------------------------------------------------------------ gravar/abrir em segundo plano
    void asyncSaveKeepsTheEventLoopAliveAndBlocksEditsUntilItEnds()
    {
        Rig r;
        makeHeavy(r, 200, 20);
        drawLine(r.c, {20, 50}, {180, 50}); // marca como modificado
        QVERIFY(r.c.isModified());
        const QString path = r.dir.filePath(QStringLiteral("grande.flippad.json"));
        QSignalSpy done(&r.c, &EditorController::ioFinished);
        QSignalSpy busy(&r.c, &EditorController::busyChanged);
        int ticks = 0;
        QTimer heartbeat;
        connect(&heartbeat, &QTimer::timeout, this, [&] { ++ticks; });
        heartbeat.start(2);

        const int frames = r.c.frameCount();
        r.c.saveProjectAsync(path);
        QVERIFY(r.c.isBusy());
        QCOMPARE(r.c.busyText(), QStringLiteral("Salvando…"));
        // nada edita o projeto enquanto grava
        r.c.addFrame();
        r.c.deleteFrame();
        r.c.undo();
        r.c.addLayer();
        QVERIFY(!r.c.renameLayer(r.layerId(1), QStringLiteral("x")));
        QVERIFY(!r.c.newProject());
        QVERIFY(!r.c.saveProject());
        r.c.play();
        QVERIFY(!r.c.isPlaying());
        QVERIFY(!r.c.engine()->isInputEnabled()); // nem desenho
        QCOMPARE(r.c.frameCount(), frames);
        QCOMPARE(r.c.layerCount(), 4);

        QVERIFY(done.wait(60000));
        QCOMPARE(done.count(), 1);
        const QVariantList args = done.takeFirst();
        QVERIFY2(args.at(0).toBool(), qPrintable(args.at(2).toString()));
        QCOMPARE(args.at(1).toString(), QStringLiteral("save"));
        QVERIFY(!r.c.isBusy());
        QVERIFY(busy.count() >= 2); // ligou e desligou
        QVERIFY(!r.c.isModified());
        QCOMPARE(r.c.projectPath(), path);
        QVERIFY(r.c.engine()->isInputEnabled());
        heartbeat.stop();
        QVERIFY2(ticks >= 3, qPrintable(QStringLiteral("o laço de eventos parou durante a gravação (%1 batidas)").arg(ticks)));
        qInfo() << "batidas do laço de eventos durante a gravação:" << ticks;

        const LoadResult back = ProjectSerializer::load(path);
        QVERIFY2(back.ok(), qPrintable(back.error));
        QCOMPARE(back.document->frameCount(), frames);
        r.c.addFrame(); // e a edição volta ao normal
        QCOMPARE(r.c.frameCount(), frames + 1);
    }

    void asyncOpenKeepsTheOldSessionUntilTheNewOneIsReady()
    {
        Rig source;
        makeHeavy(source, 150, 15);
        const QString path = source.dir.filePath(QStringLiteral("origem.flippad.json"));
        QVERIFY(source.c.saveProject(path));

        Rig r;
        drawLine(r.c, {20, 50}, {180, 50});
        const CelPtr mine = r.cel(0, 2);
        QSignalSpy done(&r.c, &EditorController::ioFinished);
        r.c.openProjectAsync(path);
        QVERIFY(r.c.isBusy());
        QCOMPARE(r.c.busyText(), QStringLiteral("Abrindo…"));
        QCOMPARE(r.c.frameCount(), 3);   // o projeto atual segue de pé até o novo estar pronto
        QCOMPARE(r.cel(0, 2), mine);
        QVERIFY(done.wait(60000));
        QVERIFY2(done.first().at(0).toBool(), qPrintable(done.first().at(2).toString()));
        QCOMPARE(done.first().at(1).toString(), QStringLiteral("open"));
        QCOMPARE(r.c.frameCount(), 150);
        QCOMPARE(r.c.projectPath(), path);
        QVERIFY(!r.c.isBusy());
        QVERIFY(!r.c.isModified());
        QVERIFY(r.c.engine()->isInputEnabled());
        QVERIFY(r.c.renderer() && r.c.timeline());
    }

    void asyncOpenOfABrokenFileLeavesTheCurrentProjectUntouched()
    {
        Rig r;
        drawLine(r.c, {20, 50}, {180, 50});
        const CelPtr mine = r.cel(0, 2);
        const QString bad = r.dir.filePath(QStringLiteral("quebrado.flippad.json"));
        { QFile f(bad); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("{ \"format\": \"flippad-project\", \"version\": "); }
        QSignalSpy done(&r.c, &EditorController::ioFinished);
        r.c.openProjectAsync(bad);
        QVERIFY(done.wait(30000));
        QVERIFY(!done.first().at(0).toBool());
        QVERIFY(!done.first().at(2).toString().isEmpty());
        QVERIFY(!r.c.lastError().isEmpty());
        QVERIFY(!r.c.isBusy());
        QCOMPARE(r.cel(0, 2), mine);    // mesmo objeto: nada foi trocado
        QVERIFY(r.c.isModified());
        QVERIFY(r.c.engine()->isInputEnabled());
        drawLine(r.c, {20, 60}, {180, 60}); // e dá para continuar desenhando
        QCOMPARE(r.cel(0, 2)->strokeCount(), 2);
    }

    void openingFromTheBackupTellsTheUser()
    {
        Rig r;
        const QString path = r.dir.filePath(QStringLiteral("p.flippad.json"));
        drawLine(r.c, {20, 50}, {180, 50});
        QVERIFY(r.c.saveProject(path));
        drawLine(r.c, {20, 60}, {180, 60});
        QVERIFY(r.c.saveProject(path)); // 2ª gravação: a anterior vira .bak
        {
            QFile f(path);
            QVERIFY(f.open(QIODevice::ReadWrite));
            QVERIFY(f.resize(f.size() / 2)); // arquivo principal cortado
        }
        Rig other;
        QVERIFY2(other.c.openProject(path), qPrintable(other.c.lastError())); // versão síncrona
        QVERIFY(!other.c.notice().isEmpty());
        QCOMPARE(other.cel(0, 2)->strokeCount(), 1); // a versão anterior à última gravação
        other.c.clearNotice();
        QVERIFY(other.c.notice().isEmpty());

        Rig third;
        QSignalSpy done(&third.c, &EditorController::ioFinished);
        third.c.openProjectAsync(path); // versão em segundo plano
        QVERIFY(done.wait(30000));
        QVERIFY(done.first().at(0).toBool());
        QVERIFY(!third.c.notice().isEmpty());
        third.c.newProject();
        QVERIFY(third.c.notice().isEmpty()); // projeto novo limpa o aviso
    }

    void closingTheEditorWhileSavingWaitsForTheSave()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("fechar.flippad.json"));
        {
            auto r = std::make_unique<Rig>();
            makeHeavy(*r, 120, 15);
            r->c.saveProjectAsync(path);
            QVERIFY(r->c.isBusy());
        } // o destrutor espera a gravação em andamento: fechar o aplicativo não perde o projeto
        const LoadResult back = ProjectSerializer::load(path);
        QVERIFY2(back.ok(), qPrintable(back.error));
        QCOMPARE(back.document->frameCount(), 120);
    }

    void aSecondBackgroundRequestWhileBusyIsIgnored()
    {
        Rig r;
        makeHeavy(r, 80, 10);
        const QString a = r.dir.filePath(QStringLiteral("a.flippad.json"));
        const QString b = r.dir.filePath(QStringLiteral("b.flippad.json"));
        QSignalSpy done(&r.c, &EditorController::ioFinished);
        r.c.saveProjectAsync(a);
        r.c.saveProjectAsync(b);
        r.c.openProjectAsync(a);
        QVERIFY(done.wait(30000));
        QTest::qWait(150);
        QCOMPARE(done.count(), 1);
        QVERIFY(QFile::exists(a));
        QVERIFY(!QFile::exists(b));
    }

    void newProjectStartsFreshButKeepsTheToolSettings()
    {
        Rig r;
        r.c.setBrushColor(QColor(Qt::magenta));
        r.c.setBrushWidth(17);
        r.c.setEraser(true);
        drawLine(r.c, {20, 50}, {180, 50});
        r.c.addLayer();
        r.c.newProject();
        QCOMPARE(r.c.layerCount(), 4);
        QCOMPARE(r.c.frameCount(), 3);
        QVERIFY(!r.c.canUndo() && !r.c.isModified());
        QVERIFY(r.c.currentCelEmpty());
        QCOMPARE(r.c.canvasWidth(), 200);
        QCOMPARE(r.c.brushColor(), QColor(Qt::magenta)); // a ferramenta continua a mesma
        QCOMPARE(r.c.brushWidth(), 17.0);
        QVERIFY(r.c.isEraser());
        QCOMPARE(r.c.projectName(), QStringLiteral("Sem título"));
    }

    void projectNamesListTheSavedProjectsAndCanBeOpenedByName()
    {
        Rig r;
        QVERIFY(r.c.projectNames().isEmpty());
        drawLine(r.c, {20, 50}, {180, 50});
        QVERIFY(r.c.saveProject());
        r.c.newProject();
        QVERIFY(r.c.saveProject());
        const QStringList names = r.c.projectNames();
        QCOMPARE(names.size(), 2);
        QVERIFY(names.contains(QStringLiteral("Projeto 1")) && names.contains(QStringLiteral("Projeto 2")));
        QVERIFY(r.c.openProjectNamed(QStringLiteral("Projeto 1")));
        QVERIFY(r.cel(0, 2)); // o desenho do projeto 1
        QVERIFY(!r.c.openProjectNamed(QStringLiteral("Inexistente")));
    }

    void savingToAnInvalidLocationReportsAnErrorAndKeepsTheProject()
    {
        Rig r;
        drawLine(r.c, {20, 50}, {180, 50});
        QVERIFY(!r.c.saveProject(r.dir.path())); // um diretório não é um arquivo
        QVERIFY(!r.c.lastError().isEmpty());
        QVERIFY(r.c.isModified());
        QVERIFY(r.c.canUndo());
    }

    void savingFromAFileUrlWorks()
    {
        Rig r;
        const QString path = r.dir.filePath(QStringLiteral("url.flippad.json"));
        QVERIFY(r.c.saveProject(QUrl::fromLocalFile(path).toString()));
        QVERIFY(QFile::exists(path));
        QVERIFY(r.c.openProject(QUrl::fromLocalFile(path).toString()));
    }

    void stateSignalsFireForTheInterface()
    {
        Rig r;
        QSignalSpy frames(&r.c, &EditorController::frameStateChanged);
        QSignalSpy layers(&r.c, &EditorController::layerStateChanged);
        QSignalSpy playing(&r.c, &EditorController::playingChanged);
        QSignalSpy brush(&r.c, &EditorController::brushChanged);
        QSignalSpy view(&r.c, &EditorController::viewChanged);

        r.c.addFrame();
        QVERIFY(frames.count() > 0);
        r.c.addLayer();
        QVERIFY(layers.count() > 0);
        r.c.play();
        QVERIFY(playing.count() >= 1);
        r.c.pause();
        r.c.setBrushWidth(30);
        r.c.setEraser(true);
        QVERIFY(brush.count() >= 2);
        r.c.setOnionSkin(true);
        r.c.setGridVisible(true);
        r.c.setOnionSkin(true); // sem mudança: sem sinal
        QCOMPARE(view.count(), 2);
    }

    void playbackAdvancesFramesInRealTimeAndStopsAtEdits()
    {
        Rig r;
        r.c.setFps(30);
        QSignalSpy frames(&r.c, &EditorController::frameStateChanged);
        r.c.play();
        QTest::qWait(400);
        r.c.pause();
        QVERIFY2(frames.count() >= 6, qPrintable(QString::number(frames.count())));
        const int at = r.c.currentIndex();
        QTest::qWait(150);
        QCOMPARE(r.c.currentIndex(), at); // pausado: não anda mais
    }
};

QTEST_MAIN(TstEditor)
#include "tst_editor.moc"
