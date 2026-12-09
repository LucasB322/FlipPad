#include <functional>
#include <QtTest>

#include "drawing/Paper.h"
#include "rendering/FrameRenderer.h"

using namespace flippad;

namespace {

AnimationSettings smallCanvas()
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 100;
    return s;
}

// Cenário de teste: documento 200x100 com as 4 camadas padrão. below = "Cenário", above = "Personagem"
// (a camada atual). put() coloca uma faixa de cor numa célula diretamente (sem passar pelo motor).
struct Rig {
    AnimationDocument doc{smallCanvas(), 3};
    DrawingEngine engine{&doc};
    FrameRenderer renderer{&engine};
    const LayerId below = doc.layerAt(1).id;
    const LayerId above = doc.layerAt(2).id;

    FrameId f(int i) const { return doc.frameAt(i).id(); }

    void put(int frame, LayerId layer, const QColor& color, QPointF a, QPointF b, float width = 20.f)
    {
        Stroke s;
        s.id = doc.allocateStrokeId();
        s.brush.color = color;
        s.brush.width = width;
        s.brush.pressureSensitive = false;
        const QPointF mid((a.x() + b.x()) / 2, (a.y() + b.y()) / 2);
        s.points = {StrokePoint{float(a.x()), float(a.y())}, StrokePoint{float(mid.x()), float(mid.y())},
                    StrokePoint{float(b.x()), float(b.y())}};
        doc.setCel(f(frame), layer, CelContent::create(doc.allocateContentId(), {s}));
    }
    void redBand(int frame, LayerId layer) { put(frame, layer, Qt::red, {20, 50}, {180, 50}); }
    void blueBar(int frame, LayerId layer) { put(frame, layer, Qt::blue, {100, 10}, {100, 90}); }

    void setProps(LayerId id, const std::function<void(Layer&)>& edit)
    {
        Layer p = *doc.layerById(id);
        edit(p);
        doc.updateLayer(id, p);
    }

    QImage canvas(const CompositeOptions& o, QSize size = QSize(200, 100))
    {
        QImage img(size, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        renderer.paintCanvas(p, QRectF(QPointF(0, 0), QSizeF(size)), o);
        return img;
    }
};

void compareClose(const QColor& actual, int r, int g, int b, int tolerance, const char* what)
{
    const bool ok = qAbs(actual.red() - r) <= tolerance && qAbs(actual.green() - g) <= tolerance &&
                    qAbs(actual.blue() - b) <= tolerance;
    QVERIFY2(ok, qPrintable(QString("%1: obtido (%2,%3,%4), esperado (%5,%6,%7)")
                                .arg(what).arg(actual.red()).arg(actual.green()).arg(actual.blue()).arg(r).arg(g).arg(b)));
}

} // namespace

class TstRendering : public QObject {
    Q_OBJECT
private slots:
    // ------------------------------------------------------------ composição de camadas
    void twoVisibleLayersComposeInLayerOrder()
    {
        Rig r;
        r.redBand(0, r.below);
        r.blueBar(0, r.above); // "Personagem" fica acima de "Cenário"
        const QImage img = r.renderer.composeFrame(r.f(0));
        QCOMPARE(img.pixelColor(50, 50), QColor(Qt::red));
        QCOMPARE(img.pixelColor(100, 20), QColor(Qt::blue));
        QCOMPARE(img.pixelColor(100, 50), QColor(Qt::blue)); // cruzamento: a camada de cima vence
        QCOMPARE(img.pixelColor(10, 10), paperColor());

        // Reordenar: o vermelho passa para cima do azul.
        r.doc.moveLayer(1, 3); // "Cenário" vai para o topo
        const QImage swapped = r.renderer.composeFrame(r.f(0));
        QCOMPARE(swapped.pixelColor(100, 50), QColor(Qt::red));
        QCOMPARE(swapped.pixelColor(100, 20), QColor(Qt::blue)); // fora do cruzamento nada muda
        QCOMPARE(swapped.pixelColor(50, 50), QColor(Qt::red));
    }

