#include <QtTest>

#include "drawing/ContentRasterCache.h"
#include "drawing/StrokeRenderer.h"
#include "drawing/LruImageCache.h"
#include "drawing/StrokeRasterizer.h"

using namespace flippad;

namespace {
QImage image(int side)
{
    QImage img(side, side, QImage::Format_ARGB32_Premultiplied); // side*side*4 bytes
    img.fill(Qt::red);
    return img;
}
} // namespace

class TstCache : public QObject {
    Q_OBJECT
private slots:
    void lookupHitsAndMisses()
    {
        LruImageCache cache(1'000'000);
        QImage out;
        QVERIFY(!cache.lookup(1, &out));
        cache.insert(1, image(10));
        QVERIFY(cache.lookup(1, &out));
        QCOMPARE(out.size(), QSize(10, 10));
        QCOMPARE(cache.hits(), quint64(1));
        QCOMPARE(cache.misses(), quint64(1));
        QCOMPARE(cache.bytesUsed(), qint64(400));
    }

    void evictsTheLeastRecentlyUsedFirst()
    {
        LruImageCache cache(1000); // cabem 2 imagens de 400 bytes
        cache.insert(1, image(10));
        cache.insert(2, image(10));
        QImage out;
        QVERIFY(cache.lookup(1, &out)); // 1 passa a ser mais recente que 2
        cache.insert(3, image(10));     // estoura o orçamento: sai a 2
        QVERIFY(cache.lookup(1, &out));
        QVERIFY(!cache.lookup(2, &out));
        QVERIFY(cache.lookup(3, &out));
        QVERIFY(cache.bytesUsed() <= 1000);
        QCOMPARE(cache.count(), 2);
    }

    void replacingAKeyUpdatesTheByteCount()
    {
        LruImageCache cache(100000);
        cache.insert(1, image(10));
        cache.insert(1, image(20));
        QCOMPARE(cache.count(), 1);
        QCOMPARE(cache.bytesUsed(), qint64(1600));
    }

    void anEntryLargerThanTheBudgetIsStillKeptAlone()
    {
        LruImageCache cache(100);
        cache.insert(1, image(10)); // 400 bytes > orçamento: a última inserida nunca é descartada
        QImage out;
        QVERIFY(cache.lookup(1, &out));
        cache.insert(2, image(10));
        QCOMPARE(cache.count(), 1);
        QVERIFY(cache.lookup(2, &out));
    }

    void shrinkingTheBudgetEvicts()
    {
        LruImageCache cache(100000);
        for (quint64 k = 1; k <= 5; ++k)
            cache.insert(k, image(10));
        cache.setBudgetBytes(900);
        QVERIFY(cache.bytesUsed() <= 900);
        QVERIFY(cache.count() >= 1 && cache.count() <= 2);
        cache.clear();
        QCOMPARE(cache.bytesUsed(), qint64(0));
        QCOMPARE(cache.count(), 0);
    }

    void contentRasterIsSparseBuiltOnceAndReusedById()
    {
        ContentRasterCache cache(QSize(100, 50));
        Stroke s;
        s.brush.color = Qt::blue;
        s.brush.width = 8;
        s.points = {StrokePoint{10, 25}, StrokePoint{90, 25}};
        const CelPtr content = CelContent::create(7, {s});

        const CelRaster a = cache.raster(*content);
        const CelRaster b = cache.raster(*content);
        QVERIFY(!a.isNull());
        QCOMPARE(a.image.format(), QImage::Format_ARGB32_Premultiplied);
        QVERIFY(a.image.width() < 100 && a.image.height() < 50); // só a área tocada, não o canvas inteiro
        QVERIFY(QRect(QPoint(0, 0), QSize(100, 50)).contains(a.rect()));
        QCOMPARE(cache.fullImage(a).pixelColor(50, 25), QColor(Qt::blue));
        QCOMPARE(cache.fullImage(a).size(), QSize(100, 50));
        QCOMPARE(a.image.cacheKey(), b.image.cacheKey());
        QCOMPARE(cache.renderCount(), quint64(1));
        QCOMPARE(cache.hitCount(), quint64(1));
    }

    void emptyOrOffCanvasContentHasNoRaster()
    {
        ContentRasterCache cache(QSize(100, 50));
        QVERIFY(cache.raster(*CelContent::create(1, {})).isNull());
        Stroke far;
        far.brush.width = 4;
        far.points = {StrokePoint{5000, 5000}, StrokePoint{5100, 5000}};
        QVERIFY(cache.raster(*CelContent::create(2, {far})).isNull());
        QCOMPARE(cache.entryCount(), 0);
        QCOMPARE(cache.bytesUsed(), qint64(0));
    }

