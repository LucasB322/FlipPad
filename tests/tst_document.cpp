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

Stroke makeStroke(float x)
{
    Stroke s;
    s.points = {StrokePoint{x, 1.f}, StrokePoint{x + 5.f, 6.f}};
    return s;
}

CelPtr makeCel(AnimationDocument& doc, float x)
{
    return CelContent::create(doc.allocateContentId(), {makeStroke(x)});
}

QList<FrameId> ids(const AnimationDocument& d)
{
    QList<FrameId> out;
    for (int i = 0; i < d.frameCount(); ++i)
        out.append(d.frameAt(i).id());
    return out;
}

} // namespace

class TstDocument : public QObject {
    Q_OBJECT
private slots:
    void startsWithBlankFramesAndValidSelection()
    {
        AnimationDocument doc(smallSettings(), 3);
        QCOMPARE(doc.frameCount(), 3);
        QCOMPARE(doc.currentIndex(), 0);
        QCOMPARE(doc.settings().canvasWidth, 200);
        QSet<FrameId> unique;
        for (int i = 0; i < doc.frameCount(); ++i) {
            QVERIFY(doc.frameAt(i).isEmpty()); // quadros novos não alocam nenhum conteúdo
            QVERIFY(doc.frameAt(i).id() != kInvalidFrameId);
            unique.insert(doc.frameAt(i).id());
        }
        QCOMPARE(unique.size(), 3);
    }

    void minimalDocumentHasOneFrameAndOneLayer()
    {
        AnimationDocument doc(smallSettings(), 0, LayerPreset::Single);
        QCOMPARE(doc.frameCount(), 1);
        QCOMPARE(doc.layerCount(), 1);
        QCOMPARE(doc.currentIndex(), 0);
        QCOMPARE(doc.currentLayerIndex(), 0);
        QVERIFY(!doc.takeFrame(0).has_value());
        QVERIFY(!doc.takeLayer(0).has_value());
    }

    void invalidSettingsAreSanitized()
    {
        AnimationSettings s;
        s.canvasWidth = -5;
        s.canvasHeight = 999999;
        s.framesPerSecond = 0;
        AnimationDocument doc(s, 1);
        QCOMPARE(doc.settings().canvasWidth, AnimationSettings::kMinCanvasSide);
        QCOMPARE(doc.settings().canvasHeight, AnimationSettings::kMaxCanvasSide);
        QCOMPARE(doc.settings().framesPerSecond, AnimationSettings::kMinFps);
    }

    void frameIdsAreNeverReused()
    {
        AnimationDocument doc(smallSettings(), 2);
        const FrameId removed = doc.frameAt(1).id();
        QVERIFY(doc.takeFrame(1).has_value());
        const FrameId fresh = doc.allocateFrameId();
        QVERIFY(fresh > removed);
        QVERIFY(!ids(doc).contains(fresh));
    }

    void insertKeepsSelectionOnSameFrame()
    {
        AnimationDocument doc(smallSettings(), 3);
        doc.setCurrentIndex(1);
        const FrameId selected = doc.currentFrameId();

        QVERIFY(doc.insertFrame(0, AnimationFrame(doc.allocateFrameId())));
        QCOMPARE(doc.currentFrameId(), selected);
        QCOMPARE(doc.currentIndex(), 2);

        QVERIFY(doc.insertFrame(doc.frameCount(), AnimationFrame(doc.allocateFrameId())));
        QCOMPARE(doc.currentFrameId(), selected);
        QCOMPARE(doc.currentIndex(), 2);
    }

    void takeFrameKeepsSelectionValid()
    {
        AnimationDocument doc(smallSettings(), 4);
        const QList<FrameId> before = ids(doc);
        doc.setCurrentIndex(2);

        QVERIFY(doc.takeFrame(0).has_value()); // antes da seleção: ela continua no mesmo quadro
        QCOMPARE(doc.currentFrameId(), before[2]);
        QCOMPARE(doc.currentIndex(), 1);

        QVERIFY(doc.takeFrame(1).has_value()); // removeu o selecionado: vai para o vizinho seguinte
        QCOMPARE(doc.currentFrameId(), before[3]);
        QCOMPARE(doc.currentIndex(), 1);

        QVERIFY(doc.takeFrame(1).has_value()); // removeu o último selecionado: vai para o novo último
        QCOMPARE(doc.currentIndex(), 0);
        QCOMPARE(doc.frameCount(), 1);
    }

