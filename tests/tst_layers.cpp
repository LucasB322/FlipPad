#include <limits>
#include <QtTest>

#include "domain/AnimationDocument.h"

using namespace flippad;

namespace {

AnimationSettings smallSettings()
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 100;
    return s;
}

CelPtr makeCel(AnimationDocument& doc, float x)
{
    Stroke s;
    s.points = {StrokePoint{x, 1.f}, StrokePoint{x + 5.f, 6.f}};
    return CelContent::create(doc.allocateContentId(), {s});
}

QList<LayerId> layerIds(const AnimationDocument& d)
{
    QList<LayerId> out;
    for (int i = 0; i < d.layerCount(); ++i)
        out.append(d.layerAt(i).id);
    return out;
}

Layer newLayer(AnimationDocument& doc, const QString& name = QStringLiteral("Nova"))
{
    Layer l;
    l.id = doc.allocateLayerId();
    l.name = name;
    return l;
}

} // namespace

class TstLayers : public QObject {
    Q_OBJECT
private slots:
    void standardPresetHasBackgroundSceneryCharacterEffects()
    {
        AnimationDocument doc(smallSettings(), 2);
        QCOMPARE(doc.layerCount(), 4);
        QCOMPARE(doc.layerAt(0).kind, LayerKind::Background); // índice 0 = fundo
        QCOMPARE(doc.layerAt(1).kind, LayerKind::Scenery);
        QCOMPARE(doc.layerAt(2).kind, LayerKind::Character);
        QCOMPARE(doc.layerAt(3).kind, LayerKind::Effects);
        QCOMPARE(doc.layerAt(0).name, QStringLiteral("Fundo"));
        QCOMPARE(doc.layerAt(3).name, QStringLiteral("Efeitos"));
        QCOMPARE(doc.currentLayerIndex(), 2); // começa em "Personagem"
        for (int i = 0; i < doc.layerCount(); ++i) {
            QVERIFY(doc.layerAt(i).visible);
            QVERIFY(!doc.layerAt(i).locked);
            QCOMPARE(doc.layerAt(i).opacity, 1.0);
        }
        const QList<LayerId> all = layerIds(doc);
        QCOMPARE(QSet<LayerId>(all.begin(), all.end()).size(), 4);
    }

    void insertingALayerKeepsTheSelectedLayer()
    {
        AnimationDocument doc(smallSettings(), 1);
        const LayerId selected = doc.currentLayerId();
        QVERIFY(doc.insertLayer(0, newLayer(doc)));
        QCOMPARE(doc.currentLayerId(), selected);
        QCOMPARE(doc.currentLayerIndex(), 3);
        QVERIFY(doc.insertLayer(doc.layerCount(), newLayer(doc)));
        QCOMPARE(doc.currentLayerId(), selected);
        QCOMPARE(doc.layerCount(), 6);
    }

    void removingLayersKeepsASelectionAndNeverRemovesTheLast()
    {
        AnimationDocument doc(smallSettings(), 1);
        const QList<LayerId> o = layerIds(doc); // Fundo, Cenário, Personagem(atual), Efeitos

        QVERIFY(doc.takeLayer(0).has_value()); // abaixo da atual: a seleção continua na mesma camada
        QCOMPARE(doc.currentLayerId(), o[2]);
        QCOMPARE(doc.currentLayerIndex(), 1);

        QVERIFY(doc.takeLayer(1).has_value()); // removeu a atual: vai para a de baixo
        QCOMPARE(doc.currentLayerId(), o[1]);

        QVERIFY(doc.takeLayer(0).has_value()); // removeu a atual na base: a seguinte vira base
        QCOMPARE(doc.currentLayerId(), o[3]);
        QCOMPARE(doc.layerCount(), 1);
        QVERIFY(!doc.takeLayer(0).has_value()); // a última camada não pode sair
        QCOMPARE(doc.layerCount(), 1);
    }

