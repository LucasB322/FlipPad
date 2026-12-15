// BACKSTAGE no motor (sem QML): desenhar fora do Stage, preservar o que está fora, recortar só na saída, mover desenhos
// pela borda, limites de memória, a camada ao vivo esparsa e a pintura em coordenadas do quadro.
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtTest>

#include "drawing/Paper.h"
#include "history/Commands.h"
#include "history/UndoStack.h"
#include "persistence/ProjectSerializer.h"
#include "rendering/FrameRenderer.h"
#include "stage/WorkspaceLimits.h"

using namespace flippad;

namespace {

AnimationSettings smallStage()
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

struct Rig {
    AnimationDocument doc{smallStage(), 3};
    DrawingEngine engine{&doc};
    FrameRenderer renderer{&engine};

    explicit Rig(double expansion = 1.0)
    {
        QObject::connect(&engine, &DrawingEngine::strokeFinished, &doc,
                         [this](quint64 f, quint64 l, const CelPtr&, const CelPtr& after) { doc.setCel(f, l, after); });
        engine.setWidth(8);
        engine.setWorkspaceRect(workspace(expansion));
    }
    static QRect workspace(double expansion)
    {
        WorkspaceLimits l;
        l.expansion = expansion;
        return l.workspaceFor(QSize(200, 100));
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
    CelPtr cel() const { return doc.cel(doc.currentFrameId(), doc.currentLayerId()); }
    QImage stageImage() { return renderer.composeFrame(doc.currentFrameId(), false); }
};

bool hasInk(const QImage& img, QRect area)
{
    for (int y = area.top(); y <= area.bottom(); ++y)
        for (int x = area.left(); x <= area.right(); ++x)
            if (qAlpha(img.pixel(x, y)) != 0)
                return true;
    return false;
}

// Há algo além do papel (tinta) na área? Útil quando a imagem inclui o papel do Stage.
bool hasInkOverPaper(const QImage& img, QRect area)
{
    for (int y = area.top(); y <= area.bottom(); ++y)
        for (int x = area.left(); x <= area.right(); ++x)
            if (qAlpha(img.pixel(x, y)) != 0 && img.pixel(x, y) != paperColor().rgba())
                return true;
    return false;
}

// Imagem do tamanho de `area` com o raster da célula (para comparar pixels além do Stage).
QImage renderArea(DrawingEngine& e, const CelPtr& cel, QRect area)
{
    QImage out(area.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    const CelRaster r = e.cache().raster(*cel);
    if (!r.isNull()) {
        QPainter p(&out);
        p.drawImage(r.origin - area.topLeft(), r.image);
    }
    return out;
}

} // namespace

class TstBackstage : public QObject {
    Q_OBJECT
private slots:
    void withoutBackstageTheWorkspaceIsTheStageAndNothingChanged()
    {
        Rig r(0.0);
        QCOMPARE(r.engine.workspaceRect(), r.engine.stageRect());
        r.line({-50, 50}, {120, 50}); // cruza a borda esquerda
        QVERIFY(r.engine.stageRect().contains(r.engine.cache().raster(*r.cel()).rect())); // só o que está no Stage existe
        QVERIFY(hasInk(r.stageImage(), QRect(0, 45, 100, 10)));
    }

    void drawingOutsideTheStageIsPreservedAndLivesInTheBackstage()
    {
        Rig r;
        QCOMPARE(r.engine.workspaceRect(), QRect(-200, -100, 600, 300));
        r.line({-150, -50}, {-60, -50}); // inteiro fora do quadro
        QVERIFY(r.cel());
        QCOMPARE(r.cel()->strokeCount(), qsizetype(1));
        const QList<StrokePoint>& pts = r.cel()->strokes().first().points;
        QVERIFY(pts.first().x < 0 && pts.first().y < 0); // as coordenadas negativas foram guardadas como estão
        const CelRaster raster = r.engine.celRaster(r.doc.currentFrameId(), r.doc.currentLayerId());
        QVERIFY(raster.rect().left() < 0 && raster.rect().top() < 0); // o desenho existe no Backstage
        QVERIFY(!hasInk(r.stageImage(), QRect(0, 0, 200, 100)));      // e não aparece na imagem do Stage
    }

