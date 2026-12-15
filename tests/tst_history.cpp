#include <memory>
#include <utility>
#include <QtTest>

#include "history/Commands.h"
#include "history/UndoStack.h"

using namespace flippad;

namespace {

AnimationSettings smallSettings()
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 100;
    return s;
}

Stroke makeStroke(AnimationDocument& doc, float x)
{
    Stroke s;
    s.id = doc.allocateStrokeId();
    s.points = {StrokePoint{x, 1.f}, StrokePoint{x + 5.f, 6.f}, StrokePoint{x + 9.f, 2.f}};
    return s;
}

// Conteúdo novo = base + um traço (cópia ao editar), como faz o motor de desenho.
CelPtr withStroke(AnimationDocument& doc, const CelPtr& base, float x)
{
    return base ? base->withStroke(doc.allocateContentId(), makeStroke(doc, x))
                : CelContent::create(doc.allocateContentId(), {makeStroke(doc, x)});
}

void draw(UndoStack& stack, AnimationDocument& doc, float x)
{
    const FrameId f = doc.currentFrameId();
    const LayerId l = doc.currentLayerId();
    const CelPtr before = doc.cel(f, l);
    stack.push(std::make_unique<SetCelCommand>(&doc, f, l, before, withStroke(doc, before, x), QStringLiteral("Traço")));
}

Layer freshLayer(AnimationDocument& doc, const QString& name = QStringLiteral("Nova"))
{
    Layer l;
    l.id = doc.allocateLayerId();
    l.name = name;
    return l;
}

// Estrutura completa do documento: camadas (com todas as propriedades), quadros e o
// conteúdo (por id) de cada célula. NÃO inclui a seleção, que não faz parte do histórico.
QString structure(const AnimationDocument& d)
{
    QStringList layers;
    for (int i = 0; i < d.layerCount(); ++i) {
        const Layer& l = d.layerAt(i);
        layers << QStringLiteral("%1:%2:%3:%4:%5:%6")
                      .arg(l.id).arg(l.name).arg(l.visible).arg(l.opacity, 0, 'f', 3).arg(l.locked)
                      .arg(int(l.kind));
    }
    QStringList frames;
    for (int i = 0; i < d.frameCount(); ++i) {
        const AnimationFrame& f = d.frameAt(i);
        QStringList cels;
        for (int li = 0; li < d.layerCount(); ++li) {
            if (const CelPtr c = f.cel(d.layerAt(li).id))
                cels << QStringLiteral("%1=%2").arg(d.layerAt(li).id).arg(c->id());
        }
        frames << QStringLiteral("%1/%2[%3]").arg(f.id()).arg(f.holdCount()).arg(cels.join(','));
    }
    return layers.join('|') + QStringLiteral(" || ") + frames.join('|');
}

void verifyInvariants(const AnimationDocument& d)
{
    QVERIFY(d.frameCount() >= 1);
    QVERIFY(d.layerCount() >= 1);
    QVERIFY(d.currentIndex() >= 0 && d.currentIndex() < d.frameCount());
    QVERIFY(d.currentLayerIndex() >= 0 && d.currentLayerIndex() < d.layerCount());
    QSet<FrameId> frameIds;
    QSet<LayerId> layerIds;
    for (int i = 0; i < d.layerCount(); ++i) {
        QVERIFY(!layerIds.contains(d.layerAt(i).id));
        layerIds.insert(d.layerAt(i).id);
    }
    for (int i = 0; i < d.frameCount(); ++i) {
        QVERIFY(!frameIds.contains(d.frameAt(i).id()));
        frameIds.insert(d.frameAt(i).id());
        for (auto it = d.frameAt(i).cels().constBegin(); it != d.frameAt(i).cels().constEnd(); ++it)
            QVERIFY(layerIds.contains(it.key())); // nenhuma célula órfã
    }
}

} // namespace

