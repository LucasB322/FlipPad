// EXPORTAÇÃO: só a região do Stage entra na imagem final; o Backstage fica no projeto editável e nunca aparece.
#include <thread>

#include <QDir>
#include <QTemporaryDir>
#include <QtTest>

#include "drawing/Paper.h"
#include "export/FrameExporter.h"
#include "persistence/ProjectSerializer.h"
#include "rendering/FrameRenderer.h"
#include "stage/WorkspaceLimits.h"

using namespace flippad;

namespace {

AnimationSettings stageOf(QSize size)
{
    AnimationSettings s;
    s.canvasWidth = size.width();
    s.canvasHeight = size.height();
    s.framesPerSecond = 12;
    return s;
}

InputSample sample(double x, double y)
{
    InputSample s;
    s.position = QPointF(x, y);
    return s;
}

struct Rig {
    AnimationDocument doc;
    DrawingEngine engine;
    FrameRenderer renderer;

    explicit Rig(double expansion = 1.0, QSize canvas = QSize(200, 100))
        : doc(stageOf(canvas), 3)
        , engine(&doc)
        , renderer(&engine)
    {
        QObject::connect(&engine, &DrawingEngine::strokeFinished, &doc,
                         [this](quint64 f, quint64 l, const CelPtr&, const CelPtr& after) { doc.setCel(f, l, after); });
        engine.setWidth(8);
        WorkspaceLimits limits;
        limits.expansion = expansion;
        engine.setWorkspaceRect(limits.workspaceFor(canvas));
    }
    void line(QPointF a, QPointF b, int steps = 8)
    {
        engine.beginStroke(sample(a.x(), a.y()));
        for (int i = 1; i <= steps; ++i) {
            const double t = double(i) / steps;
            engine.addSample(sample(a.x() + (b.x() - a.x()) * t, a.y() + (b.y() - a.y()) * t));
        }
        engine.endStroke();
    }
    OfflineRenderer offline() const { return OfflineRenderer(doc.settings(), doc.scene()); }
};

bool anyInk(const QImage& img)
{
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            if (qAlpha(img.pixel(x, y)) != 0)
                return true;
    return false;
}

QImage paper(QSize size)
{
    QImage p(size, QImage::Format_ARGB32_Premultiplied);
    p.fill(paperColor());
    return p;
}

} // namespace

class TstExport : public QObject {
    Q_OBJECT
private slots:
    void theOfflineRendererMatchesThePreviewCompositionPixelForPixel()
    {
        Rig r(0.0);
        r.engine.setColor(Qt::red);
        r.line({10, 20}, {150, 30});
        r.doc.setCurrentLayerIndex(1);
        r.engine.setColor(Qt::blue);
        r.line({20, 80}, {180, 60});
        r.doc.setCurrentLayerIndex(2);
        r.engine.setColor(Qt::green);
        r.line({100, 5}, {100, 95});
        Layer hidden = r.doc.layerAt(2); // desenha numa camada e depois a esconde
        hidden.visible = false;
        r.doc.updateLayer(hidden.id, hidden);
        Layer faded = r.doc.layerAt(1);
        faded.opacity = 0.4;
        r.doc.updateLayer(faded.id, faded);
        r.doc.setCurrentIndex(1);
        r.doc.setCurrentLayerIndex(0);
        r.line({30, 50}, {170, 50}); // desenho também no quadro 2

        const OfflineRenderer off = r.offline();
        QCOMPARE(off.stageSize(), QSize(200, 100));
        for (int f = 0; f < r.doc.frameCount(); ++f) {
            QVERIFY2(off.render(f, true) == r.renderer.composeFrame(r.doc.frameAt(f).id(), true), qPrintable(QStringLiteral("quadro %1 com papel").arg(f)));
            QVERIFY2(off.render(f, false) == r.renderer.composeFrame(r.doc.frameAt(f).id(), false), qPrintable(QStringLiteral("quadro %1 sem papel").arg(f)));
        }
    }

