// Timeline Flipbook (V.3 fase 4) sem interface: substituir quadros, seleção múltipla, operações em lote com
// desfazer/refazer (todas as camadas juntas), exposição, espelhar, limpar, camadas (duplicar, combinar, mesclagem),
// onion skin, modos de reprodução e o formato v3.
#include <QElapsedTimer>
#include <algorithm>
#include <functional>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "animation/PlaybackController.h"
#include "app/EditorController.h"
#include "app/StageController.h"
#include "app/TimelineController.h"
#include "drawing/StrokeRenderer.h"
#include "export/FrameExporter.h"
#include "history/BatchCommands.h"
#include "persistence/ProjectSerializer.h"
#include "persistence/ProjectContainer.h"
#include "rendering/FrameRenderer.h"
#include "timeline/TimelineModel.h"

using namespace flippad;

namespace {
AnimationSettings canvas(int w = 120, int h = 80)
{
    AnimationSettings s;
    s.canvasWidth = w;
    s.canvasHeight = h;
    return s;
}

InputSample sample(double x, double y)
{
    InputSample s;
    s.position = QPointF(x, y);
    return s;
}

void line(EditorController& c, QPointF a, QPointF b, float width = 6)
{
    c.setBrushWidth(width);
    c.engine()->beginStroke(sample(a.x(), a.y()));
    for (int i = 1; i <= 10; ++i)
        c.engine()->addSample(sample(a.x() + (b.x() - a.x()) * i / 10.0, a.y() + (b.y() - a.y()) * i / 10.0));
    c.engine()->endStroke();
}

// "Fotografia" do documento: ids, exposições e ponteiros das células de cada quadro, e as camadas.
struct Snapshot {
    QList<FrameId> ids;
    QList<int> holds;
    QList<QHash<LayerId, CelPtr>> cels;
    QList<Layer> layers;
    bool operator==(const Snapshot&) const = default;
};

Snapshot snap(const AnimationDocument& d)
{
    Snapshot s;
    for (int i = 0; i < d.frameCount(); ++i) {
        s.ids << d.frameAt(i).id();
        s.holds << d.frameAt(i).holdCount();
        s.cels << d.frameAt(i).cels();
    }
    for (int i = 0; i < d.layerCount(); ++i)
        s.layers << d.layerAt(i);
    return s;
}

QList<qulonglong> modelIds(const TimelineModel& m)
{
    QList<qulonglong> out;
    for (int r = 0; r < m.rowCount(); ++r)
        out << m.data(m.index(r), TimelineModel::FrameIdRole).toULongLong();
    return out;
}

QList<qulonglong> docIds(const AnimationDocument& d)
{
    QList<qulonglong> out;
    for (int i = 0; i < d.frameCount(); ++i)
        out << d.frameAt(i).id();
    return out;
}

// toda célula do documento pertence a uma camada que existe
bool cellsConsistent(const AnimationDocument& d)
{
    for (int i = 0; i < d.frameCount(); ++i)
        for (auto it = d.frameAt(i).cels().constBegin(); it != d.frameAt(i).cels().constEnd(); ++it)
            if (d.indexOfLayer(it.key()) < 0)
                return false;
    return true;
}

class FakeClock : public IClock {
public:
    qint64 now = 1'000'000'000;
    qint64 nowNs() const override { return now; }
};

struct Rig {
    QTemporaryDir dir;
    EditorController editor{canvas(), 6};
    TimelineController timeline{&editor, dir.filePath(QStringLiteral("timeline.ini"))};
    AnimationDocument* doc() const { return editor.document(); }
    LayerId layer(int index) const { return doc()->layerAt(index).id; }
    // um traço diferente em cada quadro, nas camadas 1 e 2 (de 4)
    void paintAll()
    {
        for (int f = 0; f < doc()->frameCount(); ++f) {
            editor.selectFrame(f);
            editor.selectLayer(layer(1));
            line(editor, QPointF(10 + f * 5, 20), QPointF(60 + f * 5, 30));
            editor.selectLayer(layer(2));
            line(editor, QPointF(20, 50 + f), QPointF(90, 40 + f));
        }
        editor.selectFrame(0);
    }
};
} // namespace

class TstFlipbook : public QObject {
    Q_OBJECT
private slots:
    // ------------------------------------------------------------------------------------------- documento
    void replaceFramesReachesExactlyTheTargetThroughFineSignals()
    {
        AnimationDocument doc(canvas(), 6);
        TimelineModel model(&doc);
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        QRandomGenerator rng(7);
        for (int round = 0; round < 60; ++round) {
            QList<AnimationFrame> target = doc.scene().frames;
            // embaralha, remove alguns, cria outros, muda exposições e células
            for (int k = 0; k < 4 && target.size() > 1; ++k)
                target.move(int(rng.bounded(target.size())), int(rng.bounded(target.size())));
            if (target.size() > 2 && rng.bounded(2))
                target.removeAt(int(rng.bounded(target.size())));
            if (rng.bounded(2)) {
                AnimationFrame fresh(doc.allocateFrameId());
                fresh.setHoldCount(1 + int(rng.bounded(4)));
                target.insert(int(rng.bounded(target.size() + 1)), fresh);
            }
            AnimationFrame& f = target[int(rng.bounded(target.size()))];
            f.setHoldCount(1 + int(rng.bounded(5)));
            f.setCel(doc.layerAt(0).id, CelContent::create(doc.allocateContentId(), {}));
            const FrameId current = target[int(rng.bounded(target.size()))].id();
            QVERIFY(doc.replaceFrames(target, current));
            QCOMPARE(doc.frameCount(), int(target.size()));
            for (int i = 0; i < target.size(); ++i) {
                QCOMPARE(doc.frameAt(i).id(), target[i].id());
                QCOMPARE(doc.frameAt(i).holdCount(), target[i].holdCount());
                QCOMPARE(doc.frameAt(i).cels(), target[i].cels());
            }
            QCOMPARE(doc.currentFrameId(), current);
            QCOMPARE(modelIds(model), docIds(doc)); // o modelo acompanhou só com inserir/remover/mover
            QCOMPARE(model.data(model.index(doc.frameCount() - 1), TimelineModel::StartTickRole).toInt(),
                     doc.totalHoldCount() - doc.frameAt(doc.frameCount() - 1).holdCount());
        }
        QCOMPARE(reset.count(), 0);
        const Snapshot before = snap(doc);
        QVERIFY(!doc.replaceFrames({}, kInvalidFrameId)); // vazio
        QList<AnimationFrame> dup{doc.frameAt(0), doc.frameAt(0)};
        QVERIFY(!doc.replaceFrames(dup, kInvalidFrameId)); // id repetido
        QCOMPARE(snap(doc), before);
    }