class TstHistory : public QObject {
    Q_OBJECT
private slots:
    // ----------------------------------------------------------------- células
    void drawUndoRedo()
    {
        AnimationDocument doc(smallSettings(), 2);
        UndoStack stack;
        draw(stack, doc, 1);
        QCOMPARE(doc.cel(doc.currentFrameId(), doc.currentLayerId())->strokeCount(), 1);
        QVERIFY(stack.canUndo());
        QVERIFY(!stack.canRedo());

        stack.undo();
        QVERIFY(!doc.cel(doc.currentFrameId(), doc.currentLayerId()));
        QVERIFY(stack.canRedo());

        stack.redo();
        QCOMPARE(doc.cel(doc.currentFrameId(), doc.currentLayerId())->strokeCount(), 1);
    }

    void undoAndRedoAreJustPointerSwaps()
    {
        AnimationDocument doc(smallSettings(), 1);
        UndoStack stack;
        draw(stack, doc, 1);
        const CelPtr v1 = doc.cel(doc.currentFrameId(), doc.currentLayerId());
        draw(stack, doc, 20);
        const CelPtr v2 = doc.cel(doc.currentFrameId(), doc.currentLayerId());
        QCOMPARE(v2->strokeCount(), 2);

        stack.undo();
        QVERIFY(doc.cel(doc.currentFrameId(), doc.currentLayerId()).get() == v1.get()); // o MESMO objeto
        stack.redo();
        QVERIFY(doc.cel(doc.currentFrameId(), doc.currentLayerId()).get() == v2.get());
    }

    void firstExecutionDoesNotStealTheSelection()
    {
        // Ex.: o usuário navegou no meio de um traço; o traço termina na célula de origem
        // e a seleção deve continuar onde o usuário está.
        AnimationDocument doc(smallSettings(), 3);
        UndoStack stack;
        const FrameId first = doc.frameAt(0).id();
        const LayerId layer = doc.currentLayerId();
        doc.setCurrentIndex(2);
        doc.setCurrentLayerIndex(0);
        stack.push(std::make_unique<SetCelCommand>(&doc, first, layer, nullptr, withStroke(doc, nullptr, 1),
                                                   QStringLiteral("Traço")));
        QCOMPARE(doc.currentIndex(), 2);
        QCOMPARE(doc.currentLayerIndex(), 0);
    }

    void undoAndRedoShowTheAffectedFrameAndLayer()
    {
        AnimationDocument doc(smallSettings(), 3);
        UndoStack stack;
        const FrameId first = doc.frameAt(0).id();
        const LayerId layer = doc.currentLayerId();
        draw(stack, doc, 1);
        doc.setCurrentIndex(2);
        doc.setCurrentLayerIndex(0);

        stack.undo();
        QCOMPARE(doc.currentFrameId(), first);
        QCOMPARE(doc.currentLayerId(), layer);
        QVERIFY(!doc.cel(first, layer));

        doc.setCurrentIndex(1);
        doc.setCurrentLayerIndex(3);
        stack.redo();
        QCOMPARE(doc.currentFrameId(), first);
        QCOMPARE(doc.currentLayerId(), layer);
        QVERIFY(doc.cel(first, layer));
    }

    void clearingACellRestoresItOnUndoAndLeavesOtherLayersAlone()
    {
        AnimationDocument doc(smallSettings(), 2);
        UndoStack stack;
        const FrameId f = doc.currentFrameId();
        const LayerId mine = doc.currentLayerId(), other = doc.layerAt(0).id;
        draw(stack, doc, 1);
        draw(stack, doc, 20);
        doc.setCurrentLayerId(other);
        draw(stack, doc, 40);
        doc.setCurrentLayerId(mine);
        const CelPtr mineBefore = doc.cel(f, mine), otherBefore = doc.cel(f, other);

        stack.push(std::make_unique<SetCelCommand>(&doc, f, mine, mineBefore, nullptr, QStringLiteral("Limpar")));
        QVERIFY(!doc.cel(f, mine));
        QVERIFY(doc.cel(f, other).get() == otherBefore.get()); // outra camada intacta
        stack.undo();
        QVERIFY(doc.cel(f, mine).get() == mineBefore.get());
        stack.redo();
        QVERIFY(!doc.cel(f, mine));
    }