    void movingLayersTracksTheSelection()
    {
        AnimationDocument doc(smallSettings(), 1);
        const QList<LayerId> o = layerIds(doc); // F C P(atual) E
        QVERIFY(doc.moveLayer(2, 3));           // F C E P
        QCOMPARE(layerIds(doc), (QList<LayerId>{o[0], o[1], o[3], o[2]}));
        QCOMPARE(doc.currentLayerId(), o[2]);
        QCOMPARE(doc.currentLayerIndex(), 3);
        QVERIFY(doc.moveLayer(0, 3)); // C E P F  (outra camada passa por cima da atual)
        QCOMPARE(doc.currentLayerId(), o[2]);
        QCOMPARE(doc.currentLayerIndex(), 2);
        QVERIFY(doc.moveLayer(3, 0)); // F C E P
        QCOMPARE(doc.currentLayerId(), o[2]);
        QCOMPARE(doc.currentLayerIndex(), 3);
    }

    void invalidLayerOperationsAreRejected()
    {
        AnimationDocument doc(smallSettings(), 1);
        const QList<LayerId> before = layerIds(doc);
        Layer bad;
        bad.id = kInvalidLayerId;
        QVERIFY(!doc.insertLayer(0, bad));
        QVERIFY(!doc.insertLayer(-1, newLayer(doc)));
        QVERIFY(!doc.insertLayer(5, newLayer(doc)));
        Layer dup = newLayer(doc);
        dup.id = before[0];
        QVERIFY(!doc.insertLayer(0, dup));
        QVERIFY(!doc.moveLayer(1, 1));
        QVERIFY(!doc.moveLayer(-1, 1));
        QVERIFY(!doc.moveLayer(0, 4));
        QVERIFY(!doc.updateLayer(9999, Layer{}));
        QVERIFY(!doc.setCurrentLayerIndex(-1));
        QVERIFY(!doc.setCurrentLayerIndex(4));
        QVERIFY(!doc.setCurrentLayerId(9999));
        QVERIFY(!doc.takeLayer(7).has_value());
        QCOMPARE(layerIds(doc), before);
    }

    void updatingLayersSignalsAndTracksCompositionRevision()
    {
        AnimationDocument doc(smallSettings(), 1);
        const LayerId id = doc.layerAt(1).id;
        QSignalSpy changed(&doc, &AnimationDocument::layerChanged);
        QSignalSpy composition(&doc, &AnimationDocument::compositionChanged);
        const quint64 rev0 = doc.compositionRevision();

        Layer p = *doc.layerById(id);
        p.name = QStringLiteral("  Montanhas  "); // nome é "aparado"
        QVERIFY(doc.updateLayer(id, p));
        QCOMPARE(doc.layerById(id)->name, QStringLiteral("Montanhas"));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(composition.count(), 0); // renomear não muda a composição
        QCOMPARE(doc.compositionRevision(), rev0);

        p = *doc.layerById(id);
        p.locked = true; // bloquear também não muda a composição
        doc.updateLayer(id, p);
        QCOMPARE(composition.count(), 0);

        p = *doc.layerById(id);
        p.visible = false;
        doc.updateLayer(id, p);
        QCOMPARE(composition.count(), 1);
        p.opacity = 0.4;
        doc.updateLayer(id, p);
        QCOMPARE(composition.count(), 2);
        QVERIFY(doc.compositionRevision() > rev0);

        const int before = changed.count();
        doc.updateLayer(id, p); // nada mudou: nenhum sinal
        QCOMPARE(changed.count(), before);
    }

    void layerPropertiesAreSanitized()
    {
        AnimationDocument doc(smallSettings(), 1);
        const LayerId id = doc.layerAt(0).id;
        Layer p = *doc.layerById(id);
        p.opacity = 7.5;
        doc.updateLayer(id, p);
        QCOMPARE(doc.layerById(id)->opacity, 1.0);
        p.opacity = -3;
        doc.updateLayer(id, p);
        QCOMPARE(doc.layerById(id)->opacity, 0.0);
        p.opacity = std::numeric_limits<double>::quiet_NaN();
        doc.updateLayer(id, p);
        QCOMPARE(doc.layerById(id)->opacity, 0.0); // NaN é ignorado: mantém o valor anterior

        p = *doc.layerById(id);
        p.name = QStringLiteral("   "); // nome vazio: mantém o anterior
        doc.updateLayer(id, p);
        QCOMPARE(doc.layerById(id)->name, QStringLiteral("Fundo"));
        p.name = QString(500, QLatin1Char('x'));
        doc.updateLayer(id, p);
        QCOMPARE(doc.layerById(id)->name.size(), Layer::kMaxNameLength);
    }