    // ------------------------------------------------------------------------------------------- seleção
    void selectionByClickShiftCtrlDragRangeAndAll()
    {
        Rig r;
        FrameSelection* s = r.timeline.selection();
        QCOMPARE(s->count(), 1); // nunca vazia: o quadro atual
        r.timeline.clickFrame(1);
        QCOMPARE(s->indexes(), QList<int>{1});
        QCOMPARE(r.doc()->currentIndex(), 1);
        r.timeline.clickFrame(4, 1); // Shift: intervalo
        QCOMPARE(s->indexes(), (QList<int>{1, 2, 3, 4}));
        QCOMPARE(r.doc()->currentIndex(), 4);
        r.timeline.clickFrame(2, 2); // Ctrl: tira o 2
        QCOMPARE(s->indexes(), (QList<int>{1, 3, 4}));
        r.timeline.clickFrame(0, 2); // Ctrl: põe o 0
        QCOMPARE(s->indexes(), (QList<int>{0, 1, 3, 4}));
        QCOMPARE(r.timeline.selectionLabel(), QStringLiteral("4 quadros"));
        // arrastar sobre a sequência: da âncora (onde começou) até onde o dedo está
        r.timeline.clickFrame(2);
        r.timeline.dragSelectTo(3);
        r.timeline.dragSelectTo(5);
        QCOMPARE(s->indexes(), (QList<int>{2, 3, 4, 5}));
        r.timeline.dragSelectTo(0); // voltou para trás da âncora
        QCOMPARE(s->indexes(), (QList<int>{0, 1, 2}));
        QCOMPARE(r.timeline.selectionLabel(), QStringLiteral("Quadros 1–3 (3)"));
        r.timeline.dragSelectTo(4); // e de novo para frente: a âncora continua onde o gesto começou
        QCOMPARE(s->indexes(), (QList<int>{2, 3, 4}));
        r.timeline.clickFrame(0, 1); // Shift + clique também parte da mesma âncora
        QCOMPARE(s->indexes(), (QList<int>{0, 1, 2}));
        r.timeline.clickFrame(5, 1);
        QCOMPARE(s->indexes(), (QList<int>{2, 3, 4, 5}));
        r.timeline.selectRange(5, 3);
        QCOMPARE(s->indexes(), (QList<int>{3, 4, 5}));
        r.timeline.selectAll();
        QCOMPARE(s->count(), 6);
        // Shift + setas
        r.timeline.clickFrame(2);
        r.timeline.extendSelection(1);
        r.timeline.extendSelection(1);
        QCOMPARE(s->indexes(), (QList<int>{2, 3, 4}));
        // o quadro atual mudou por fora (botão ▶ / reprodução): a seleção acompanha
        r.editor.selectFrame(0);
        QCOMPARE(s->indexes(), QList<int>{0});
        QVERIFY(r.timeline.isSelected(0));
        QVERIFY(!r.timeline.isSelected(9));
        // o modelo mostra o destaque
        QVERIFY(r.editor.timeline()->data(r.editor.timeline()->index(0), TimelineModel::SelectedRole).toBool());
        QVERIFY(!r.editor.timeline()->data(r.editor.timeline()->index(1), TimelineModel::SelectedRole).toBool());
    }

    // ------------------------------------------------------------------------------------------- operações em lote
    void everyBatchOperationIsOneStepAndUndoRestoresAllLayersExactly()
    {
        Rig r;
        r.paintAll();
        UndoStack* u = r.editor.undoStack();
        const auto check = [&](const char* what, const std::function<void()>& op) {
            const Snapshot before = snap(*r.doc());
            const int steps = u->index();
            op();
            QVERIFY2(u->index() == steps + 1, what); // UM passo, por maior que seja o lote
            QVERIFY2(cellsConsistent(*r.doc()), what);
            const Snapshot after = snap(*r.doc());
            QVERIFY2(!(after == before), what);
            r.editor.undo();
            QVERIFY2(snap(*r.doc()) == before, what); // desfazer = exatamente o antes, em todas as camadas
            r.editor.redo();
            QVERIFY2(snap(*r.doc()) == after, what);
            r.editor.undo();
        };
        r.timeline.selectRange(1, 3);
        check("duplicar", [&] { r.timeline.duplicateSelection(); });
        check("excluir", [&] { r.timeline.deleteSelection(); });
        check("recortar", [&] { r.timeline.cutSelection(); });
        r.timeline.copySelection();
        check("colar", [&] { r.timeline.paste(); });
        check("mover", [&] { r.timeline.moveSelectionTo(6); });
        check("exposição", [&] { r.timeline.setSelectionHold(3); });
        check("espelhar", [&] { r.timeline.mirrorSelection(true); });
        check("limpar", [&] { r.timeline.clearSelection(); });
        check("novo quadro", [&] { r.timeline.addFrame(); });
    }