    // ------------------------------------------------------------------ quadros
    void addFrameSelectsNewFrameAndUndoRestoresSelection()
    {
        AnimationDocument doc(smallSettings(), 2);
        UndoStack stack;
        const FrameId before = doc.currentFrameId();
        const FrameId fresh = doc.allocateFrameId();
        stack.push(std::make_unique<AddFrameCommand>(&doc, fresh, doc.currentIndex() + 1));
        QCOMPARE(doc.frameCount(), 3);
        QCOMPARE(doc.currentFrameId(), fresh);
        QCOMPARE(doc.currentIndex(), 1);

        stack.undo();
        QCOMPARE(doc.frameCount(), 2);
        QCOMPARE(doc.currentFrameId(), before);

        stack.redo(); // o mesmo id estável volta
        QVERIFY(doc.frameById(fresh) != nullptr);
        QCOMPARE(doc.currentFrameId(), fresh);
    }

    void duplicatingAFrameSharesContentUntilItIsEdited()
    {
        AnimationDocument doc(smallSettings(), 2);
        UndoStack stack;
        const FrameId src = doc.currentFrameId();
        const LayerId layer = doc.currentLayerId();
        draw(stack, doc, 1);
        const CelPtr original = doc.cel(src, layer);

        const FrameId copyId = doc.allocateFrameId();
        stack.push(std::make_unique<DuplicateFrameCommand>(&doc, src, doc.frameAt(0).duplicated(copyId)));
        QCOMPARE(doc.frameCount(), 3);
        QCOMPARE(doc.indexOfFrame(copyId), 1); // logo após o original
        QCOMPARE(doc.currentFrameId(), copyId);
        QVERIFY(doc.cel(copyId, layer).get() == original.get()); // nenhum traço foi copiado

        draw(stack, doc, 50); // edita só a cópia: cria conteúdo novo para a célula dela
        QVERIFY(doc.cel(src, layer).get() == original.get());
        QCOMPARE(doc.cel(src, layer)->strokeCount(), 1);
        QCOMPARE(doc.cel(copyId, layer)->strokeCount(), 2);

        stack.undo(); // desfaz o traço na cópia
        stack.undo(); // desfaz a duplicação
        QCOMPARE(doc.frameCount(), 2);
        QCOMPARE(doc.currentFrameId(), src);
        QCOMPARE(doc.cel(src, layer)->strokeCount(), 1);
        stack.redo();
        QVERIFY(doc.cel(copyId, layer).get() == original.get());
    }

    void deleteFrameKeepsOthersIntactAndUndoRestoresTheSameFrameWithAllItsCells()
    {
        AnimationDocument doc(smallSettings(), 3);
        UndoStack stack;
        for (int i = 0; i < 3; ++i) {
            doc.setCurrentIndex(i);
            for (int l = 1; l < doc.layerCount(); ++l) { // várias camadas por quadro
                doc.setCurrentLayerIndex(l);
                draw(stack, doc, float(i * 10 + l));
            }
        }
        doc.setCurrentIndex(1);
        const FrameId deleted = doc.currentFrameId();
        const FrameId third = doc.frameAt(2).id();
        const CelPtr thirdCel = doc.cel(third, doc.layerAt(1).id);
        const QString before = structure(doc);

        stack.push(std::make_unique<DeleteFrameCommand>(&doc, deleted));
        QCOMPARE(doc.frameCount(), 2);
        QVERIFY(doc.frameById(deleted) == nullptr);
        QVERIFY(doc.cel(third, doc.layerAt(1).id).get() == thirdCel.get()); // os outros continuam intactos
        verifyInvariants(doc);

        stack.undo();
        QCOMPARE(structure(doc), before); // mesmo id, mesma posição, mesmas células
        QCOMPARE(doc.currentFrameId(), deleted);
        stack.redo();
        QCOMPARE(doc.frameCount(), 2);
        verifyInvariants(doc);
    }