    void hiddenLayersAreSkipped()
    {
        Rig r;
        r.redBand(0, r.below);
        r.blueBar(0, r.above);
        r.setProps(r.above, [](Layer& l) { l.visible = false; });
        QImage img = r.renderer.composeFrame(r.f(0));
        QCOMPARE(img.pixelColor(100, 50), QColor(Qt::red));
        QCOMPARE(img.pixelColor(100, 20), paperColor());

        r.setProps(r.below, [](Layer& l) { l.visible = false; });
        img = r.renderer.composeFrame(r.f(0));
        QCOMPARE(img.pixelColor(100, 50), paperColor());
        QCOMPARE(img.pixelColor(50, 50), paperColor());

        r.setProps(r.above, [](Layer& l) { l.visible = true; });
        QCOMPARE(r.renderer.composeFrame(r.f(0)).pixelColor(100, 20), QColor(Qt::blue));
    }

    void layerOpacityBlendsWithWhatIsBelow()
    {
        Rig r;
        r.redBand(0, r.below);
        r.blueBar(0, r.above);
        r.setProps(r.above, [](Layer& l) { l.opacity = 0.5; });
        const QImage img = r.renderer.composeFrame(r.f(0));
        // azul a 50% sobre vermelho: (127,0,127); azul a 50% sobre o papel (247,252,255): (123,126,255)
        compareClose(img.pixelColor(100, 50), 128, 0, 128, 2, "azul 50% sobre vermelho");
        compareClose(img.pixelColor(100, 20), 124, 126, 255, 2, "azul 50% sobre o papel");
        compareClose(img.pixelColor(50, 50), 255, 0, 0, 0, "vermelho opaco fora do cruzamento");

        r.setProps(r.above, [](Layer& l) { l.opacity = 0.0; });
        QCOMPARE(r.renderer.composeFrame(r.f(0)).pixelColor(100, 20), paperColor()); // 0% = invisível
    }

    void composeFrameCanLeaveThePaperOut()
    {
        Rig r;
        r.redBand(0, r.above);
        const QImage img = r.renderer.composeFrame(r.f(0), false);
        QCOMPARE(qAlpha(img.pixel(5, 5)), 0);
        QCOMPARE(img.pixelColor(50, 50), QColor(Qt::red));
        QCOMPARE(r.renderer.composeFrame(r.f(1)).pixelColor(50, 50), paperColor()); // quadro sem células
    }

    void editingOneLayerNeverChangesTheOthers()
    {
        Rig r;
        r.redBand(0, r.below);
        const QImage belowBefore = r.engine.celImage(r.f(0), r.below).copy();
        const CelPtr belowCel = r.doc.cel(r.f(0), r.below);

        r.blueBar(0, r.above); // mexe só na camada de cima
        r.blueBar(1, r.above);
        QVERIFY(r.doc.cel(r.f(0), r.below).get() == belowCel.get());
        QVERIFY(r.engine.celImage(r.f(0), r.below) == belowBefore);
        QVERIFY(r.engine.celImage(r.f(0), r.below).cacheKey() == belowBefore.cacheKey() ||
                r.engine.celImage(r.f(0), r.below) == belowBefore);
        QVERIFY(!r.doc.cel(r.f(1), r.below)); // outro quadro, mesma camada: continua vazio
    }