    void aStrokeCrossingTheBorderIsClippedOnlyInTheStageImageAndItsInsideIsIdentical()
    {
        Rig withBackstage;
        withBackstage.line({-50, 50}, {110, 50});
        Rig without(0.0);
        without.line({-50, 50}, {110, 50});
        QVERIFY2(withBackstage.stageImage() == without.stageImage(), "o Backstage alterou os pixels do Stage");
        QVERIFY(hasInk(withBackstage.stageImage(), QRect(0, 46, 2, 8)));       // a tinta vai até a borda esquerda...
        QVERIFY(!hasInk(withBackstage.stageImage(), QRect(150, 0, 50, 100)));  // ...e termina onde o traço termina
        QVERIFY(withBackstage.engine.cache().raster(*withBackstage.cel()).rect().left() < 0); // a parte de fora existe
        QVERIFY(without.engine.cache().raster(*without.cel()).rect().left() >= 0);
    }

    void disablingTheBackstageHidesButNeverDeletesTheContent()
    {
        Rig r;
        r.line({-150, 30}, {-40, 30});
        const CelPtr cel = r.cel();
        const QList<Stroke> before = cel->strokes();
        const QImage backstagePixels = renderArea(r.engine, cel, r.engine.workspaceRect());
        QVERIFY(hasInk(backstagePixels, QRect(0, 0, backstagePixels.width(), backstagePixels.height())));
        r.engine.setWorkspaceRect(r.engine.stageRect()); // desliga o Backstage
        QVERIFY(r.engine.cache().raster(*cel).isNull());  // invisível (fora da área de trabalho)
        QCOMPARE(r.cel()->strokes(), before);             // mas intacto no projeto
        r.engine.setWorkspaceRect(Rig::workspace(1.0));   // liga de novo
        QVERIFY(renderArea(r.engine, cel, r.engine.workspaceRect()) == backstagePixels); // reaparece idêntico
    }

    void inputBeyondTheWorkspaceIsClampedToItsEdge()
    {
        Rig r;
        const QRect ws = r.engine.workspaceRect();
        r.engine.beginStroke(sample(-100000, 50));
        r.engine.addSample(sample(100000, 100000));
        r.engine.addSample(sample(0, -100000));
        QVERIFY(r.engine.isStroking());
        for (const StrokePoint& p : r.engine.liveStroke().points) {
            QVERIFY(p.x >= ws.left() && p.x <= ws.right() + 1);
            QVERIFY(p.y >= ws.top() && p.y <= ws.bottom() + 1);
        }
        QCOMPARE(r.engine.liveStroke().points.first().x, float(ws.left()));
        r.engine.endStroke();
        QVERIFY(ws.adjusted(-8, -8, 8, 8).contains(r.cel()->bounds())); // a caixa fica na área (+ espessura do pincel)
    }

    void theLiveImageIsSparseAndGrowsWithTheStroke()
    {
        Rig huge(4.0); // área de trabalho enorme
        const QRect ws = huge.engine.workspaceRect();
        QVERIFY(qint64(ws.width()) * ws.height() > 20 * 200 * 100);
        huge.engine.beginStroke(sample(40, 40));
        const QRect first = huge.engine.liveRasterRect();
        QVERIFY(first.width() < 40 && first.height() < 40); // só o ponto inicial: nada de buffer do tamanho da área
        for (int i = 1; i <= 60; ++i)
            huge.engine.addSample(sample(40 + i * 10, 40 + (i % 2) * 6));
        const QRect grown = huge.engine.liveRasterRect();
        QVERIFY(grown.contains(first) && grown.width() >= 600);
        QVERIFY(qint64(grown.width()) * grown.height() < qint64(ws.width()) * ws.height() / 10);
        huge.engine.endStroke();
        QCOMPARE(huge.engine.liveRasterRect(), QRect()); // fora do traço não há imagem ao vivo
        QCOMPARE(huge.engine.cache().raster(*huge.cel()).rect(), huge.cel()->bounds().intersected(ws));
    }

