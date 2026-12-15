#include <QAbstractItemModelTester>
#include <QtTest>

#include "timeline/LayerListModel.h"
#include "timeline/TimelineModel.h"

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
    s.points = {StrokePoint{x, 1}, StrokePoint{x + 9, 9}};
    return CelContent::create(doc.allocateContentId(), {s});
}

QList<qulonglong> frameIdsOf(const TimelineModel& m)
{
    QList<qulonglong> out;
    for (int i = 0; i < m.rowCount(); ++i)
        out.append(m.data(m.index(i), TimelineModel::FrameIdRole).toULongLong());
    return out;
}

QList<qulonglong> docFrameIds(const AnimationDocument& d)
{
    QList<qulonglong> out;
    for (int i = 0; i < d.frameCount(); ++i)
        out.append(d.frameAt(i).id());
    return out;
}

QList<qulonglong> layerIdsOf(const LayerListModel& m)
{
    QList<qulonglong> out;
    for (int i = 0; i < m.rowCount(); ++i)
        out.append(m.data(m.index(i), LayerListModel::LayerIdRole).toULongLong());
    return out;
}

QList<qulonglong> docLayerIds(const AnimationDocument& d)
{
    QList<qulonglong> out;
    for (int i = 0; i < d.layerCount(); ++i)
        out.append(d.layerAt(i).id);
    return out;
}

} // namespace

class TstTimeline : public QObject {
    Q_OBJECT
private slots:
    // ----------------------------------------------------------------- quadros
    void timelineMirrorsTheDocumentWithoutACopy()
    {
        AnimationDocument doc(smallSettings(), 3);
        TimelineModel model(&doc);
        QCOMPARE(model.rowCount(), 3);
        QCOMPARE(frameIdsOf(model), docFrameIds(doc));
        QVERIFY(model.roleNames().values().contains("frameId"));
        QVERIFY(model.roleNames().values().contains("revision"));
    }

    void timelineStaysConsistentUnderStructuralChanges()
    {
        AnimationDocument doc(smallSettings(), 3);
        TimelineModel model(&doc);
        // O verificador oficial do Qt checa todas as regras do contrato de QAbstractItemModel.
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);