    // ------------------------------------------------------------------- onion skin
    void onionSkinGhostsTheActiveLayerOfTheNeighborFrames()
    {
        Rig r;
        r.put(0, r.above, Qt::red, {20, 50}, {180, 50});   // quadro anterior, camada ativa
        r.put(2, r.above, Qt::green, {20, 80}, {180, 80}); // quadro seguinte, camada ativa
        r.put(0, r.below, Qt::blue, {20, 20}, {180, 20});  // OUTRA camada do quadro anterior
        r.doc.setCurrentIndex(1);

        CompositeOptions o;
        o.onionSkin = true;
        const QImage img = r.canvas(o);
        // vermelho a 30% sobre o papel (247,252,255); verde(0,255,0) a 18%
        compareClose(img.pixelColor(100, 50), 249, 176, 179, 2, "fantasma do quadro anterior (30%)");
        compareClose(img.pixelColor(100, 80), 202, 252, 209, 2, "fantasma do quadro seguinte (18%)");
        QCOMPARE(img.pixelColor(100, 20), paperColor()); // só a camada ativa tem fantasma

        o.onionNext = false;
        QCOMPARE(r.canvas(o).pixelColor(100, 80), paperColor());
        o.onionSkin = false;
        QCOMPARE(r.canvas(o).pixelColor(100, 50), paperColor()); // desligado: nada
    }

    void onionSkinRespectsLayerVisibilityAndOpacityAndSitsUnderTheCurrentDrawing()
    {
        Rig r;
        r.put(0, r.above, Qt::red, {20, 50}, {180, 50});
        r.doc.setCurrentIndex(1);
        CompositeOptions o;
        o.onionSkin = true;

        r.setProps(r.above, [](Layer& l) { l.opacity = 0.5; }); // 0,3 * 0,5 = 15%
        compareClose(r.canvas(o).pixelColor(100, 50), 248, 214, 217, 2, "fantasma com camada a 50%");

        r.setProps(r.above, [](Layer& l) { l.opacity = 1.0; l.visible = false; });
        QCOMPARE(r.canvas(o).pixelColor(100, 50), paperColor()); // camada oculta: sem fantasma

        r.setProps(r.above, [](Layer& l) { l.visible = true; });
        r.put(1, r.above, Qt::blue, {20, 50}, {180, 50}); // desenho atual no mesmo lugar
        QCOMPARE(r.canvas(o).pixelColor(100, 50), QColor(Qt::blue)); // o atual fica por cima do fantasma
    }

    void onionSkinNeverModifiesTheOriginalData()
    {
        Rig r;
        r.redBand(0, r.above);
        r.blueBar(1, r.above);
        r.put(2, r.above, Qt::green, {20, 80}, {180, 80});
        r.redBand(1, r.below);

        // Fotografia de tudo antes da visualização com onion skin.
        QHash<QPair<int, LayerId>, QImage> cels;
        QHash<QPair<int, LayerId>, CelPtr> pointers;
        QList<QImage> composed, thumbs;
        for (int fi = 0; fi < r.doc.frameCount(); ++fi) {
            composed.append(r.renderer.composeFrame(r.f(fi)));
            thumbs.append(r.renderer.frameThumbnail(r.f(fi), 40));
            for (int li = 0; li < r.doc.layerCount(); ++li) {
                const LayerId l = r.doc.layerAt(li).id;
                const QImage img = r.engine.celImage(r.f(fi), l);
                cels.insert({fi, l}, img.isNull() ? img : img.copy());
                pointers.insert({fi, l}, r.doc.cel(r.f(fi), l));
            }
        }
        CompositeOptions o;
        o.onionSkin = true;
        o.gridVisible = true;
        bool sawGhost = false;
        for (int fi = 0; fi < r.doc.frameCount(); ++fi) {
            r.doc.setCurrentIndex(fi);
            const QImage view = r.canvas(o);
            sawGhost = sawGhost || (fi == 1 && view.pixelColor(100, 50) != paperColor());
        }
        QVERIFY(sawGhost); // o onion skin apareceu na visualização...

        // ... mas os dados, as composições limpas e as miniaturas continuam idênticos.
        for (int fi = 0; fi < r.doc.frameCount(); ++fi) {
            QVERIFY(r.renderer.composeFrame(r.f(fi)) == composed[fi]);
            QVERIFY(r.renderer.frameThumbnail(r.f(fi), 40) == thumbs[fi]);
            for (int li = 0; li < r.doc.layerCount(); ++li) {
                const LayerId l = r.doc.layerAt(li).id;
                QVERIFY(r.doc.cel(r.f(fi), l).get() == pointers.value({fi, l}).get());
                QVERIFY(r.engine.celImage(r.f(fi), l) == cels.value({fi, l}));
            }
        }
        // E a grade/onion não aparecem na composição limpa (base da exportação).
        QCOMPARE(composed[1].pixelColor(100, 50), QColor(Qt::blue));
        QCOMPARE(composed[2].pixelColor(5, 5), paperColor());
    }