    void duplicateCopyCutPasteKeepLayersAligned()
    {
        Rig r;
        r.paintAll();
        const LayerId l1 = r.layer(1), l2 = r.layer(2);
        const CelPtr a1 = r.doc()->frameAt(1).cel(l1), a2 = r.doc()->frameAt(1).cel(l2);
        const CelPtr b1 = r.doc()->frameAt(2).cel(l1);
        r.timeline.selectRange(1, 2);
        r.timeline.duplicateSelection(); // 0 1 2 1' 2' 3 4 5
        QCOMPARE(r.doc()->frameCount(), 8);
        QCOMPARE(r.doc()->frameAt(3).cel(l1), a1); // a cópia aponta para o MESMO desenho (nada copiado)
        QCOMPARE(r.doc()->frameAt(3).cel(l2), a2); // nas duas camadas
        QCOMPARE(r.doc()->frameAt(4).cel(l1), b1);
        QVERIFY(r.doc()->frameAt(3).id() != r.doc()->frameAt(1).id());
        QCOMPARE(r.timeline.selection()->indexes(), (QList<int>{3, 4})); // as cópias ficam selecionadas
        QCOMPARE(r.doc()->currentIndex(), 3);

        r.timeline.copySelection();
        QCOMPARE(r.timeline.clipboardCount(), 2);
        r.timeline.clickFrame(7);
        r.timeline.paste();
        r.timeline.paste(); // colar duas vezes: ids diferentes
        QCOMPARE(r.doc()->frameCount(), 12);
        QSet<FrameId> ids;
        for (int i = 0; i < r.doc()->frameCount(); ++i)
            ids.insert(r.doc()->frameAt(i).id());
        QCOMPARE(ids.size(), 12);
        QCOMPARE(r.doc()->frameAt(10).cel(l2), a2);

        // recortar e colar em outro lugar = mover com a área de transferência
        r.timeline.selectRange(0, 0);
        r.timeline.cutSelection();
        QCOMPARE(r.doc()->frameCount(), 11);
        QCOMPARE(r.editor.undoStack()->undoText(), QStringLiteral("Recortar quadro"));
        r.timeline.clickFrame(10);
        r.timeline.paste();
        QCOMPARE(r.doc()->frameCount(), 12);

        // colar depois de excluir a camada de onde o desenho veio: a célula órfã não entra
        r.timeline.selectRange(0, 1);
        r.timeline.copySelection();
        r.editor.deleteLayer(l2);
        r.timeline.paste();
        QVERIFY(cellsConsistent(*r.doc()));

        // excluir tudo deixa um quadro vazio (nunca fica sem página)
        r.timeline.selectAll();
        r.timeline.deleteSelection();
        QCOMPARE(r.doc()->frameCount(), 1);
        QVERIFY(r.doc()->frameAt(0).isEmpty());
        r.editor.undo();
        QVERIFY(r.doc()->frameCount() > 1);
    }

    void moveAndReorderNonContiguousSelections()
    {
        Rig r;
        const QList<qulonglong> ids = docIds(*r.doc());
        r.timeline.clickFrame(1);
        r.timeline.clickFrame(3, 2); // seleção: 1 e 3
        r.timeline.moveSelectionTo(6); // para o fim
        QCOMPARE(docIds(*r.doc()), (QList<qulonglong>{ids[0], ids[2], ids[4], ids[5], ids[1], ids[3]}));
        QCOMPARE(r.timeline.selection()->indexes(), (QList<int>{4, 5})); // continuam selecionados, agora juntos
        r.timeline.moveSelectionBy(-1);
        QCOMPARE(docIds(*r.doc()), (QList<qulonglong>{ids[0], ids[2], ids[4], ids[1], ids[3], ids[5]}));
        r.timeline.moveSelectionTo(0);
        QCOMPARE(docIds(*r.doc()), (QList<qulonglong>{ids[1], ids[3], ids[0], ids[2], ids[4], ids[5]}));
        r.timeline.moveSelectionBy(-1); // já está no começo: nada muda, nada entra no histórico
        const int steps = r.editor.undoStack()->count();
        r.timeline.moveSelectionTo(0);
        QCOMPARE(r.editor.undoStack()->count(), steps);
        r.editor.undo();
        r.editor.undo();
        r.editor.undo();
        QCOMPARE(docIds(*r.doc()), ids);
    }