    void penDownCostDoesNotDependOnTheWorkspaceSize()
    {
        QSize sizeSmall, sizeHuge;
        for (double e : {0.0, 4.0}) {
            Rig r(e);
            r.engine.beginStroke(sample(100, 50));
            (e == 0.0 ? sizeSmall : sizeHuge) = r.engine.liveRasterRect().size();
        }
        QCOMPARE(sizeSmall, sizeHuge); // a imagem ao vivo é do tamanho do traço, não da área de trabalho
    }

    void sparseLiveDrawingEqualsAFullReplayForRandomScenes()
    {
        QRandomGenerator rng(2026);
        for (int scene = 0; scene < 25; ++scene) {
            Rig r(1.0 + (scene % 3));
            const QRect ws = r.engine.workspaceRect();
            for (int s = 0; s < 6; ++s) {
                r.engine.setWidth(float(2 + rng.bounded(24)));
                r.engine.setTool(s % 4 == 3 ? ToolType::Eraser : ToolType::Brush);
                r.engine.beginStroke(sample(ws.left() + rng.bounded(ws.width()), ws.top() + rng.bounded(ws.height())));
                const int n = 3 + int(rng.bounded(30u));
                for (int k = 0; k < n; ++k)
                    r.engine.addSample(sample(ws.left() + rng.bounded(ws.width()), ws.top() + rng.bounded(ws.height())));
                r.engine.endStroke();
            }
            const CelPtr cel = r.cel();
            QVERIFY(cel);
            const QImage live = renderArea(r.engine, cel, ws); // o que o cache guardou ao soltar cada traço
            r.engine.cache().clear();                           // refaz tudo do zero a partir dos traços
            const QImage replay = renderArea(r.engine, cel, ws);
            QVERIFY2(live == replay, qPrintable(QStringLiteral("cena %1: o desenho ao vivo difere do replay").arg(scene)));
        }
    }

    void movingADrawingAcrossTheBorderKeepsItAndUndoRestoresIt()
    {
        Rig r;
        UndoStack undo;
        r.line({20, 50}, {80, 50});
        const CelPtr before = r.cel();
        const QRect beforeBounds = before->bounds();
        const QPoint delta(-250, -40); // para o Backstage (esquerda e acima)
        const CelPtr after = before->translated(r.doc.allocateContentId(), delta, [&] { return r.doc.allocateStrokeId(); });
        QCOMPARE(after->strokeCount(), before->strokeCount());
        QCOMPARE(after->bounds(), beforeBounds.translated(delta));
        QVERIFY(after->strokes().first().id != before->strokes().first().id); // traços copiados ganham ids novos
        QCOMPARE(before->strokes().first().points.first().x, 20.f);           // o original não mudou
        undo.push(std::make_unique<SetCelCommand>(&r.doc, r.doc.currentFrameId(), r.doc.currentLayerId(), before, after,
                                                  QStringLiteral("Mover desenho")));
        QCOMPARE(r.cel().get(), after.get());
        QVERIFY(!hasInk(r.stageImage(), QRect(0, 0, 200, 100)));    // saiu do Stage: a exportação fica vazia...
        QVERIFY(r.engine.cache().raster(*after).rect().left() < 0); // ...mas continua no Backstage
        undo.undo();
        QCOMPARE(r.cel().get(), before.get()); // desfazer = trocar o ponteiro de volta
        QVERIFY(hasInk(r.stageImage(), QRect(10, 40, 80, 20)));
        undo.redo();
        QCOMPARE(r.cel().get(), after.get());
    }