    void cellsAreIndependentPerLayerAndFrame()
    {
        AnimationDocument doc(smallSettings(), 2);
        const FrameId f0 = doc.frameAt(0).id(), f1 = doc.frameAt(1).id();
        const LayerId bg = doc.layerAt(0).id, ch = doc.layerAt(2).id;
        const CelPtr a = makeCel(doc, 1), b = makeCel(doc, 2), c = makeCel(doc, 3);
        doc.setCel(f0, bg, a);
        doc.setCel(f0, ch, b);
        doc.setCel(f1, ch, c);
        QVERIFY(doc.cel(f0, bg).get() == a.get());
        QVERIFY(doc.cel(f0, ch).get() == b.get());
        QVERIFY(doc.cel(f1, ch).get() == c.get());
        QVERIFY(!doc.cel(f1, bg));

        doc.setCel(f0, ch, nullptr); // limpar uma célula não toca nas outras
        QVERIFY(!doc.cel(f0, ch));
        QVERIFY(doc.cel(f0, bg).get() == a.get());
        QVERIFY(doc.cel(f1, ch).get() == c.get());
        QCOMPARE(doc.frameAt(0).cels().size(), 1);
    }

    void takingALayerRemovesItsCellsAndRestoringBringsThemBackIdentically()
    {
        AnimationDocument doc(smallSettings(), 3);
        const LayerId victim = doc.layerAt(1).id; // Cenário
        const LayerId other = doc.layerAt(2).id;
        const CelPtr c0 = makeCel(doc, 1), c2 = makeCel(doc, 2), keep = makeCel(doc, 3);
        doc.setCel(doc.frameAt(0).id(), victim, c0);
        doc.setCel(doc.frameAt(2).id(), victim, c2);
        doc.setCel(doc.frameAt(1).id(), other, keep);
        doc.setCurrentLayerId(victim);

        const auto removed = doc.takeLayer(1);
        QVERIFY(removed.has_value());
        QCOMPARE(doc.layerCount(), 3);
        QVERIFY(!doc.cel(doc.frameAt(0).id(), victim));
        QVERIFY(!doc.cel(doc.frameAt(2).id(), victim));
        QVERIFY(doc.cel(doc.frameAt(1).id(), other).get() == keep.get()); // as outras camadas ficam intactas
        QCOMPARE(removed->cels.size(), 2);

        QVERIFY(doc.restoreLayer(*removed));
        QCOMPARE(doc.layerCount(), 4);
        QCOMPARE(doc.layerAt(1).id, victim); // volta à mesma posição, com o mesmo id
        QVERIFY(doc.cel(doc.frameAt(0).id(), victim).get() == c0.get());
        QVERIFY(doc.cel(doc.frameAt(2).id(), victim).get() == c2.get());
    }

    void restoringALayerIgnoresCellsOfFramesThatNoLongerExist()
    {
        AnimationDocument doc(smallSettings(), 3);
        const LayerId layer = doc.layerAt(1).id;
        doc.setCel(doc.frameAt(0).id(), layer, makeCel(doc, 1));
        doc.setCel(doc.frameAt(1).id(), layer, makeCel(doc, 2));
        const auto removed = doc.takeLayer(1);
        QVERIFY(removed.has_value());
        const FrameId gone = doc.frameAt(1).id();
        QVERIFY(doc.takeFrame(1).has_value());

        QVERIFY(doc.restoreLayer(*removed)); // não pode quebrar por causa do quadro removido
        QCOMPARE(doc.layerCount(), 4);
        QVERIFY(doc.cel(doc.frameAt(0).id(), layer));
        QVERIFY(!doc.frameById(gone));
    }

    void framesNeverCarryCellsOfUnknownLayers()
    {
        AnimationDocument doc(smallSettings(), 1);
        AnimationFrame f(doc.allocateFrameId());
        f.setCel(doc.layerAt(0).id, makeCel(doc, 1));
        f.setCel(424242, makeCel(doc, 2)); // camada que não existe
        QVERIFY(doc.insertFrame(1, f));
        QCOMPARE(doc.frameAt(1).cels().size(), 1);
        QVERIFY(doc.frameAt(1).cel(doc.layerAt(0).id));
    }

