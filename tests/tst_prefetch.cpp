#include <QtTest>

#include "rendering/FrameRenderer.h"

using namespace flippad;

namespace {

AnimationSettings canvas()
{
    AnimationSettings s;
    s.canvasWidth = 480;
    s.canvasHeight = 270;
    return s;
}

CelPtr heavyContent(AnimationDocument& doc, QRandomGenerator& rng, int strokes)
{
    QList<Stroke> list;
    for (int i = 0; i < strokes; ++i) {
        Stroke s;
        s.id = doc.allocateStrokeId();
        s.brush.width = float(2 + rng.bounded(10));
        s.brush.color = QColor::fromRgb(rng.bounded(256), rng.bounded(256), rng.bounded(256));
        double x = 40 + rng.bounded(400), y = 30 + rng.bounded(200);
        for (int k = 0; k < 25; ++k) {
            x += rng.bounded(21) - 10;
            y += rng.bounded(21) - 10;
            s.points.append(StrokePoint{float(x), float(y), 0.4f + 0.6f * float(rng.generateDouble())});
        }
        list.append(std::move(s));
    }
    return CelContent::create(doc.allocateContentId(), std::move(list));
}

struct Rig {
    AnimationDocument doc;
    std::unique_ptr<DrawingEngine> engine;
    std::unique_ptr<FrameRenderer> renderer;

    Rig(int frames, int strokes, quint32 seed = 1)
        : doc(canvas(), frames)
    {
        QRandomGenerator rng(seed);
        for (int f = 0; f < frames; ++f)
            for (int l = 1; l < 3; ++l)
                doc.setCel(doc.frameAt(f).id(), doc.layerAt(l).id, heavyContent(doc, rng, strokes));
        engine = std::make_unique<DrawingEngine>(&doc);
        renderer = std::make_unique<FrameRenderer>(engine.get());
    }
    bool cached(int frame, int layer)
    {
        const CelPtr c = doc.cel(doc.frameAt(frame).id(), doc.layerAt(layer).id);
        return c && engine->cache().has(c->id());
    }
};

} // namespace

class TstPrefetch : public QObject {
    Q_OBJECT
private slots:
    void theNextFramesAreRenderedInTheBackground()
    {
        Rig r(30, 40);
        QCOMPARE(r.engine->cache().entryCount(), 0);
        r.renderer->setPrefetchEnabled(true); // começa a partir do quadro atual (0)
        QVERIFY(r.engine->cache().waitForPrefetch(20000));
        for (int f = 1; f <= 6; ++f)
            for (int l = 1; l < 3; ++l)
                QVERIFY2(r.cached(f, l), qPrintable(QString("quadro %1 camada %2").arg(f).arg(l)));
        QVERIFY(!r.cached(10, 1)); // fora da janela
        QVERIFY(r.engine->cache().prefetchCount() >= 12);
    }

    void backgroundRastersAreIdenticalToSynchronousOnes()
    {
        Rig r(12, 40, 7);
        r.renderer->setPrefetchEnabled(true);
        QVERIFY(r.engine->cache().waitForPrefetch(20000));
        DrawingEngine fresh(&r.doc); // outro motor, cache vazio, tudo síncrono
        FrameRenderer freshRenderer(&fresh);
        for (int f = 0; f < 8; ++f) {
            QVERIFY2(r.renderer->composeFrame(r.doc.frameAt(f).id()) == freshRenderer.composeFrame(r.doc.frameAt(f).id()),
                     qPrintable(QString("quadro %1 diferente").arg(f)));
        }
    }

    void followingTheCurrentFrameKeepsTheWindowFilled()
    {
        Rig r(40, 30);
        r.renderer->setPrefetchEnabled(true);
        for (int i = 1; i <= 25; ++i) {
            r.doc.setCurrentIndex(i); // como a reprodução avançando
            if (i % 5 == 0) {
                QVERIFY(r.engine->cache().waitForPrefetch(20000));
                for (int d = 1; d <= 6 && i + d < 40; ++d)
                    QVERIFY2(r.cached(i + d, 1), qPrintable(QString("à frente de %1: %2").arg(i).arg(i + d)));
            }
        }
    }