    void exposureDurationsTicksAndOneStepDrag()
    {
        Rig r;
        TimelineModel* m = r.editor.timeline();
        r.timeline.selectRange(1, 2);
        r.timeline.setSelectionHold(3);
        QCOMPARE(r.doc()->frameAt(1).holdCount(), 3);
        QCOMPARE(r.doc()->frameAt(2).holdCount(), 3);
        QCOMPARE(r.doc()->totalHoldCount(), 10);
        QCOMPARE(m->data(m->index(3), TimelineModel::StartTickRole).toInt(), 7);
        // o timecode do Stage conta ticks: com o quadro 2 e 3 durando 3 ticks, o quadro 4 começa no tick 7
        StageController stage(&r.editor, r.dir.filePath(QStringLiteral("stage.ini")));
        r.editor.selectFrame(3);
        QCOMPARE(stage.timecode(), QStringLiteral("00:00:00:07"));
        r.timeline.selectRange(1, 1);
        r.timeline.setSelectionHold(4); // mudar uma exposição ANTES do quadro atual atualiza o timecode
        r.editor.selectFrame(3);
        QCOMPARE(stage.timecode(), QStringLiteral("00:00:00:08"));
        r.editor.undo();
        r.timeline.selectRange(1, 2);
        r.timeline.changeSelectionHold(-5); // não passa de 1
        QCOMPARE(r.doc()->frameAt(1).holdCount(), 1);
        // arrastar a borda: vários passos viram um
        const int steps = r.editor.undoStack()->count();
        for (int h = 2; h <= 6; ++h)
            r.timeline.dragHold(0, h);
        r.timeline.endHoldDrag();
        QCOMPARE(r.editor.undoStack()->count(), steps + 1);
        QCOMPARE(r.doc()->frameAt(0).holdCount(), 6);
        r.editor.undo();
        QCOMPARE(r.doc()->frameAt(0).holdCount(), 1);
        // régua: x <-> quadro com exposições diferentes
        r.timeline.setCellWidth(10);
        r.timeline.selectRange(0, 0);
        r.timeline.setSelectionHold(4); // quadro 0 = ticks 0..3
        QCOMPARE(r.timeline.frameX(1), 40.0);
        QCOMPARE(r.timeline.frameAtX(39.9), 0);
        QCOMPARE(r.timeline.frameAtX(40.0), 1);
        QCOMPARE(r.timeline.frameAtX(1e9), r.doc()->frameCount() - 1);
        QCOMPARE(r.timeline.frameAtX(-5), 0);
        QCOMPARE(r.timeline.gapAtX(15), 0);
        QCOMPARE(r.timeline.gapAtX(25), 1);
        QCOMPARE(r.timeline.contentWidth(), 10.0 * r.doc()->totalHoldCount());
        r.timeline.fitAll(450);
        QCOMPARE(r.timeline.cellWidth(), 450.0 / r.doc()->totalHoldCount());
        r.timeline.zoomBy(1000);
        QCOMPARE(r.timeline.cellWidth(), TimelineController::kMaxCellWidth);
        QCOMPARE(r.timeline.centeredContentX(0, 2000), 0.0); // limitado ao começo
        QVERIFY(r.timeline.centeredContentX(r.doc()->frameCount() - 1, 300) <= r.timeline.contentWidth() - 300 + 1e-9);
    }

    // ------------------------------------------------------------------------------------------- espelhar e limpar
    void mirrorTouchesOnlyTheChosenUnlockedLayersAndKeepsSharing()
    {
        Rig r;
        r.paintAll();
        const LayerId l1 = r.layer(1), l2 = r.layer(2);
        // quadro 2 expõe o mesmo desenho do 1 na camada 1
        r.timeline.selectRange(1, 1);
        r.timeline.copySelection();
        r.timeline.paste(); // quadro 2 = cópia do 1
        const CelPtr shared = r.doc()->frameAt(1).cel(l1);
        QCOMPARE(r.doc()->frameAt(2).cel(l1), shared);
        const CelPtr other = r.doc()->frameAt(1).cel(l2);
        r.editor.selectLayer(l1);
        r.timeline.selectRange(1, 2);
        r.timeline.mirrorSelection(true);
        const CelPtr m1 = r.doc()->frameAt(1).cel(l1);
        QVERIFY(m1 != shared);
        QCOMPARE(r.doc()->frameAt(2).cel(l1), m1);          // espelhado uma vez, continua compartilhado
        QCOMPARE(r.doc()->frameAt(1).cel(l2), other);        // a outra camada não mudou
        // pontos espelhados em torno do centro do Stage (largura 120)
        const StrokePoint p0 = shared->strokes().first().points.first();
        const StrokePoint q0 = m1->strokes().first().points.first();
        QCOMPARE(q0.x, 120.f - p0.x);
        QCOMPARE(q0.y, p0.y);
        r.timeline.mirrorSelection(true); // espelhar de novo volta ao lugar
        const StrokePoint back = r.doc()->frameAt(1).cel(l1)->strokes().first().points.first();
        QVERIFY(std::abs(back.x - p0.x) < 1e-3f);
        // o desenho espelhado da camada é o desenho original espelhado (a menos da borda suavizada)
        r.editor.undo();
        const QImage before = r.editor.renderer()->layerThumbnail(r.doc()->frameAt(1).id(), l1, 120);
        r.editor.undo();
        const QImage original = r.editor.renderer()->layerThumbnail(r.doc()->frameAt(1).id(), l1, 120);
        const QImage flipped = original.mirrored(true, false);
        const int paper = QColor(original.pixel(0, 0)).lightness();
        int differ = 0, inked = 0;
        for (int y = 0; y < before.height(); ++y)
            for (int x = 0; x < before.width(); ++x) {
                const int a = paper - QColor(before.pixel(x, y)).lightness(), b = paper - QColor(flipped.pixel(x, y)).lightness();
                inked += a > 8 || b > 8;
                differ += std::abs(a - b) > 64;
            }
        QVERIFY2(differ * 50 < inked, qPrintable(QStringLiteral("%1 de %2").arg(differ).arg(inked)));
        // vertical
        r.timeline.mirrorSelection(false);
        QCOMPARE(r.doc()->frameAt(1).cel(l1)->strokes().first().points.first().y, 80.f - p0.y);
        // camada bloqueada: recusa com aviso, nada muda
        r.editor.setLayerLocked(l1, true);
        const Snapshot locked = snap(*r.doc());
        const int steps = r.editor.undoStack()->count();
        r.timeline.mirrorSelection(true);
        QCOMPARE(snap(*r.doc()), locked);
        QCOMPARE(r.editor.undoStack()->count(), steps);
        QVERIFY(r.timeline.status().contains(QStringLiteral("bloqueada")));
        // todas as camadas: as desbloqueadas mudam, a bloqueada não
        r.timeline.setContentScope(QStringLiteral("all"));
        r.timeline.mirrorSelection(true);
        QCOMPARE(r.doc()->frameAt(1).cel(l1), locked.cels[1].value(l1));
        QVERIFY(r.doc()->frameAt(1).cel(l2) != locked.cels[1].value(l2));
        // limpar: idem
        r.timeline.clearSelection();
        QVERIFY(!r.doc()->frameAt(1).cel(l2));
        QCOMPARE(r.doc()->frameAt(1).cel(l1), locked.cels[1].value(l1));
    }