    void movingOutAndBackRestoresTheExactPixels()
    {
        Rig r;
        r.line({30, 40}, {90, 60});
        const CelPtr original = r.cel();
        const QImage pixels = renderArea(r.engine, original, r.engine.workspaceRect());
        const QPoint delta(-300, 70);
        auto ids = [&] { return r.doc.allocateStrokeId(); };
        const CelPtr out = original->translated(r.doc.allocateContentId(), delta, ids);
        const CelPtr back = out->translated(r.doc.allocateContentId(), -delta, ids);
        QVERIFY2(renderArea(r.engine, back, r.engine.workspaceRect()) == pixels, "ida e volta pela borda mudou os pixels");
        QCOMPARE(back->strokes().first().points, original->strokes().first().points);
    }

    void backstageCoordinatesSurviveSavingAndReopeningExactly()
    {
        Rig r;
        r.line({-120, 30}, {-20, 80}); // Backstage
        r.line({150, 20}, {330, 95});  // cruza a borda direita
        r.line({-60, 60}, {260, 60});  // atravessa o Stage inteiro
        const CelPtr cel = r.cel();
        QTemporaryDir dir;
        const QString path = dir.filePath("backstage.flippad.json");
        QString error;
        QVERIFY2(ProjectSerializer::save(r.doc, path, &error), qPrintable(error));
        const LoadResult back = ProjectSerializer::load(path);
        QVERIFY2(back.ok(), qPrintable(back.error));
        const CelPtr loaded = back.document->cel(back.document->currentFrameId(), back.document->currentLayerId());
        QVERIFY(loaded);
        QCOMPARE(loaded->strokes(), cel->strokes()); // todos os pontos, inclusive negativos e além do Stage, idênticos
        QCOMPARE(loaded->bounds(), cel->bounds());
    }

    void changingTheWorkspaceRebuildsRastersConsistently()
    {
        Rig r;
        r.line({-150, 20}, {260, 80});
        const CelPtr cel = r.cel();
        const QRect big = r.engine.cache().raster(*cel).rect();
        QVERIFY(big.left() < 0 && big.right() >= 200);
        r.engine.setWorkspaceRect(QRect(-20, -10, 240, 120)); // área menor
        QVERIFY(QRect(-20, -10, 240, 120).contains(r.engine.cache().raster(*cel).rect()));
        QCOMPARE(r.cel().get(), cel.get()); // o conteúdo é o mesmo objeto
        r.engine.setWorkspaceRect(Rig::workspace(1.0));
        QCOMPARE(r.engine.cache().raster(*cel).rect(), big); // voltou ao tamanho de antes
    }

    void memoryIsBoundedByTheWorkspaceNotByTheContent()
    {
        Rig r;
        Stroke far;
        far.id = r.doc.allocateStrokeId();
        far.brush.width = 20;
        far.points = {StrokePoint{-90000, -90000, 1}, StrokePoint{90000, 90000, 1}}; // absurdamente longe
        Stroke near;
        near.id = r.doc.allocateStrokeId();
        near.brush.width = 10;
        near.points = {StrokePoint{10, 10, 1}, StrokePoint{150, 80, 1}};
        const CelPtr cel = CelContent::create(r.doc.allocateContentId(), {far, near});
        const CelRaster raster = r.engine.cache().raster(*cel);
        QVERIFY(r.engine.workspaceRect().contains(raster.rect())); // recortado pela área de trabalho
        QVERIFY(raster.image.sizeInBytes() <= qint64(600) * 300 * 4);
        QVERIFY(r.engine.cache().bytesUsed() <= qint64(600) * 300 * 4);
    }