    void cannotRemoveLastFrame()
    {
        AnimationDocument doc(smallSettings(), 1);
        QVERIFY(!doc.takeFrame(0).has_value());
        QCOMPARE(doc.frameCount(), 1);
    }

    void moveFrameTracksSelection()
    {
        AnimationDocument doc(smallSettings(), 4);
        const QList<FrameId> o = ids(doc); // A B C D
        doc.setCurrentIndex(1);            // B

        QVERIFY(doc.moveFrame(0, 2)); // B C A D
        QCOMPARE(ids(doc), (QList<FrameId>{o[1], o[2], o[0], o[3]}));
        QCOMPARE(doc.currentFrameId(), o[1]);
        QCOMPARE(doc.currentIndex(), 0);

        QVERIFY(doc.moveFrame(0, 3)); // C A D B  (move o selecionado)
        QCOMPARE(ids(doc), (QList<FrameId>{o[2], o[0], o[3], o[1]}));
        QCOMPARE(doc.currentFrameId(), o[1]);
        QCOMPARE(doc.currentIndex(), 3);

        QVERIFY(doc.moveFrame(3, 0)); // B C A D  (selecionado vai para o início)
        QCOMPARE(doc.currentIndex(), 0);

        doc.setCurrentIndex(2);       // A
        QVERIFY(doc.moveFrame(3, 0)); // D B C A  (move outro quadro para antes da seleção)
        QCOMPARE(doc.currentFrameId(), o[0]);
        QCOMPARE(doc.currentIndex(), 3);
    }

    void invalidOperationsAreRejected()
    {
        AnimationDocument doc(smallSettings(), 2);
        const QList<FrameId> before = ids(doc);
        QVERIFY(!doc.insertFrame(-1, AnimationFrame(100)));
        QVERIFY(!doc.insertFrame(3, AnimationFrame(100)));
        QVERIFY(!doc.insertFrame(0, AnimationFrame(kInvalidFrameId)));
        QVERIFY(!doc.insertFrame(0, AnimationFrame(before[0]))); // id duplicado
        QVERIFY(!doc.moveFrame(0, 0));
        QVERIFY(!doc.moveFrame(-1, 1));
        QVERIFY(!doc.moveFrame(0, 2));
        QVERIFY(!doc.setCurrentIndex(-1));
        QVERIFY(!doc.setCurrentIndex(2));
        QVERIFY(!doc.setCurrentFrameId(9999));
        QVERIFY(!doc.takeFrame(5).has_value());
        QVERIFY(!doc.setCel(9999, doc.currentLayerId(), makeCel(doc, 0))); // quadro inexistente
        QVERIFY(!doc.setCel(before[0], 9999, makeCel(doc, 0)));          // camada inexistente
        QCOMPARE(ids(doc), before);
        QCOMPARE(doc.currentIndex(), 0);
    }

    void duplicatedFramesShareImmutableContentAndDivergeOnEdit()
    {
        AnimationDocument doc(smallSettings(), 2);
        const LayerId layer = doc.currentLayerId();
        const FrameId a = doc.frameAt(0).id();
        const CelPtr original = makeCel(doc, 1);
        QVERIFY(doc.setCel(a, layer, original));

        const FrameId b = doc.allocateFrameId();
        QVERIFY(doc.insertFrame(1, doc.frameAt(0).duplicated(b)));
        // Duplicar copia só a REFERÊNCIA: o mesmo objeto imutável, nenhum traço copiado.
        QVERIFY(doc.cel(b, layer).get() == original.get());

        // Editar a cópia cria um conteúdo NOVO; o original (e o quadro A) não mudam.
        const CelPtr edited = doc.cel(b, layer)->withStroke(doc.allocateContentId(), makeStroke(50));
        QVERIFY(doc.setCel(b, layer, edited));
        QVERIFY(doc.cel(a, layer).get() == original.get());
        QCOMPARE(doc.cel(a, layer)->strokeCount(), 1);
        QCOMPARE(doc.cel(b, layer)->strokeCount(), 2);
        QCOMPARE(original->strokeCount(), 1);
        QVERIFY(edited->id() != original->id());
    }