    void onlyTheStageIsExportedAndTheBackstageNeverAppears()
    {
        // 1) só Backstage: a exportação sai vazia (transparente), mas o projeto guarda o desenho
        Rig onlyBackstage;
        onlyBackstage.line({-150, -60}, {-40, -20});
        onlyBackstage.line({230, 20}, {380, 90});
        onlyBackstage.line({20, 130}, {180, 190});
        QVERIFY(onlyBackstage.doc.cel(onlyBackstage.doc.currentFrameId(), onlyBackstage.doc.currentLayerId()));
        const QImage empty = onlyBackstage.offline().render(0, false);
        QCOMPARE(empty.size(), QSize(200, 100));
        QVERIFY2(!anyInk(empty), "nada do Backstage pode vazar para a imagem exportada");
        QVERIFY(onlyBackstage.offline().render(0, true) == paper(QSize(200, 100)));

        // 2) cruzando a borda: a exportação é exatamente o recorte do Stage de um desenho feito numa tela maior.
        //    Oráculo independente: um projeto cujo canvas é a área de trabalho inteira (600x300), com os mesmos traços
        //    deslocados em (+200,+100); o Stage é o retângulo (200,100)-(399,199) dele.
        Rig crossing;
        Rig oracle(0.0, QSize(600, 300));
        const auto both = [&](QPointF a, QPointF b) {
            crossing.line(a, b);
            oracle.line(a + QPointF(200, 100), b + QPointF(200, 100));
        };
        both({-60, 50}, {120, 50});
        both({150, -40}, {170, 140});
        both({-100, -50}, {260, 150});
        const QImage exported = crossing.offline().render(0, false);
        const QImage expected = oracle.offline().render(0, false).copy(QRect(200, 100, 200, 100));
        QCOMPARE(exported.size(), expected.size());
        QVERIFY2(exported == expected, "a exportação deve ser exatamente o recorte do Stage");
        QVERIFY(anyInk(exported));
    }

    void backstageIsPreservedInTheEditableProjectButNotInTheExport()
    {
        Rig r;
        r.line({-120, 30}, {-20, 80});
        r.line({-60, 60}, {260, 60});
        const QImage before = r.offline().render(0, false);
        QTemporaryDir dir;
        const QString path = dir.filePath("p.flippad.json");
        QString error;
        QVERIFY2(ProjectSerializer::save(r.doc, path, &error), qPrintable(error));
        const LoadResult back = ProjectSerializer::load(path);
        QVERIFY2(back.ok(), qPrintable(back.error));
        const CelPtr cel = back.document->cel(back.document->currentFrameId(), back.document->currentLayerId());
        QVERIFY(cel && cel->bounds().left() < 0 && cel->bounds().right() > 200); // o Backstage continua no projeto
        const OfflineRenderer off(back.document->settings(), back.document->scene());
        QVERIFY(off.render(0, false) == before); // e a exportação é a mesma
        QCOMPARE(off.render(0, false).size(), QSize(200, 100));
    }

    void anExportedPngIsReadableHasTheStageSizeAndHonorsTheTransparentBackground()
    {
        Rig r;
        r.engine.setColor(Qt::red);
        r.line({-50, 50}, {250, 50});
        QTemporaryDir dir;
        const QString withPaper = dir.filePath("sub/pasta/com-papel.png");
        const QString transparent = dir.filePath("transparente.png");
        const OfflineRenderer off = r.offline();
        const ExportResult a = exportFramePng(off, 0, withPaper, false);
        QVERIFY2(a.ok, qPrintable(a.error));
        QCOMPARE(a.files, 1);
        const ExportResult b = exportFramePng(off, 0, transparent, true);
        QVERIFY2(b.ok, qPrintable(b.error));
        const QImage pa(withPaper), pb(transparent);
        QCOMPARE(pa.size(), QSize(200, 100));
        QCOMPARE(pb.size(), QSize(200, 100));
        QCOMPARE(pa.pixelColor(100, 5), paperColor());     // com papel
        QCOMPARE(pb.pixelColor(100, 5).alpha(), 0);        // sem papel
        QCOMPARE(pa.pixelColor(100, 50), QColor(Qt::red)); // a tinta é a mesma
        QCOMPARE(pb.pixelColor(100, 50), QColor(Qt::red));
        QCOMPARE(pb.pixelColor(0, 50), QColor(Qt::red));   // o traço é cortado exatamente na borda do Stage
        QCOMPARE(pb.pixelColor(199, 50), QColor(Qt::red));
        QCOMPARE(QDir(dir.filePath("sub/pasta")).entryList(QDir::Files), QStringList{QStringLiteral("com-papel.png")}); // nada de temporário
    }

