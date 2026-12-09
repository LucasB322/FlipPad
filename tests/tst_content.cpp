#include <atomic>
#include <thread>
#include <vector>

#include <QtTest>

#include "domain/CelContent.h"
#include "drawing/StrokeRasterizer.h"

using namespace flippad;

namespace {

Stroke randomStroke(QRandomGenerator& rng, int id, int canvasW = 300, int canvasH = 200)
{
    Stroke s;
    s.id = StrokeId(id);
    s.brush.width = float(1 + rng.bounded(60));
    s.brush.color = QColor::fromRgb(rng.bounded(256), rng.bounded(256), rng.bounded(256));
    s.brush.tool = (id % 9 == 8) ? ToolType::Eraser : ToolType::Brush;
    s.brush.pressureSensitive = (id % 2) == 0;
    double x = rng.bounded(canvasW), y = rng.bounded(canvasH);
    const int n = 1 + rng.bounded(30);
    for (int i = 0; i < n; ++i) {
        x += rng.bounded(41) - 20;
        y += rng.bounded(41) - 20;
        s.points.append(StrokePoint{float(x), float(y), float(rng.generateDouble())});
    }
    return s;
}

} // namespace

class TstContent : public QObject {
    Q_OBJECT
private slots:
    void aChainOfVersionsKeepsEveryOldVersionIntact()
    {
        QRandomGenerator rng(1);
        QList<CelPtr> versions;
        QList<Stroke> expected;
        CelPtr cur = CelContent::create(1, {});
        versions << cur;
        for (int i = 0; i < 200; ++i) { // atravessa várias compactações (a cada 64 versões)
            Stroke s = randomStroke(rng, i + 1);
            expected << s;
            cur = cur->withStroke(ContentId(i + 2), s);
            versions << cur;
            QVERIFY(cur->chainDepth() < CelContent::kMaxChainDepth);
            QVERIFY(cur->hasLast());
            QCOMPARE(cur->parentId(), ContentId(i + 1));
        }
        // cada versão enxerga exatamente os traços do seu tempo, mesmo materializada fora de ordem
        for (int i : {200, 0, 130, 64, 63, 65, 1, 199, 128}) {
            QCOMPARE(versions[i]->strokeCount(), qsizetype(i));
            QCOMPARE(versions[i]->strokes(), expected.mid(0, i));
        }
    }

    void versionsAreSmallUntilTheFullListIsRequested()
    {
        QRandomGenerator rng(2);
        CelPtr cur = CelContent::create(1, {});
        for (int i = 0; i < 40; ++i)
            cur = cur->withStroke(ContentId(i + 2), randomStroke(rng, i + 1));
        QVERIFY(!cur->isMaterialized()); // só um ponteiro + o último traço
        QCOMPARE(cur->strokes().size(), 40);
        QVERIFY(cur->isMaterialized());
    }

    void compactionDropsTheAncestorSoOldHistoryCanBeFreed()
    {
        QRandomGenerator rng(3);
        std::weak_ptr<const CelContent> first;
        CelPtr cur = CelContent::create(1, {});
        first = cur;
        for (int i = 0; i < CelContent::kMaxChainDepth + 5; ++i)
            cur = cur->withStroke(ContentId(i + 2), randomStroke(rng, i + 1));
        QVERIFY(first.expired()); // nada aponta para a primeira versão: a memória foi liberada
        QCOMPARE(cur->strokes().size(), CelContent::kMaxChainDepth + 5);
    }

    void boundsAlwaysCoverEveryPaintedPixel()
    {
        QRandomGenerator rng(4);
        for (int round = 0; round < 40; ++round) {
            QList<Stroke> strokes;
            for (int i = 0; i < 1 + rng.bounded(6); ++i)
                strokes << randomStroke(rng, round * 10 + i);
            const CelPtr c = CelContent::create(1, strokes);
            QImage img(300, 200, QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            StrokeRasterizer::replay(img, c->strokes());
            QRect painted;
            for (int y = 0; y < img.height(); ++y)
                for (int x = 0; x < img.width(); ++x)
                    if (qAlpha(img.pixel(x, y)) != 0)
                        painted = painted.united(QRect(x, y, 1, 1));
            if (painted.isNull())
                continue;
            QVERIFY2(c->bounds().contains(painted),
                     qPrintable(QString("rodada %1: pintado %2,%3 %4x%5 fora de %6,%7 %8x%9").arg(round)
                                    .arg(painted.x()).arg(painted.y()).arg(painted.width()).arg(painted.height())
                                    .arg(c->bounds().x()).arg(c->bounds().y()).arg(c->bounds().width()).arg(c->bounds().height())));
        }
    }

    void boundsGrowByUnionAndEmptyContentHasNone()
    {
        QVERIFY(CelContent::create(1, {})->bounds().isNull());
        Stroke a, b;
        a.brush.width = 4;
        a.points = {StrokePoint{10, 10}, StrokePoint{20, 20}};
        b.brush.width = 4;
        b.points = {StrokePoint{100, 100}};
        const CelPtr c1 = CelContent::create(1, {a});
        const CelPtr c2 = c1->withStroke(2, b);
        QVERIFY(c2->bounds().contains(c1->bounds()));
        QVERIFY(c2->bounds().contains(QPoint(100, 100)));
        QVERIFY(!c1->bounds().contains(QPoint(100, 100))); // a versão antiga não muda
    }

    void materializingFromManyThreadsAtOnceIsSafe()
    {
        QRandomGenerator rng(5);
        CelPtr cur = CelContent::create(1, {});
        QList<Stroke> expected;
        for (int i = 0; i < 60; ++i) {
            Stroke s = randomStroke(rng, i + 1);
            expected << s;
            cur = cur->withStroke(ContentId(i + 2), s);
        }
        std::vector<std::thread> threads;
        std::atomic<int> wrong{0};
        for (int t = 0; t < 8; ++t) {
            threads.emplace_back([&] {
                for (int k = 0; k < 200; ++k)
                    if (cur->strokes() != expected)
                        ++wrong;
            });
        }
        for (auto& t : threads)
            t.join();
        QCOMPARE(wrong.load(), 0);
    }
};

QTEST_MAIN(TstContent)
#include "tst_content.moc"