    void signalsAreEmittedInOrder()
    {
        AnimationDocument doc(smallSettings(), 3);
        QStringList log;
        connect(&doc, &AnimationDocument::frameAboutToBeInserted, this, [&](int i) { log << QString("aboutIns%1").arg(i); });
        connect(&doc, &AnimationDocument::frameInserted, this, [&](int i) { log << QString("ins%1").arg(i); });
        connect(&doc, &AnimationDocument::frameAboutToBeRemoved, this, [&](int i) { log << QString("aboutRem%1").arg(i); });
        connect(&doc, &AnimationDocument::frameRemoved, this, [&](int i, quint64) { log << QString("rem%1").arg(i); });
        connect(&doc, &AnimationDocument::frameAboutToBeMoved, this, [&](int f, int t) { log << QString("aboutMov%1-%2").arg(f).arg(t); });
        connect(&doc, &AnimationDocument::frameMoved, this, [&](int f, int t) { log << QString("mov%1-%2").arg(f).arg(t); });
        connect(&doc, &AnimationDocument::celChanged, this, [&](quint64, quint64, int i) { log << QString("cel%1").arg(i); });

        doc.insertFrame(1, AnimationFrame(doc.allocateFrameId()));
        doc.moveFrame(0, 2);
        doc.setCel(doc.frameAt(2).id(), doc.currentLayerId(), makeCel(doc, 0));
        doc.takeFrame(3);
        QCOMPARE(log, (QStringList{"aboutIns1", "ins1", "aboutMov0-2", "mov0-2", "cel2", "aboutRem3", "rem3"}));
    }

    void currentFrameChangedReportsFrameOrIndexChanges()
    {
        AnimationDocument doc(smallSettings(), 3);
        QSignalSpy spy(&doc, &AnimationDocument::currentFrameChanged);
        doc.setCurrentIndex(0); // sem mudança
        QCOMPARE(spy.count(), 0);
        doc.setCurrentIndex(2);
        QCOMPARE(spy.count(), 1);
        doc.insertFrame(0, AnimationFrame(doc.allocateFrameId())); // índice muda de 2 para 3
        QCOMPARE(spy.count(), 2);
        QCOMPARE(spy.last().at(1).toInt(), 3);
    }

    void fpsIsClampedAndSignalsOnlyOnChange()
    {
        AnimationDocument doc(smallSettings(), 1);
        QSignalSpy spy(&doc, &AnimationDocument::framesPerSecondChanged);
        doc.setFramesPerSecond(12); // igual ao padrão
        QCOMPARE(spy.count(), 0);
        doc.setFramesPerSecond(0);
        QCOMPARE(doc.framesPerSecond(), AnimationSettings::kMinFps);
        doc.setFramesPerSecond(1000);
        QCOMPARE(doc.framesPerSecond(), AnimationSettings::kMaxFps);
        QCOMPARE(spy.count(), 2);
    }

    void contentAndStrokeIdsAreAllocatedMonotonically()
    {
        AnimationDocument doc(smallSettings(), 1);
        const ContentId c1 = doc.allocateContentId();
        const ContentId c2 = doc.allocateContentId();
        QVERIFY(c1 != kInvalidContentId && c2 > c1);
        QVERIFY(doc.allocateStrokeId() < doc.allocateStrokeId());

        // Um conteúdo com id explícito (ex.: vindo de arquivo) empurra o alocador adiante.
        QVERIFY(doc.setCel(doc.currentFrameId(), doc.currentLayerId(), CelContent::create(500, {makeStroke(0)})));
        QVERIFY(doc.allocateContentId() > 500);
    }

    void frameRevisionAlwaysIncreasesWithCellChanges()
    {
        AnimationDocument doc(smallSettings(), 1);
        const FrameId f = doc.currentFrameId();
        const LayerId l = doc.currentLayerId();
        quint64 last = doc.frameAt(0).revision();
        const auto check = [&] {
            const quint64 now = doc.frameAt(0).revision();
            QVERIFY(now > last);
            last = now;
        };
        doc.setCel(f, l, makeCel(doc, 0));
        check();
        doc.setCel(f, l, makeCel(doc, 1));
        check();
        doc.setCel(f, l, nullptr); // limpar também conta
        check();
        QVERIFY(doc.frameAt(0).isEmpty());
    }

    void holdCountIsClampedAndCountedInTotal()
    {
        AnimationDocument doc(smallSettings(), 2);
        AnimationFrame slow(doc.allocateFrameId());
        slow.setHoldCount(0);
        QCOMPARE(slow.holdCount(), 1);
        slow.setHoldCount(5);
        doc.insertFrame(1, slow);
        QCOMPARE(doc.totalHoldCount(), 1 + 5 + 1);
    }
};

QTEST_MAIN(TstDocument)
#include "tst_document.moc"