    void aJumpDropsStaleRequestsAndFillsTheNewWindow()
    {
        Rig r(60, 80);
        r.renderer->setPrefetchEnabled(true);
        r.doc.setCurrentIndex(40); // salto longe do que estava na fila
        QVERIFY(r.engine->cache().waitForPrefetch(30000));
        for (int f = 41; f <= 46; ++f)
            QVERIFY2(r.cached(f, 2), qPrintable(QString("quadro %1").arg(f)));
        QVERIFY(r.cached(39, 2)); // "atrás": 1 quadro, para o onion skin
    }

    void destroyingWithPendingWorkIsSafe()
    {
        for (int i = 0; i < 15; ++i) {
            Rig r(40, 60, quint32(i + 1));
            r.renderer->setPrefetchEnabled(true); // tarefas na fila/em andamento
            r.doc.setCurrentIndex(10);
        } // a destruição espera as tarefas: não pode travar nem acessar memória liberada
        QVERIFY(true);
    }

    void almostFullCachesAreNotFilledByPrefetch()
    {
        Rig r(30, 40);
        r.engine->cache().setBudgetBytes(60'000); // minúsculo
        r.renderer->setPrefetchEnabled(true);
        QVERIFY(r.engine->cache().waitForPrefetch(20000));
        QVERIFY(r.engine->cache().bytesUsed() <= 60'000 + 400'000); // nunca explode (no máximo um raster além do teto)
        QVERIFY(r.engine->cache().prefetchCount() < 60);            // parou de pré-carregar ao encher
    }

    void disablingStopsFurtherPrefetch()
    {
        Rig r(30, 30);
        r.renderer->setPrefetchEnabled(true);
        QVERIFY(r.engine->cache().waitForPrefetch(20000));
        const quint64 before = r.engine->cache().prefetchCount();
        r.renderer->setPrefetchEnabled(false);
        r.doc.setCurrentIndex(20);
        QVERIFY(r.engine->cache().waitForPrefetch(20000));
        QCOMPARE(r.engine->cache().prefetchCount(), before);
    }

    // Estresse: a thread da interface desenha, troca de quadro e lê rasters enquanto a pré-carga roda.
    void editingWhilePrefetchRunsStaysConsistent()
    {
        Rig r(30, 25, 11);
        r.renderer->setPrefetchEnabled(true);
        QObject::connect(r.engine.get(), &DrawingEngine::strokeFinished, &r.doc,
                         [&](quint64 f, quint64 l, const CelPtr&, const CelPtr& after) { r.doc.setCel(f, l, after); });
        QRandomGenerator rng(99);
        QElapsedTimer timer;
        timer.start();
        int strokes = 0;
        while (timer.elapsed() < 2500) {
            r.doc.setCurrentIndex(rng.bounded(30));
            r.doc.setCurrentLayerIndex(1 + rng.bounded(2));
            InputSample s;
            s.position = QPointF(40 + rng.bounded(400), 30 + rng.bounded(200));
            r.engine->setWidth(float(3 + rng.bounded(12)));
            r.engine->beginStroke(s);
            for (int k = 0; k < 10; ++k) {
                s.position += QPointF(rng.bounded(21) - 10, rng.bounded(21) - 10);
                r.engine->addSample(s);
            }
            r.engine->endStroke();
            ++strokes;
            r.renderer->composeFrame(r.doc.currentFrameId()); // leitura concorrente com a pré-carga
            QCoreApplication::processEvents();
        }
        QVERIFY(strokes > 20);
        QVERIFY(r.engine->cache().waitForPrefetch(30000));

        DrawingEngine fresh(&r.doc); // referência: cache vazio, tudo refeito dos traços
        FrameRenderer freshRenderer(&fresh);
        for (int f = 0; f < r.doc.frameCount(); ++f) {
            QVERIFY2(r.renderer->composeFrame(r.doc.frameAt(f).id()) == freshRenderer.composeFrame(r.doc.frameAt(f).id()),
                     qPrintable(QString("quadro %1 incoerente com o cache").arg(f)));
        }
        qInfo() << "traços desenhados com a pré-carga ativa:" << strokes << "| rasters pré-carregados:" << r.engine->cache().prefetchCount();
    }
};

QTEST_MAIN(TstPrefetch)
#include "tst_prefetch.moc"