    void deletingTheOnlyFrameIsRefusedByTheDocument()
    {
        AnimationDocument doc(smallSettings(), 1);
        UndoStack stack;
        stack.push(std::make_unique<DeleteFrameCommand>(&doc, doc.currentFrameId()));
        QCOMPARE(doc.frameCount(), 1);
        stack.undo(); // desfazer um comando que não fez nada não pode quebrar nada
        QCOMPARE(doc.frameCount(), 1);
        verifyInvariants(doc);
    }

    void moveFrameUndoRedo()
    {
        AnimationDocument doc(smallSettings(), 4);
        UndoStack stack;
        const QString before = structure(doc);
        stack.push(std::make_unique<MoveFrameCommand>(&doc, 0, 3));
        QVERIFY(structure(doc) != before);
        stack.undo();
        QCOMPARE(structure(doc), before);
        stack.redo();
        QVERIFY(structure(doc) != before);
    }

    // ------------------------------------------------------------------ camadas
    void addLayerSelectsItAndUndoRestoresTheSelection()
    {
        AnimationDocument doc(smallSettings(), 1);
        UndoStack stack;
        const LayerId before = doc.currentLayerId();
        const Layer fresh = freshLayer(doc);
        stack.push(std::make_unique<AddLayerCommand>(&doc, fresh, doc.currentLayerIndex() + 1));
        QCOMPARE(doc.layerCount(), 5);
        QCOMPARE(doc.currentLayerId(), fresh.id);
        QCOMPARE(doc.currentLayerIndex(), 3);

        stack.undo();
        QCOMPARE(doc.layerCount(), 4);
        QCOMPARE(doc.currentLayerId(), before);
        stack.redo(); // volta com o mesmo id
        QCOMPARE(doc.layerById(fresh.id) != nullptr, true);
        QCOMPARE(doc.currentLayerId(), fresh.id);
    }

    void deleteLayerRestoresItsCellsInEveryFrame()
    {
        AnimationDocument doc(smallSettings(), 3);
        UndoStack stack;
        const LayerId victim = doc.layerAt(1).id;
        QHash<FrameId, CelPtr> originals;
        for (int i = 0; i < 3; ++i) {
            doc.setCurrentIndex(i);
            doc.setCurrentLayerId(victim);
            draw(stack, doc, float(i));
            originals.insert(doc.currentFrameId(), doc.cel(doc.currentFrameId(), victim));
        }
        doc.setCurrentLayerId(doc.layerAt(3).id);
        const QString before = structure(doc);

        stack.push(std::make_unique<DeleteLayerCommand>(&doc, victim));
        QCOMPARE(doc.layerCount(), 3);
        QVERIFY(!doc.layerById(victim));
        for (int i = 0; i < doc.frameCount(); ++i)
            QVERIFY(doc.frameAt(i).cels().isEmpty()); // as células saíram junto
        verifyInvariants(doc);

        stack.undo();
        QCOMPARE(structure(doc), before);
        for (auto it = originals.constBegin(); it != originals.constEnd(); ++it)
            QVERIFY(doc.cel(it.key(), victim).get() == it.value().get()); // os MESMOS conteúdos
        QCOMPARE(doc.currentLayerId(), victim);
        stack.redo();
        QVERIFY(!doc.layerById(victim));
        verifyInvariants(doc);
    }