    void insertedRastersAreServedWithoutRendering()
    {
        ContentRasterCache cache(QSize(100, 50));
        Stroke s;
        s.brush.width = 4;
        s.points = {StrokePoint{10, 10}, StrokePoint{20, 10}};
        const CelPtr content = CelContent::create(9, {s});
        QImage ready = cache.blankImage();
        ready.fill(Qt::green);
        cache.insert(9, CelRaster{ready, QPoint(0, 0)});
        QVERIFY(cache.has(9));
        QCOMPARE(cache.raster(*content).image.pixelColor(1, 1), QColor(Qt::green));
        QCOMPARE(cache.renderCount(), quint64(0));
    }

    void demotedEntriesAreEvictedFirstAndStillRebuildable()
    {
        ContentRasterCache cache(QSize(100, 50));
        const auto make = [](ContentId id, float x) {
            Stroke s;
            s.brush.width = 6;
            s.points = {StrokePoint{x, 10}, StrokePoint{x, 40}};
            return CelContent::create(id, {s});
        };
        const CelPtr a = make(1, 10), b = make(2, 30), c = make(3, 50);
        const qint64 one = cache.raster(*a).image.sizeInBytes();
        cache.raster(*b);
        cache.setBudgetBytes(2 * one + 64);
        cache.demote(1); // "a" foi superada: sai primeiro, mesmo sendo a mais antiga ou não
        cache.raster(*c);
        QVERIFY(!cache.has(1));
        QVERIFY(cache.has(2) && cache.has(3));
        QCOMPARE(cache.fullImage(cache.raster(*a)).pixelColor(10, 25), QColor(0x1b, 0x1b, 0x1b)); // reconstruída dos traços
    }

    void supersededVersionsUseABoundedAmountOfMemory()
    {
        LruImageCache cache(100'000'000);
        cache.setStaleBudgetBytes(2000); // cabem 5 imagens de 400 bytes superadas
        for (quint64 k = 1; k <= 20; ++k) {
            cache.insert(k, image(10));
            cache.demote(k);
            QVERIFY(cache.staleBytes() <= 2000);
        }
        QCOMPARE(cache.count(), 5);
        QImage out;
        QVERIFY(cache.lookup(20, &out)); // usada de novo: deixa de ser "superada"
        QCOMPARE(cache.staleBytes(), qint64(1600));
        QVERIFY(!cache.lookup(1, &out)); // as mais antigas saíram primeiro
    }

    void derivingFromThePreviousVersionGivesTheSamePixelsAsAFullReplay()
    {
        ContentRasterCache cache(QSize(200, 100));
        QRandomGenerator rng(3);
        CelPtr current = CelContent::create(1, {});
        QImage expected = cache.blankImage();
        for (int i = 0; i < 30; ++i) {
            Stroke s;
            s.id = i + 1;
            s.brush.color = QColor::fromRgb(rng.bounded(256), rng.bounded(256), rng.bounded(256));
            s.brush.width = float(2 + rng.bounded(14));
            s.brush.tool = (i % 7 == 6) ? ToolType::Eraser : ToolType::Brush;
            double x = 20 + rng.bounded(150), y = 20 + rng.bounded(60);
            for (int k = 0; k < 12; ++k) {
                x += rng.bounded(21) - 10;
                y += rng.bounded(21) - 10;
                s.points.append(StrokePoint{float(x), float(y), 0.4f + 0.6f * float(rng.generateDouble())});
            }
            current = current->withStroke(ContentId(i + 2), s);
            cache.raster(*current); // cada versão deriva da anterior (que acabou de ser guardada)
        }
        QVERIFY(cache.deriveCount() >= 25);
        StrokeRenderer::replayAt(expected, QPoint(0, 0), current->strokes()); // o refazer oficial (fase 3: ladrilhos canônicos)
        QVERIFY(cache.fullImage(cache.raster(*current)) == expected);
        QImage old = cache.blankImage(); // o caminho direto de antes: a mesma imagem, a menos de arredondamento
        StrokeRasterizer::replay(old, current->strokes());
        int worst = 0, changed = 0, inked = 0;
        for (int y = 0; y < old.height(); ++y)
            for (int x = 0; x < old.width(); ++x) {
                const QRgb a = old.pixel(x, y), b = expected.pixel(x, y);
                const int d = qMax(qMax(qAbs(qRed(a) - qRed(b)), qAbs(qGreen(a) - qGreen(b))), qMax(qAbs(qBlue(a) - qBlue(b)), qAbs(qAlpha(a) - qAlpha(b))));
                worst = qMax(worst, d);
                changed += d > 0;
                inked += qAlpha(a) > 0;
            }
        // Cada traço arredonda em no máximo 1; com 30 traços sobrepostos o acúmulo medido é pequeno (documentado).
        qInfo("30 traços sobrepostos: diferença máxima %d/255; %d de %d pixels com tinta mudaram", worst, changed, inked);
        QVERIFY2(worst <= 4, qPrintable(QStringLiteral("diferença máxima para o caminho antigo: %1").arg(worst)));
        cache.clear(); // refação completa também tem de dar os mesmos pixels
        QVERIFY(cache.fullImage(cache.raster(*current)) == expected);
    }
};

QTEST_MAIN(TstCache)
#include "tst_cache.moc"