    // ------------------------------------------------------------------------------------------ pintura da vista
    void paintStageAtActualSizeMatchesTheExportInsideTheStageAndShowsTheBackstageAround()
    {
        Rig r;
        r.line({-120, 40}, {150, 60});   // cruza a borda esquerda
        r.line({60, -70}, {90, 160});    // cruza o topo e a base
        r.line({-150, -80}, {-60, -40}); // só no Backstage
        const QRect ws = r.engine.workspaceRect();
        QImage view(ws.size(), QImage::Format_ARGB32_Premultiplied);
        view.fill(Qt::transparent);
        {
            QPainter p(&view);
            p.translate(-ws.topLeft()); // quadro -> imagem, 1 para 1
            r.renderer.paintStage(p, CompositeOptions{}, QRectF(ws));
        }
        const QImage exported = r.renderer.composeFrame(r.doc.currentFrameId(), true);
        QVERIFY2(view.copy(QRect(-ws.left(), -ws.top(), 200, 100)) == exported,
                 "a vista no tamanho real deve ser idêntica à exportação dentro do Stage");
        QCOMPARE(view.pixelColor(10, 10).alpha(), 0);   // (-190,-90): vazio, sem papel
        QVERIFY(hasInk(view, QRect(50, 20, 100, 70)));  // o traço só do Backstage (-150..-60, -80..-40)
    }

    void paintStageHonorsTheClipAndMovesOnlyThePreviewedLayer()
    {
        Rig r;
        r.line({20, 30}, {120, 30});
        const QRect ws = r.engine.workspaceRect();
        const auto render = [&](CompositeOptions o, QRectF clip) {
            QImage img(ws.size(), QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            QPainter p(&img);
            p.translate(-ws.topLeft());
            r.renderer.paintStage(p, o, clip);
            return img;
        };
        const QImage full = render(CompositeOptions{}, QRectF(ws));
        const QImage clipped = render(CompositeOptions{}, QRectF(0, 0, 50, 100));
        QCOMPARE(clipped.pixel(-ws.left() + 100, -ws.top() + 50), 0u); // fora do recorte nada é pintado
        QCOMPARE(clipped.pixel(-ws.left() + 10, -ws.top() + 20), full.pixel(-ws.left() + 10, -ws.top() + 20));
        CompositeOptions moved;
        moved.previewLayer = r.doc.currentLayerId();
        moved.previewOffset = QPoint(-300, 0); // pré-visualização: para fora do Stage
        const QImage shifted = render(moved, QRectF(ws));
        const QRect where(-ws.left() + 20, -ws.top() + 26, 100, 8); // onde o traço está (x 20..120, y ~30)
        const QRect moves(-ws.left() - 280, -ws.top() + 26, 100, 8); // para onde a pré-visualização o leva
        QVERIFY(hasInkOverPaper(full, where) && !hasInkOverPaper(full, moves));
        QVERIFY2(!hasInkOverPaper(shifted, where) && hasInkOverPaper(shifted, moves), "a camada em pré-visualização deve aparecer deslocada");
        QCOMPARE(shifted.pixel(-ws.left() + 150, -ws.top() + 80), full.pixel(-ws.left() + 150, -ws.top() + 80)); // papel no lugar
        QCOMPARE(r.cel()->bounds().left(), 13); // a pré-visualização nunca altera o conteúdo (20 - 4 - 3)
    }

    void theGridIsDrawnOnlyInsideTheStage()
    {
        Rig r;
        const QRect ws = r.engine.workspaceRect();
        QImage img(ws.size(), QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        CompositeOptions o;
        o.gridVisible = true;
        o.gridSpacing = 25;
        {
            QPainter p(&img);
            p.translate(-ws.topLeft());
            r.renderer.paintStage(p, o, QRectF(ws));
        }
        QVERIFY(img.pixel(-ws.left() + 50, -ws.top() + 50) != paperColor().rgba()); // linha da grade no Stage
        QCOMPARE(qAlpha(img.pixel(-ws.left() - 25, -ws.top() + 50)), 0);            // nada fora
        QCOMPARE(qAlpha(img.pixel(-ws.left() + 50, -ws.top() - 25)), 0);
    }
};

QTEST_MAIN(TstBackstage)
#include "tst_backstage.moc"