    void layerSignalsAreEmittedInOrder()
    {
        AnimationDocument doc(smallSettings(), 1);
        QStringList log;
        connect(&doc, &AnimationDocument::layerAboutToBeInserted, this, [&](int i) { log << QString("aboutIns%1").arg(i); });
        connect(&doc, &AnimationDocument::layerInserted, this, [&](int i) { log << QString("ins%1").arg(i); });
        connect(&doc, &AnimationDocument::layerAboutToBeRemoved, this, [&](int i) { log << QString("aboutRem%1").arg(i); });
        connect(&doc, &AnimationDocument::layerRemoved, this, [&](int i, quint64) { log << QString("rem%1").arg(i); });
        connect(&doc, &AnimationDocument::layerAboutToBeMoved, this, [&](int f, int t) { log << QString("aboutMov%1-%2").arg(f).arg(t); });
        connect(&doc, &AnimationDocument::layerMoved, this, [&](int f, int t) { log << QString("mov%1-%2").arg(f).arg(t); });

        doc.insertLayer(4, newLayer(doc));
        doc.moveLayer(4, 0);
        doc.takeLayer(0);
        QCOMPARE(log, (QStringList{"aboutIns4", "ins4", "aboutMov4-0", "mov4-0", "aboutRem0", "rem0"}));
    }

    void currentLayerChangedReportsLayerOrIndexChanges()
    {
        AnimationDocument doc(smallSettings(), 1);
        QSignalSpy spy(&doc, &AnimationDocument::currentLayerChanged);
        doc.setCurrentLayerIndex(2); // já é a atual
        QCOMPARE(spy.count(), 0);
        doc.setCurrentLayerIndex(0);
        QCOMPARE(spy.count(), 1);
        doc.insertLayer(0, newLayer(doc)); // o índice da atual muda de 0 para 1
        QCOMPARE(spy.count(), 2);
        QCOMPARE(spy.last().at(1).toInt(), 1);
    }

    void sceneValidationRejectsBrokenScenes()
    {
        const auto base = [] {
            Scene s;
            Layer l;
            l.id = 1;
            l.name = QStringLiteral("A");
            s.layers = {l};
            s.frames = {AnimationFrame(1)};
            return s;
        };
        QString error;
        QVERIFY(validateScene(base(), &error));

        Scene noLayers = base();
        noLayers.layers.clear();
        QVERIFY(!validateScene(noLayers, &error));
        Scene noFrames = base();
        noFrames.frames.clear();
        QVERIFY(!validateScene(noFrames, &error));
        Scene dupLayer = base();
        dupLayer.layers.append(dupLayer.layers.first());
        QVERIFY(!validateScene(dupLayer, &error));
        Scene dupFrame = base();
        dupFrame.frames.append(AnimationFrame(1));
        QVERIFY(!validateScene(dupFrame, &error));
        Scene badOpacity = base();
        badOpacity.layers[0].opacity = 2.0;
        QVERIFY(!validateScene(badOpacity, &error));
        Scene orphanCell = base();
        orphanCell.frames[0].setCel(99, CelContent::create(1, {}));
        QVERIFY(!validateScene(orphanCell, &error));
        QVERIFY(error.contains(QStringLiteral("inexistente")));
    }

    void fromSceneBuildsADocumentAndAdvancesAllocators()
    {
        Scene s;
        Layer l;
        l.id = 7;
        l.name = QStringLiteral("L");
        Layer l2 = l;
        l2.id = 9;
        s.layers = {l, l2};
        AnimationFrame f(20);
        Stroke st;
        st.id = 55;
        st.points = {StrokePoint{1, 1}};
        f.setCel(9, CelContent::create(300, {st}));
        s.frames = {f, AnimationFrame(21)};

        QString error;
        auto doc = AnimationDocument::fromScene(smallSettings(), s, 9, 1, &error);
        QVERIFY2(doc, qPrintable(error));
        QCOMPARE(doc->currentLayerId(), LayerId(9));
        QCOMPARE(doc->currentIndex(), 1);
        QVERIFY(doc->allocateFrameId() > 21);
        QVERIFY(doc->allocateLayerId() > 9);
        QVERIFY(doc->allocateContentId() > 300);
        QVERIFY(doc->allocateStrokeId() > 55);

        auto fallback = AnimationDocument::fromScene(smallSettings(), s, 12345, 99, &error); // seleção inválida
        QVERIFY(fallback);
        QCOMPARE(fallback->currentLayerIndex(), 1); // camada do topo
        QCOMPARE(fallback->currentIndex(), 1);      // limitado ao último quadro
    }
};

QTEST_MAIN(TstLayers)
#include "tst_layers.moc"