    // --------------------------------------------------- atualização só da região suja
    void repaintingOnlyTheDirtyRegionGivesTheSameImageAsAFullRepaint()
    {
        Rig r;
        r.redBand(0, r.below);
        r.blueBar(0, r.above);
        r.put(1, r.below, Qt::green, {20, 30}, {180, 30});
        r.doc.setCurrentIndex(1);
        r.engine.setColor(Qt::magenta);
        r.engine.setWidth(14);
        QObject::connect(&r.engine, &DrawingEngine::strokeFinished, &r.doc,
                         [&](quint64 f, quint64 l, const CelPtr&, const CelPtr& after) { r.doc.setCel(f, l, after); });

        CompositeOptions o;
        o.onionSkin = true;
        o.gridVisible = true;
        const QSize view(400, 200); // visualização com o dobro da escala do canvas
        const qreal scale = 2.0;
        const QImage before = r.canvas(o, view);

        QRect dirty;
        QObject::connect(&r.engine, &DrawingEngine::celImageChanged, &r.doc,
                         [&](quint64, quint64, const QRect& d) { dirty = dirty.united(d); });
        InputSample s;
        s.position = QPointF(40, 40);
        r.engine.beginStroke(s);
        for (int i = 1; i <= 12; ++i) {
            s.position = QPointF(40 + i * 10, 40 + i * 4);
            r.engine.addSample(s);
        }
        r.engine.endStroke();
        QVERIFY(!dirty.isEmpty());
        QVERIFY(dirty.width() < 200 && dirty.height() < 100); // não é o canvas inteiro

        const QImage full = r.canvas(o, view);
        QVERIFY(full != before);

        // O que o DrawingCanvasItem faz: converte a região suja para a escala da visualização e repinta só ela.
        const QRect clip = QRectF(dirty.x() * scale, dirty.y() * scale, dirty.width() * scale, dirty.height() * scale)
                               .adjusted(-2, -2, 2, 2).toAlignedRect();
        QImage partial = before;
        {
            QPainter p(&partial);
            p.setClipRect(clip);
            r.renderer.paintCanvas(p, QRectF(QPointF(0, 0), QSizeF(view)), o);
        }
        QVERIFY(partial == full);
    }

    // ---------------------------------------------------------------- miniaturas
    void thumbnailsNeverTouchTheFullSizeRasterCache()
    {
        Rig r;
        for (int i = 0; i < 3; ++i) {
            r.redBand(i, r.below);
            r.blueBar(i, r.above);
        }
        for (int i = 0; i < r.doc.frameCount(); ++i) {
            r.renderer.frameThumbnail(r.f(i), 112);
            r.renderer.layerThumbnail(r.f(i), r.above, 48);
        }
        QCOMPARE(r.engine.cache().entryCount(), 0);        // nenhum raster em tamanho real foi criado
        QCOMPARE(r.engine.cache().bytesUsed(), qint64(0));
        QCOMPARE(r.engine.cache().renderCount(), quint64(0));
        QVERIFY(r.renderer.thumbnailBytes() > 0);
    }