    void deletingAFrameAndThenALayerCanBeUndoneInOrder()
    {
        AnimationDocument doc(smallSettings(), 3);
        UndoStack stack;
        const LayerId layer = doc.layerAt(1).id;
        doc.setCurrentLayerId(layer);
        for (int i = 0; i < 3; ++i) {
            doc.setCurrentIndex(i);
            draw(stack, doc, float(i));
        }
        doc.setCurrentIndex(1);
        const FrameId frame = doc.currentFrameId();
        const QString start = structure(doc);

        stack.push(std::make_unique<DeleteFrameCommand>(&doc, frame));
        const QString afterFrame = structure(doc);
        stack.push(std::make_unique<DeleteLayerCommand>(&doc, layer));
        verifyInvariants(doc);

        stack.undo(); // restaura a camada (e as células dos quadros que existem)
        QCOMPARE(structure(doc), afterFrame);
        stack.undo(); // restaura o quadro, com a célula dele da camada restaurada
        QCOMPARE(structure(doc), start);
        verifyInvariants(doc);
        stack.redo();
        stack.redo();
        verifyInvariants(doc);
        QVERIFY(!doc.layerById(layer));
        QVERIFY(!doc.frameById(frame));
    }

    void deletingTheOnlyLayerIsRefused()
    {
        AnimationDocument doc(smallSettings(), 1, LayerPreset::Single);
        UndoStack stack;
        stack.push(std::make_unique<DeleteLayerCommand>(&doc, doc.currentLayerId()));
        QCOMPARE(doc.layerCount(), 1);
        stack.undo();
        QCOMPARE(doc.layerCount(), 1);
        verifyInvariants(doc);
    }

    void moveLayerUndoRedo()
    {
        AnimationDocument doc(smallSettings(), 1);
        UndoStack stack;
        const QString before = structure(doc);
        stack.push(std::make_unique<MoveLayerCommand>(&doc, 0, 3));
        QVERIFY(structure(doc) != before);
        QCOMPARE(doc.layerAt(3).kind, LayerKind::Background);
        stack.undo();
        QCOMPARE(structure(doc), before);
        stack.redo();
        QCOMPARE(doc.layerAt(3).kind, LayerKind::Background);
    }

    void layerPropertyChangesUndoAndRedo()
    {
        AnimationDocument doc(smallSettings(), 1);
        UndoStack stack;
        const LayerId id = doc.layerAt(1).id;
        const Layer original = *doc.layerById(id);
        const auto change = [&](auto mutate, const QString& text) {
            Layer next = *doc.layerById(id);
            mutate(next);
            stack.push(std::make_unique<UpdateLayerCommand>(&doc, id, *doc.layerById(id), next, text));
        };
        change([](Layer& l) { l.name = QStringLiteral("Montanhas"); }, QStringLiteral("Renomear camada"));
        change([](Layer& l) { l.visible = false; }, QStringLiteral("Visibilidade da camada"));
        change([](Layer& l) { l.locked = true; }, QStringLiteral("Bloquear camada"));
        change([](Layer& l) { l.opacity = 0.25; }, QStringLiteral("Opacidade da camada"));
        QCOMPARE(stack.count(), 4);
        const Layer changed = *doc.layerById(id);
        QCOMPARE(changed.name, QStringLiteral("Montanhas"));
        QVERIFY(!changed.visible && changed.locked);
        QCOMPARE(changed.opacity, 0.25);

        for (int i = 0; i < 4; ++i)
            stack.undo();
        QVERIFY(*doc.layerById(id) == original);
        for (int i = 0; i < 4; ++i)
            stack.redo();
        QVERIFY(*doc.layerById(id) == changed);
    }