    void mirroredPixelPatchesAreExact()
    {
        AnimationDocument doc(canvas(), 1);
        QImage img(7, 5, QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < 5; ++y)
            for (int x = 0; x < 7; ++x)
                img.setPixel(x, y, qPremultiply(qRgba(x * 30, y * 50, 99, 255 - x * 10)));
        Stroke s;
        s.id = 1;
        s.brush.tool = ToolType::Fill;
        s.brush.engine = BrushEngine::Dab;
        s.patch = StrokeRenderer::makePatch(img, QPoint(10, 20), QRect(10, 20, 7, 5));
        const CelPtr cel = CelContent::create(1, {s});
        const QRect stage(0, 0, 120, 80);
        const CelPtr h = cel->mirrored(2, Qt::Horizontal, stage, {});
        const CelPtr v = cel->mirrored(3, Qt::Vertical, stage, {});
        QCOMPARE(h->strokes().first().patch.origin, QPoint(120 - 17, 20));
        QCOMPARE(v->strokes().first().patch.origin, QPoint(10, 80 - 25));
        QCOMPARE(StrokeRenderer::patchImage(h->strokes().first().patch), img.mirrored(true, false));
        QCOMPARE(StrokeRenderer::patchImage(v->strokes().first().patch), img.mirrored(false, true));
        QCOMPARE(h->mirrored(4, Qt::Horizontal, stage, {})->strokes().first().patch, s.patch); // ida e volta exata
    }

    // ------------------------------------------------------------------------------------------- camadas
    void duplicateLayerSharesUntilEditedAndKeepsTheOriginalIntact()
    {
        Rig r;
        r.paintAll();
        const LayerId src = r.layer(1);
        const int layers = r.doc()->layerCount();
        r.timeline.duplicateLayer(src);
        QCOMPARE(r.doc()->layerCount(), layers + 1);
        const LayerId copy = r.doc()->layerAt(2).id; // logo acima
        QCOMPARE(r.doc()->currentLayerId(), copy);
        QVERIFY(r.doc()->layerAt(2).name.contains(QStringLiteral("cópia")));
        for (int f = 0; f < r.doc()->frameCount(); ++f)
            QCOMPARE(r.doc()->frameAt(f).cel(copy), r.doc()->frameAt(f).cel(src));
        const CelPtr original = r.doc()->frameAt(0).cel(src);
        line(r.editor, QPointF(5, 5), QPointF(30, 5)); // desenhar na cópia
        QVERIFY(r.doc()->frameAt(0).cel(copy) != original);
        QCOMPARE(r.doc()->frameAt(0).cel(src), original); // a original não mudou
        r.editor.undo();
        r.editor.undo();
        QCOMPARE(r.doc()->layerCount(), layers);
    }