        doc.insertFrame(1, AnimationFrame(doc.allocateFrameId()));
        QCOMPARE(frameIdsOf(model), docFrameIds(doc));
        doc.insertFrame(doc.frameCount(), AnimationFrame(doc.allocateFrameId()));
        doc.moveFrame(0, 3);
        QCOMPARE(frameIdsOf(model), docFrameIds(doc));
        doc.moveFrame(4, 1);
        doc.takeFrame(2);
        QCOMPARE(frameIdsOf(model), docFrameIds(doc));
        while (doc.frameCount() > 1)
            doc.takeFrame(0);
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(frameIdsOf(model), docFrameIds(doc));
    }

    void timelineEmitsPreciseRowSignals()
    {
        AnimationDocument doc(smallSettings(), 4);
        TimelineModel model(&doc);
        QSignalSpy inserted(&model, &QAbstractItemModel::rowsInserted);
        QSignalSpy removed(&model, &QAbstractItemModel::rowsRemoved);
        QSignalSpy moved(&model, &QAbstractItemModel::rowsMoved);
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);

        doc.insertFrame(2, AnimationFrame(doc.allocateFrameId()));
        QCOMPARE(inserted.count(), 1);
        QCOMPARE(inserted.first().at(1).toInt(), 2);

        doc.takeFrame(0);
        QCOMPARE(removed.count(), 1);
        QCOMPARE(removed.first().at(1).toInt(), 0);

        doc.moveFrame(1, 3);
        QCOMPARE(moved.count(), 1);
        QCOMPARE(moved.first().at(1).toInt(), 1); // origem
        QCOMPARE(moved.first().at(4).toInt(), 4); // destino do Qt = posição final + 1
        QCOMPARE(frameIdsOf(model), docFrameIds(doc));

        doc.moveFrame(3, 0);
        QCOMPARE(moved.last().at(4).toInt(), 0);
        QCOMPARE(frameIdsOf(model), docFrameIds(doc));
        QCOMPARE(reset.count(), 0); // nunca recarrega tudo: só o que mudou
    }

    void aCellChangeNotifiesOnlyTheAffectedFrame()
    {
        AnimationDocument doc(smallSettings(), 3);
        TimelineModel model(&doc);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        const auto rev = [&](int row) { return model.data(model.index(row), TimelineModel::RevisionRole).toULongLong(); };
        const qulonglong r1 = rev(1), r2 = rev(2);

        doc.setCel(doc.frameAt(1).id(), doc.currentLayerId(), makeCel(doc, 1));
        // a miniatura só do quadro 1; o quadro 2 recebe apenas as CÉLULAS (pode ter deixado de ser continuação da
        // exposição do 1), sem refazer a miniatura dele (fase 4)
        QCOMPARE(changed.count(), 2);
        QCOMPARE(changed.first().at(0).toModelIndex().row(), 1);
        QCOMPARE(changed.first().at(1).toModelIndex().row(), 1);
        QVERIFY(changed.first().at(2).value<QList<int>>().contains(TimelineModel::RevisionRole));
        QCOMPARE(changed.last().at(0).toModelIndex().row(), 2);
        QCOMPARE(changed.last().at(2).value<QList<int>>(), QList<int>{TimelineModel::CellsRole});
        QVERIFY(rev(1) > r1);
        QCOMPARE(rev(2), r2);
    }

    void layerChangesThatAffectCompositionRefreshEveryThumbnail()
    {
        AnimationDocument doc(smallSettings(), 3);
        TimelineModel model(&doc);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        const auto rev = [&](int row) { return model.data(model.index(row), TimelineModel::RevisionRole).toULongLong(); };
        const qulonglong before = rev(0);

        Layer p = doc.layerAt(1);
        p.opacity = 0.5;
        doc.updateLayer(p.id, p);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed.first().at(0).toModelIndex().row(), 0);
        QCOMPARE(changed.first().at(1).toModelIndex().row(), 2); // todas as linhas
        QVERIFY(rev(0) > before && rev(1) > before && rev(2) > before);

        p = doc.layerAt(1);
        p.name = QStringLiteral("Outro nome"); // renomear não muda a composição
        doc.updateLayer(p.id, p);
        QCOMPARE(changed.count(), 1);
    }

    void holdRoleExposesPerFrameDurationForTheFuture()
    {
        AnimationDocument doc(smallSettings(), 1);
        AnimationFrame slow(doc.allocateFrameId());
        slow.setHoldCount(4);
        doc.insertFrame(1, slow);
        TimelineModel model(&doc);
        QCOMPARE(model.data(model.index(0), TimelineModel::HoldRole).toInt(), 1);
        QCOMPARE(model.data(model.index(1), TimelineModel::HoldRole).toInt(), 4);
    }

    void timelineInvalidIndexesAreSafe()
    {
        AnimationDocument doc(smallSettings(), 2);
        TimelineModel model(&doc);
        QVERIFY(!model.data(QModelIndex(), TimelineModel::FrameIdRole).isValid());
        QVERIFY(!model.data(model.index(0), Qt::DisplayRole).isValid());
        QCOMPARE(model.rowCount(model.index(0)), 0);
    }

    // ----------------------------------------------------------------- camadas
    void layerListMirrorsTheDocumentInTheSameOrder()
    {
        AnimationDocument doc(smallSettings(), 2);
        LayerListModel model(&doc);
        QCOMPARE(model.rowCount(), 4);
        QCOMPARE(layerIdsOf(model), docLayerIds(doc)); // linha 0 = fundo
        QCOMPARE(model.data(model.index(0), LayerListModel::NameRole).toString(), QStringLiteral("Fundo"));
        QCOMPARE(model.data(model.index(3), LayerListModel::KindRole).toString(), QStringLiteral("effects"));
        QCOMPARE(model.data(model.index(2), LayerListModel::VisibleRole).toBool(), true);
        QCOMPARE(model.data(model.index(2), LayerListModel::OpacityRole).toDouble(), 1.0);
        QCOMPARE(model.data(model.index(2), LayerListModel::LockedRole).toBool(), false);
    }

    void layerListStaysConsistentUnderStructuralChanges()
    {
        AnimationDocument doc(smallSettings(), 2);
        LayerListModel model(&doc);
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QSignalSpy moved(&model, &QAbstractItemModel::rowsMoved);

        Layer l;
        l.id = doc.allocateLayerId();
        l.name = QStringLiteral("Nova");
        doc.insertLayer(2, l);
        QCOMPARE(layerIdsOf(model), docLayerIds(doc));
        doc.moveLayer(0, 4);
        QCOMPARE(moved.last().at(4).toInt(), 5);
        QCOMPARE(layerIdsOf(model), docLayerIds(doc));
        doc.moveLayer(4, 1);
        QCOMPARE(layerIdsOf(model), docLayerIds(doc));
        doc.takeLayer(2);
        QCOMPARE(layerIdsOf(model), docLayerIds(doc));
        while (doc.layerCount() > 1)
            doc.takeLayer(0);
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(layerIdsOf(model), docLayerIds(doc));
    }

    void layerListReflectsPropertyChanges()
    {
        AnimationDocument doc(smallSettings(), 1);
        LayerListModel model(&doc);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        Layer p = doc.layerAt(1);
        p.name = QStringLiteral("Montanhas");
        p.visible = false;
        p.locked = true;
        p.opacity = 0.4;
        doc.updateLayer(p.id, p);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed.first().at(0).toModelIndex().row(), 1);
        QCOMPARE(model.data(model.index(1), LayerListModel::NameRole).toString(), QStringLiteral("Montanhas"));
        QCOMPARE(model.data(model.index(1), LayerListModel::VisibleRole).toBool(), false);
        QCOMPARE(model.data(model.index(1), LayerListModel::LockedRole).toBool(), true);
        QCOMPARE(model.data(model.index(1), LayerListModel::OpacityRole).toDouble(), 0.4);
    }

    void layerThumbnailKeyFollowsTheCurrentFrameCell()
    {
        AnimationDocument doc(smallSettings(), 2);
        LayerListModel model(&doc);
        const LayerId layer = doc.layerAt(2).id;
        const auto content = [&](int row) { return model.data(model.index(row), LayerListModel::ContentIdRole).toULongLong(); };
        QCOMPARE(content(2), qulonglong(0)); // célula vazia

        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        const CelPtr a = makeCel(doc, 1);
        doc.setCel(doc.frameAt(0).id(), layer, a);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed.first().at(0).toModelIndex().row(), 2);
        QCOMPARE(content(2), qulonglong(a->id()));

        doc.setCel(doc.frameAt(1).id(), layer, makeCel(doc, 5)); // célula de OUTRO quadro: a linha não muda
        QCOMPARE(changed.count(), 1);

        doc.setCurrentIndex(1); // trocar de quadro atualiza as miniaturas de todas as camadas
        QCOMPARE(changed.count(), 2);
        QCOMPARE(changed.last().at(1).toModelIndex().row(), 3);
        QVERIFY(content(2) != qulonglong(a->id()));
    }

    void layerListInvalidIndexesAreSafe()
    {
        AnimationDocument doc(smallSettings(), 1);
        LayerListModel model(&doc);
        QVERIFY(!model.data(QModelIndex(), LayerListModel::NameRole).isValid());
        QVERIFY(!model.data(model.index(0), Qt::DisplayRole).isValid());
        QCOMPARE(model.rowCount(model.index(0)), 0);
    }
};

QTEST_MAIN(TstTimeline)
#include "tst_timeline.moc"