    void draggingTheOpacityControlIsASingleUndoStep()
    {
        AnimationDocument doc(smallSettings(), 1);
        UndoStack stack;
        const LayerId id = doc.layerAt(1).id;
        const Layer original = *doc.layerById(id);
        const int drag = 41;
        for (double v : {0.9, 0.7, 0.5, 0.3}) { // vários eventos do mesmo arraste
            Layer next = *doc.layerById(id);
            next.opacity = v;
            stack.push(std::make_unique<UpdateLayerCommand>(&doc, id, *doc.layerById(id), next,
                                                            QStringLiteral("Opacidade da camada"), drag));
        }
        QCOMPARE(stack.count(), 1);
        QCOMPARE(doc.layerById(id)->opacity, 0.3);
        stack.undo();
        QCOMPARE(doc.layerById(id)->opacity, original.opacity); // volta ao valor de antes do arraste
        stack.redo();
        QCOMPARE(doc.layerById(id)->opacity, 0.3);

        Layer next = *doc.layerById(id); // outro arraste (outro id de sessão): outro passo
        next.opacity = 0.1;
        stack.push(std::make_unique<UpdateLayerCommand>(&doc, id, *doc.layerById(id), next,
                                                        QStringLiteral("Opacidade da camada"), drag + 1));
        QCOMPARE(stack.count(), 2);
        stack.undo();
        QCOMPARE(doc.layerById(id)->opacity, 0.3);
    }

    // ------------------------------------------------------------------ pilha
    void pushingAfterUndoDropsTheRedoBranch()
    {
        AnimationDocument doc(smallSettings(), 1);
        UndoStack stack;
        draw(stack, doc, 1);
        stack.undo();
        QVERIFY(stack.canRedo());
        draw(stack, doc, 2);
        QVERIFY(!stack.canRedo());
        QCOMPARE(stack.count(), 1);
    }

    void stackExposesTextsAndSignals()
    {
        AnimationDocument doc(smallSettings(), 1);
        UndoStack stack;
        QSignalSpy canUndo(&stack, &UndoStack::canUndoChanged);
        QSignalSpy canRedo(&stack, &UndoStack::canRedoChanged);
        draw(stack, doc, 1);
        QVERIFY(!canUndo.isEmpty()); // o QUndoStack pode repetir o sinal; vale o último valor
        QCOMPARE(canUndo.last().at(0).toBool(), true);
        QCOMPARE(stack.undoText(), QStringLiteral("Traço"));
        stack.undo();
        QCOMPARE(canRedo.last().at(0).toBool(), true);
        QCOMPARE(canUndo.last().at(0).toBool(), false);
        QCOMPARE(stack.redoText(), QStringLiteral("Traço"));
        stack.redo();
        QCOMPARE(canRedo.last().at(0).toBool(), false);
    }

    // Teste de propriedade: sequências aleatórias de operações (desenho, quadros E camadas)
    // podem ser totalmente desfeitas e refeitas, passo a passo, sem corromper o documento.
    void randomOperationsRoundTrip_data()
    {
        QTest::addColumn<int>("seed");
        for (int seed : {1, 2, 3, 20260101, 987654321})
            QTest::newRow(qPrintable(QString("seed %1").arg(seed))) << seed;
    }