    void mergeDownKeepsTheLookAndIsOneStep()
    {
        Rig r;
        r.paintAll();
        const auto frames = [&] {
            QList<QImage> out;
            for (int f = 0; f < r.doc()->frameCount(); ++f)
                out << r.editor.renderer()->composeFrame(r.doc()->frameAt(f).id());
            return out;
        };
        // 1) caso simples: traços normais, opacidade 100% -> junta as listas (continua editável, imagem idêntica)
        const QList<QImage> look = frames();
        const Snapshot before = snap(*r.doc());
        const LayerId lower = r.layer(1), upper = r.layer(2);
        const qsizetype n1 = r.doc()->frameAt(0).cel(lower)->strokeCount(), n2 = r.doc()->frameAt(0).cel(upper)->strokeCount();
        const int steps = r.editor.undoStack()->count();
        QVERIFY(r.timeline.mergeLayerDown(upper));
        QCOMPARE(r.editor.undoStack()->count(), steps + 1);
        QCOMPARE(r.doc()->indexOfLayer(upper), -1);
        QCOMPARE(r.doc()->frameAt(0).cel(lower)->strokeCount(), n1 + n2);
        QCOMPARE(frames(), look);
        r.editor.undo();
        QCOMPARE(snap(*r.doc()), before);

        // 1b) a camada de cima tem BORRACHA: juntar as listas apagaria a de baixo; tem de compor como imagem
        r.editor.selectLayer(upper);
        r.editor.setEraser(true);
        line(r.editor, QPointF(10, 25), QPointF(110, 25), 14); // passa por cima do desenho da camada de baixo
        r.editor.setEraser(false);
        const QList<QImage> lookErased = frames();
        QVERIFY(r.timeline.mergeLayerDown(upper));
        QCOMPARE(frames(), lookErased); // a borracha da camada de cima só apagava a camada de cima
        r.editor.undo();
        r.editor.undo();
        QCOMPARE(snap(*r.doc()), before);

        // 2) com opacidade e mesclagem: vira pixels prontos, com a mesma aparência (a menos de arredondamento)
        r.editor.setLayerOpacity(upper, 0.5);
        r.timeline.setLayerBlend(upper, QStringLiteral("multiply"));
        r.editor.setLayerOpacity(lower, 0.8);
        const QList<QImage> look2 = frames();
        QVERIFY(r.timeline.mergeLayerDown(upper));
        QCOMPARE(r.doc()->layerById(lower)->opacity, 1.0); // a opacidade foi aplicada aos pixels
        const QList<QImage> merged = frames();
        int worst = 0;
        for (int f = 0; f < merged.size(); ++f)
            for (int y = 0; y < merged[f].height(); ++y)
                for (int x = 0; x < merged[f].width(); ++x) {
                    const QRgb a = merged[f].pixel(x, y), b = look2[f].pixel(x, y);
                    worst = std::max({worst, std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b))});
                }
        qInfo() << "combinar com opacidade/mesclagem: maior diferença por canal =" << worst;
        QVERIFY2(worst <= 3, qPrintable(QString::number(worst)));
        r.editor.undo();
        QCOMPARE(r.doc()->layerCount(), 4);
        // recusas: camada de baixo, bloqueada, oculta
        QVERIFY(!r.timeline.mergeLayerDown(r.layer(0)));
        r.editor.setLayerLocked(lower, true);
        QVERIFY(!r.timeline.mergeLayerDown(upper));
        r.editor.setLayerLocked(lower, false);
        r.editor.setLayerVisible(upper, false);
        QVERIFY(!r.timeline.mergeLayerDown(upper));
        QVERIFY(r.timeline.status().contains(QStringLiteral("Mostre")));
    }

    void blendModesChangeTheCompositeEverywhereAndAreUndoable()
    {
        Rig r;
        r.paintAll();
        const LayerId upper = r.layer(2);
        const FrameId f0 = r.doc()->frameAt(0).id();
        // fundo colorido na camada 0 para a mesclagem ter o que misturar
        r.editor.selectLayer(r.layer(0));
        r.editor.setBrushColor(QColor(250, 200, 40));
        line(r.editor, QPointF(0, 45), QPointF(120, 45), 40);
        r.editor.selectLayer(upper);
        r.editor.setBrushColor(QColor(40, 90, 250));
        line(r.editor, QPointF(0, 45), QPointF(120, 45), 10);
        const QImage normal = r.editor.renderer()->composeFrame(f0);
        r.timeline.setLayerBlend(upper, QStringLiteral("multiply"));
        QCOMPARE(r.timeline.currentLayerBlend(), QStringLiteral("multiply"));
        QCOMPARE(r.editor.undoStack()->undoText(), QStringLiteral("Modo de mesclagem"));
        const QImage multiply = r.editor.renderer()->composeFrame(f0);
        QVERIFY(multiply.pixelColor(60, 45) != normal.pixelColor(60, 45));
        QVERIFY(multiply.pixelColor(60, 45).lightness() < normal.pixelColor(60, 45).lightness()); // multiplicar escurece
        QCOMPARE(r.editor.renderer()->sampleColor(QPointF(60.5, 45.5)), multiply.pixelColor(60, 45)); // conta-gotas igual
        // exportação = composição
        OfflineRenderer offline(r.doc()->settings(), r.doc()->scene());
        QCOMPARE(offline.render(0, true).pixelColor(60, 45), multiply.pixelColor(60, 45));
        // a miniatura do quadro também muda
        r.timeline.setLayerBlend(upper, QStringLiteral("screen"));
        QVERIFY(r.editor.renderer()->composeFrame(f0).pixelColor(60, 45).lightness() > normal.pixelColor(60, 45).lightness());
        r.timeline.setLayerBlend(upper, QStringLiteral("inexistente")); // ignorado
        QCOMPARE(r.timeline.currentLayerBlend(), QStringLiteral("screen"));
        r.editor.undo();
        r.editor.undo();
        QCOMPARE(r.editor.renderer()->composeFrame(f0), normal);
        QCOMPARE(r.timeline.blendModes().size(), r.timeline.blendLabels().size());
    }

    // ------------------------------------------------------------------------------------------- onion skin
    void onionSkinShowsNGhostsTintedAndNeverEntersTheFrame()
    {
        AnimationDocument doc(canvas(), 7, LayerPreset::Single);
        DrawingEngine engine(&doc);
        FrameRenderer renderer(&engine);
        const LayerId layer = doc.layerAt(0).id;
        // cada quadro tem um traço numa altura diferente: o fantasma de cada um fica numa linha própria
        for (int f = 0; f < 7; ++f) {
            Stroke s;
            s.id = doc.allocateStrokeId();
            s.brush.width = 4;
            s.brush.color = Qt::black;
            s.points = {StrokePoint{10, float(8 + f * 10)}, StrokePoint{110, float(8 + f * 10)}};
            doc.setCel(doc.frameAt(f).id(), layer, CelContent::create(doc.allocateContentId(), {s}));
        }
        doc.setCurrentIndex(3);
        const auto paint = [&](const CompositeOptions& o) {
            QImage img(120, 80, QImage::Format_ARGB32_Premultiplied);
            QPainter p(&img);
            renderer.paintStage(p, o, QRectF(0, 0, 120, 80));
            return img;
        };
        // "tinta" numa linha = quanto o pixel escureceu em relação ao papel
        const auto alphaRow = [](const QImage& img, int f) {
            return QColor(img.pixel(2, 2)).lightness() - QColor(img.pixel(60, 8 + f * 10)).lightness();
        };
        CompositeOptions o;
        o.onionSkin = true;
        o.onionBefore = 2;
        o.onionAfter = 1;
        o.previousOpacity = o.nextOpacity = 0.6;
        const QImage img = paint(o);
        QVERIFY(alphaRow(img, 3) > 200);                       // o quadro atual, cheio
        QVERIFY(alphaRow(img, 2) > 20);                        // 1 anterior
        QVERIFY(alphaRow(img, 1) > 5);                         // 2 anteriores
        QVERIFY(alphaRow(img, 1) < alphaRow(img, 2));          // o mais distante é mais fraco
        QVERIFY(alphaRow(img, 4) > 20);                        // 1 seguinte
        QCOMPARE(alphaRow(img, 0), 0);                         // além do pedido: nada
        QCOMPARE(alphaRow(img, 5), 0);
        // coloração: anterior avermelhado, seguinte azulado
        o.onionTint = true;
        const QImage tinted = paint(o);
        const QColor prev = tinted.pixelColor(60, 28), next = tinted.pixelColor(60, 48);
        QVERIFY2(prev.red() > prev.blue() + 20, qPrintable(prev.name()));
        QVERIFY2(next.blue() > next.red() + 20, qPrintable(next.name()));
        // desligado ou 0 quadros: nada além do atual
        o.onionBefore = 0;
        o.onionAfter = 0;
        QCOMPARE(alphaRow(paint(o), 2), 0);
        // a composição "limpa" (exportação, miniaturas) nunca tem fantasmas
        const QImage clean = renderer.composeFrame(doc.currentFrameId());
        QCOMPARE(alphaRow(clean, 2), 0);
    }

    void onionSettingsAreViewPreferences()
    {
        QTemporaryDir dir;
        const QString ini = dir.filePath(QStringLiteral("t.ini"));
        EditorController editor(canvas(), 3);
        {
            TimelineController t(&editor, ini);
            t.setOnionBefore(3);
            t.setOnionAfter(0);
            t.setOnionTint(true);
            t.setOnionBefore(99); // limitado
            QCOMPARE(t.onionBefore(), kMaxOnionFrames);
            t.setCellWidth(33);
        }
        TimelineController again(&editor, ini);
        QCOMPARE(again.onionBefore(), kMaxOnionFrames);
        QCOMPARE(again.onionAfter(), 0);
        QVERIFY(again.onionTint());
        QCOMPARE(again.cellWidth(), 33.0);
        QVERIFY(editor.undoStack()->count() == 0); // não é edição do projeto
        QVERIFY(!editor.isModified());
    }

    // A lista da timeline reconhece o modelo pelo endereço. Ao trocar de projeto, o antigo precisa existir até a tela receber o novo:
    // se morresse antes, o novo poderia nascer no mesmo endereço, e a tela continuaria com os quadros do projeto anterior.
    void theOldFrameModelOutlivesTheProjectSwitch()
    {
        Rig r;
        for (int round = 0; round < 3; ++round) {
            const QPointer<QAbstractItemModel> old = r.timeline.ticks();
            QVERIFY(old);
            bool told = false, alive = false, another = false;
            const QMetaObject::Connection c = connect(&r.timeline, &TimelineController::sessionModelsChanged, this, [&] {
                told = true;
                alive = !old.isNull();
                another = r.timeline.ticks() != old.data();
            });
            QVERIFY(r.editor.newProject());
            disconnect(c);
            QVERIFY(told);
            QVERIFY(alive);
            QVERIFY(another);
            QVERIFY(old.isNull()); // e não fica esquecido na memória
            QCOMPARE(r.timeline.ticks()->rowCount(), 3);
        }
    }

    // ------------------------------------------------------------------------------------------- reprodução
    void playbackModesRespectExposures_data()
    {
        QTest::addColumn<int>("mode");
        QTest::addColumn<QList<int>>("expected"); // quadro em cada tick, 0..N
        // exposições: 1, 2, 1, 3  (total 7 ticks)
        QTest::newRow("one shot") << int(PlaybackMode::OneShot) << QList<int>{0, 1, 1, 2, 3, 3, 3, 3, 3, 3};
        QTest::newRow("loop") << int(PlaybackMode::Loop) << QList<int>{0, 1, 1, 2, 3, 3, 3, 0, 1, 1, 2};
        // ping pong: 0 1 1 2 3 3 3 | 2 1 1 | 0 1 1 ...  (pontas não repetem)
        QTest::newRow("ping pong") << int(PlaybackMode::PingPong) << QList<int>{0, 1, 1, 2, 3, 3, 3, 2, 1, 1, 0, 1, 1, 2};
    }

    void playbackModesRespectExposures()
    {
        QFETCH(int, mode);
        QFETCH(QList<int>, expected);
        AnimationDocument doc(canvas(), 4, LayerPreset::Single);
        const QList<int> holds{1, 2, 1, 3};
        for (int i = 0; i < 4; ++i)
            doc.setFrameHold(i, holds[i]);
        doc.setPlaybackMode(PlaybackMode(mode));
        auto clock = std::make_shared<FakeClock>();
        PlaybackController playback(&doc, clock);
        for (int t = 0; t < expected.size(); ++t)
            QCOMPARE(playback.frameIndexAtTick(t), expected[t]);
        // tocando de verdade (relógio falso a 12 fps)
        doc.setFramesPerSecond(12);
        doc.setCurrentIndex(0);
        playback.play();
        QList<int> seen;
        for (int t = 0; t < expected.size(); ++t) {
            playback.advanceTo(clock->now + qint64(t) * 1'000'000'000LL / 12 + 1000);
            seen << doc.currentIndex();
        }
        if (PlaybackMode(mode) == PlaybackMode::OneShot)
            QVERIFY(!playback.isPlaying()); // parou no fim
        else
            QVERIFY(playback.isPlaying());
        QCOMPARE(seen.mid(0, 7), expected.mid(0, 7));
        QCOMPARE(seen.last(), expected.last());
    }

    void playbackModeIsSavedInTheProjectV3()
    {
        Rig r;
        QSignalSpy changed(&r.timeline, &TimelineController::playbackModeChanged);
        r.timeline.setPlaybackMode(QStringLiteral("pingpong"));
        QCOMPARE(r.timeline.playbackMode(), QStringLiteral("pingpong"));
        QCOMPARE(changed.count(), 1);
        QVERIFY(r.editor.playback()->loop()); // compatibilidade: ping pong também "repete"
        QVERIFY(r.editor.isModified());       // é do projeto (como o FPS), mas não entra no histórico
        QCOMPARE(r.editor.undoStack()->count(), 0);
        r.timeline.setPlaybackMode(QStringLiteral("errado"));
        QCOMPARE(r.timeline.playbackMode(), QStringLiteral("pingpong"));
        r.timeline.setLayerBlend(r.layer(2), QStringLiteral("overlay"));
        r.timeline.selectRange(1, 1);
        r.timeline.setSelectionHold(5);
        const QString path = r.dir.filePath(QStringLiteral("p.flippad.json"));
        QVERIFY(r.editor.saveProject(path));
        const QByteArray json = container::jsonOfFile(path); // o JSON que vai dentro do recipiente v6
        QVERIFY(json.contains("\"version\":6"));
        QVERIFY(json.contains("\"playbackMode\":\"pingpong\""));
        QVERIFY(json.contains("\"blend\":\"overlay\""));
        const LoadResult back = ProjectSerializer::load(path);
        QVERIFY2(back.ok(), qPrintable(back.error));
        QCOMPARE(back.document->playbackMode(), PlaybackMode::PingPong);
        QCOMPARE(back.document->layerAt(2).blend, LayerBlend::Overlay);
        QCOMPARE(back.document->frameAt(1).holdCount(), 5);
        // um v2 com esses campos (editado à mão) não os usa: antes do v3 eles não existiam
        QJsonObject root = QJsonDocument::fromJson(json).object();
        root["version"] = 2;
        const LoadResult v2 = ProjectSerializer::fromJson(QJsonDocument(root));
        QVERIFY(v2.ok());
        QCOMPARE(v2.document->layerAt(2).blend, LayerBlend::Normal);
        QCOMPARE(v2.document->playbackMode(), PlaybackMode::Loop);
        // valores desconhecidos num v3/v4: recusado com mensagem
        root["version"] = 3;
        QJsonObject settings = root["settings"].toObject();
        settings["playbackMode"] = QStringLiteral("aleatorio");
        root["settings"] = settings;
        const LoadResult bad = ProjectSerializer::fromJson(QJsonDocument(root));
        QVERIFY(!bad.ok());
        QVERIFY(bad.error.contains(QStringLiteral("aleatorio")));
    }

    // ------------------------------------------------------------------------------------------- projetos grandes
    void largeDocumentsStayFast()
    {
        EditorController editor(canvas(), 1);
        QTemporaryDir dir;
        TimelineController t(&editor, dir.filePath(QStringLiteral("t.ini")));
        AnimationDocument* d = editor.document();
        // 1200 quadros x 4 camadas, com conteúdo compartilhado (como depois de muitas duplicações)
        const CelPtr cel = CelContent::create(d->allocateContentId(), {});
        QList<AnimationFrame> frames;
        for (int i = 0; i < 1200; ++i) {
            AnimationFrame f(d->allocateFrameId());
            for (int l = 0; l < d->layerCount(); ++l)
                f.setCel(d->layerAt(l).id, cel);
            frames << f;
        }
        QVERIFY(d->replaceFrames(frames, frames.first().id()));
        QElapsedTimer timer;
        timer.start();
        t.selectAll();
        t.duplicateSelection();
        const qint64 dup = timer.restart();
        editor.undo();
        const qint64 undo = timer.restart();
        t.selectRange(100, 400);
        t.moveSelectionTo(1100);
        const qint64 move = timer.restart();
        qInfo() << "1200 quadros x 4 camadas: duplicar tudo" << dup << "ms, desfazer" << undo << "ms, mover 301 quadros" << move << "ms";
        QCOMPARE(d->frameCount(), 1200);
        QVERIFY2(dup < 3000 && undo < 3000 && move < 3000, "operações em lote lentas demais");
    }
};

QTEST_MAIN(TstFlipbook)
#include "tst_flipbook.moc"