    void frameThumbnailIsAReducedCopyOfTheComposition()
    {
        Rig r;
        r.redBand(0, r.below);
        r.blueBar(0, r.above);
        const QImage t = r.renderer.frameThumbnail(r.f(0), 40); // escala 0,2
        QCOMPARE(t.size(), QSize(40, 20));
        const QColor red = t.pixelColor(10, 10), blue = t.pixelColor(20, 3);
        QVERIFY(red.red() > 200 && red.green() < 60 && red.blue() < 60);
        QVERIFY(blue.blue() > 200 && blue.red() < 60 && blue.green() < 60);
        QCOMPARE(t.pixelColor(2, 2), paperColor());
        QCOMPARE(r.renderer.frameThumbnail(r.f(1), 40).pixelColor(10, 10), paperColor()); // quadro vazio
    }

    void frameThumbnailsAreCachedAndRefreshedWhenAnythingThatMattersChanges()
    {
        Rig r;
        r.redBand(0, r.below);
        const QImage first = r.renderer.frameThumbnail(r.f(0), 40);
        QCOMPARE(r.renderer.frameThumbnail(r.f(0), 40).cacheKey(), first.cacheKey()); // mesmo buffer: veio do cache

        r.blueBar(0, r.above); // o conteúdo do quadro mudou
        const QImage withBar = r.renderer.frameThumbnail(r.f(0), 40);
        QVERIFY(withBar != first);

        r.setProps(r.above, [](Layer& l) { l.visible = false; }); // uma camada foi ocultada
        const QImage hidden = r.renderer.frameThumbnail(r.f(0), 40);
        QVERIFY(hidden != withBar);
        QVERIFY(hidden == first);

        r.setProps(r.above, [](Layer& l) { l.visible = true; l.opacity = 0.3; }); // opacidade
        const QImage faint = r.renderer.frameThumbnail(r.f(0), 40);
        QVERIFY(faint != withBar && faint != hidden);

        r.doc.moveLayer(r.doc.indexOfLayer(r.above), 0); // ordem
        QVERIFY(r.renderer.frameThumbnail(r.f(0), 40) != faint);

        QVERIFY(r.renderer.frameThumbnail(r.f(0), 80).width() == 80); // outro tamanho: outra miniatura
    }

    void layerThumbnailShowsOnlyThatLayerAndIgnoresVisibility()
    {
        Rig r;
        r.redBand(0, r.below);
        r.blueBar(0, r.above);
        const QImage t = r.renderer.layerThumbnail(r.f(0), r.below, 40);
        QVERIFY(t.pixelColor(10, 10).red() > 200);
        QCOMPARE(t.pixelColor(20, 3), paperColor()); // a barra azul é de outra camada
        QCOMPARE(r.renderer.layerThumbnail(r.f(1), r.below, 40).pixelColor(10, 10), paperColor()); // célula vazia

        r.setProps(r.below, [](Layer& l) { l.visible = false; }); // o painel mostra o conteúdo mesmo oculta
        QVERIFY(r.renderer.layerThumbnail(r.f(0), r.below, 40).pixelColor(10, 10).red() > 200);
    }

    void removedFramesAndInvalidArgumentsAreHandled()
    {
        Rig r;
        r.redBand(0, r.below);
        const FrameId gone = r.f(0);
        r.renderer.frameThumbnail(gone, 40);
        r.doc.takeFrame(0);
        QVERIFY(r.renderer.frameThumbnail(gone, 40).isNull());
        QVERIFY(r.renderer.frameThumbnail(r.f(0), 0).width() >= 1); // largura inválida é ajustada
        QCOMPARE(r.renderer.layerThumbnail(r.f(0), 424242, 40).pixelColor(5, 5), paperColor());
    }

    void documentsWithoutAnyCellComposeToPaper()
    {
        Rig r;
        CompositeOptions o;
        QCOMPARE(r.canvas(o).pixelColor(100, 50), paperColor());
        o.gridVisible = true;
        const QImage withGrid = r.canvas(o);
        QCOMPARE(withGrid.pixelColor(0, 0), gridColor()); // a grade aparece só na visualização
        QCOMPARE(r.renderer.composeFrame(r.f(0)).pixelColor(0, 0), paperColor());
    }
};

QTEST_MAIN(TstRendering)
#include "tst_rendering.moc"