    void randomOperationsRoundTrip()
    {
        QFETCH(int, seed);
        QRandomGenerator rng{quint32(seed)};
        AnimationDocument doc(smallSettings(), 3);
        UndoStack stack;
        stack.setUndoLimit(0); // sem limite durante o teste

        QStringList before, after;
        int updates = 0, layerOps = 0, frameOps = 0;
        for (int step = 0; step < 400; ++step) {
            if (rng.bounded(4) == 0)
                doc.setCurrentIndex(rng.bounded(doc.frameCount())); // a seleção não é desfazível
            if (rng.bounded(4) == 0)
                doc.setCurrentLayerIndex(rng.bounded(doc.layerCount()));

            const int nf = doc.frameCount(), nl = doc.layerCount();
            const FrameId cf = doc.currentFrameId();
            const LayerId cl = doc.currentLayerId();
            std::unique_ptr<QUndoCommand> cmd;
            switch (rng.bounded(12)) {
            case 0:
            case 1:
            case 2: { // desenhar
                const CelPtr b = doc.cel(cf, cl);
                cmd = std::make_unique<SetCelCommand>(&doc, cf, cl, b, withStroke(doc, b, float(rng.bounded(150))),
                                                      QStringLiteral("Traço"));
                break;
            }
            case 3: // limpar a célula atual
                if (doc.cel(cf, cl))
                    cmd = std::make_unique<SetCelCommand>(&doc, cf, cl, doc.cel(cf, cl), nullptr, QStringLiteral("Limpar"));
                break;
            case 4:
                cmd = std::make_unique<AddFrameCommand>(&doc, doc.allocateFrameId(), doc.currentIndex() + 1);
                ++frameOps;
                break;
            case 5:
                cmd = std::make_unique<DuplicateFrameCommand>(&doc, cf, doc.frameAt(doc.currentIndex()).duplicated(doc.allocateFrameId()));
                ++frameOps;
                break;
            case 6:
                if (nf > 1) {
                    cmd = std::make_unique<DeleteFrameCommand>(&doc, cf);
                    ++frameOps;
                }
                break;
            case 7:
                if (nf > 1) {
                    const int from = rng.bounded(nf);
                    int to = rng.bounded(nf);
                    if (to == from)
                        to = (from + 1) % nf;
                    cmd = std::make_unique<MoveFrameCommand>(&doc, from, to);
                    ++frameOps;
                }
                break;
            case 8:
                cmd = std::make_unique<AddLayerCommand>(&doc, freshLayer(doc, QString("C%1").arg(step)), rng.bounded(nl + 1));
                ++layerOps;
                break;
            case 9:
                if (nl > 1) {
                    cmd = std::make_unique<DeleteLayerCommand>(&doc, cl);
                    ++layerOps;
                }
                break;
            case 10:
                if (nl > 1) {
                    const int from = rng.bounded(nl);
                    int to = rng.bounded(nl);
                    if (to == from)
                        to = (from + 1) % nl;
                    cmd = std::make_unique<MoveLayerCommand>(&doc, from, to);
                    ++layerOps;
                }
                break;
            default: { // propriedades da camada (às vezes como parte de um "arraste" que se funde)
                Layer next = *doc.layerById(cl);
                switch (rng.bounded(4)) {
                case 0: next.visible = !next.visible; break;
                case 1: next.opacity = rng.bounded(101) / 100.0; break;
                case 2: next.locked = !next.locked; break;
                default: next.name = QString("N%1").arg(rng.bounded(1000)); break;
                }
                const int mergeId = rng.bounded(3) == 0 ? 7 : 0;
                cmd = std::make_unique<UpdateLayerCommand>(&doc, cl, *doc.layerById(cl), next, QStringLiteral("Camada"), mergeId);
                ++updates;
                break;
            }
            }
            if (!cmd)
                continue;
            const QString sBefore = structure(doc);
            const int countBefore = stack.count();
            stack.push(std::move(cmd));
            if (stack.count() > countBefore) { // passo novo
                before << sBefore;
                after << structure(doc);
            } else { // fundiu-se ao passo anterior: só o "depois" muda
                after.last() = structure(doc);
            }
            verifyInvariants(doc);
            if (QTest::currentTestFailed())
                return;
        }
        QVERIFY(before.size() > 100); // o teste exercitou muitas operações
        QVERIFY(updates > 10 && layerOps > 10 && frameOps > 10);
        QCOMPARE(int(before.size()), stack.count());

        for (int k = int(before.size()) - 1; k >= 0; --k) { // desfaz tudo, conferindo cada passo
            stack.undo();
            QCOMPARE(structure(doc), before[k]);
            verifyInvariants(doc);
            if (QTest::currentTestFailed())
                return;
        }
        QVERIFY(!stack.canUndo());
        for (int k = 0; k < before.size(); ++k) { // refaz tudo
            stack.redo();
            QCOMPARE(structure(doc), after[k]);
            verifyInvariants(doc);
            if (QTest::currentTestFailed())
                return;
        }
        QVERIFY(!stack.canRedo());
    }
};

QTEST_MAIN(TstHistory)
#include "tst_history.moc"