    void aSequenceHasOneFilePerTickWithHoldsExpandedOrOnePerFrameWithout()
    {
        Rig r(0.0);
        r.line({10, 10}, {100, 10});
        r.doc.setCurrentIndex(1);
        r.line({10, 40}, {100, 40});
        r.doc.setCurrentIndex(2);
        r.line({10, 70}, {100, 70});
        Scene scene = r.doc.scene();
        scene.frames[0].setHoldCount(1);
        scene.frames[1].setHoldCount(3);
        scene.frames[2].setHoldCount(2);
        const OfflineRenderer off(r.doc.settings(), scene);
        QCOMPARE(off.totalTicks(), 6);

        QTemporaryDir dir;
        ExportOptions options;
        const ExportResult expanded = exportSequencePng(off, dir.filePath("a"), options);
        QVERIFY2(expanded.ok, qPrintable(expanded.error));
        QCOMPARE(expanded.files, 6);
        QCOMPARE(QDir(dir.filePath("a")).entryList(QDir::Files, QDir::Name),
                 (QStringList{"quadro-0001.png", "quadro-0002.png", "quadro-0003.png", "quadro-0004.png", "quadro-0005.png", "quadro-0006.png"}));
        const auto load = [&](int n) { return QImage(dir.filePath(QStringLiteral("a/quadro-%1.png").arg(n, 4, 10, QLatin1Char('0')))); };
        QVERIFY(load(1) != load(2));                       // quadros diferentes
        QVERIFY(load(2) == load(3) && load(3) == load(4)); // o quadro 2 foi segurado 3 ticks
        QVERIFY(load(5) == load(6));
        QVERIFY(load(4) != load(5));

        options.expandHolds = false;
        options.prefix = QStringLiteral("cena");
        const ExportResult plain = exportSequencePng(off, dir.filePath("b"), options);
        QVERIFY(plain.ok);
        QCOMPARE(plain.files, 3);
        QCOMPARE(QDir(dir.filePath("b")).entryList(QDir::Files, QDir::Name), (QStringList{"cena-0001.png", "cena-0002.png", "cena-0003.png"}));
    }

    void progressIsReportedAndCancelRemovesWhatWasWritten()
    {
        Rig r(0.0);
        r.line({10, 10}, {100, 10});
        const OfflineRenderer off = r.offline(); // 3 quadros
        QTemporaryDir dir;
        int last = -1, calls = 0;
        bool monotonic = true;
        const ExportResult ok = exportSequencePng(off, dir.filePath("ok"), ExportOptions{}, [&](int done, int total) {
            monotonic = monotonic && done >= last && total == 3;
            last = done;
            ++calls;
            return true;
        });
        QVERIFY(ok.ok);
        QVERIFY(monotonic);
        QCOMPARE(last, 3);
        QVERIFY(calls >= 3);
        const ExportResult cancelled = exportSequencePng(off, dir.filePath("cancel"), ExportOptions{}, [](int done, int) { return done < 2; });
        QVERIFY(cancelled.cancelled && !cancelled.ok);
        QCOMPARE(cancelled.files, 0);
        QCOMPARE(QDir(dir.filePath("cancel")).entryList(QDir::Files).size(), 0); // nada sobra de uma exportação cancelada
    }

    void errorsAreReportedInPlainPortuguese()
    {
        Rig r(0.0);
        const OfflineRenderer off = r.offline();
        QTemporaryDir dir;
        const ExportResult missing = exportFramePng(off, 99, dir.filePath("x.png"), false);
        QVERIFY(!missing.ok && missing.error.contains("quadro"));
        QFile blocker(dir.filePath("arquivo"));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        const ExportResult bad = exportSequencePng(off, dir.filePath("arquivo/dentro"), ExportOptions{});
        QVERIFY(!bad.ok && bad.error.contains("pasta"));
    }

    void exportingOnAnotherThreadIsIndependentOfLaterEdits()
    {
        Rig r;
        r.line({-40, 20}, {160, 80});
        const QImage expected = r.offline().render(0, false);
        const OfflineRenderer off = r.offline(); // instantâneo imutável
        QTemporaryDir dir;
        ExportResult result;
        std::thread worker([&] { result = exportSequencePng(off, dir.filePath("t"), ExportOptions{}); });
        for (int i = 0; i < 20; ++i) // enquanto isso o usuário continua editando
            r.line({10.0, 10.0 + i}, {190.0, 10.0 + i});
        worker.join();
        QVERIFY2(result.ok, qPrintable(result.error));
        QVERIFY(QImage(result.firstFile).convertToFormat(QImage::Format_ARGB32_Premultiplied) == off.render(0, true));
        QVERIFY(off.render(0, false) == expected); // o instantâneo não viu as edições posteriores
    }
};

QTEST_MAIN(TstExport)
#include "tst_export.moc"
