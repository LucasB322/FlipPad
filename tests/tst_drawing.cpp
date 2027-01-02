#include <QtTest>
#include <QPointingDevice>

#include "drawing/DrawingEngine.h"
#include "drawing/InputNormalizer.h"
#include "drawing/StrokeRasterizer.h"

using namespace flippad;

namespace {

AnimationSettings smallCanvas()
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 100;
    return s;
}

InputSample sample(double x, double y, float pressure = -1.f)
{
    InputSample s;
    s.position = QPointF(x, y);
    if (pressure >= 0.f) {
        s.pressure = pressure;
        s.hasPressure = true;
        s.device = InputDevice::Stylus;
    }
    return s;
}

QImage blank()
{
    QImage img(200, 100, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    return img;
}

// Imita o que o EditorController faz: aplica ao documento a troca de conteúdo do traço terminado.
struct Fixture {
    AnimationDocument doc{smallCanvas(), 3}; // preset padrão: camada atual = "Personagem"
    DrawingEngine engine{&doc};
    int finished = 0;
    bool autoCommit = true;
    CelPtr lastBefore, lastAfter;

    Fixture()
    {
        QObject::connect(&engine, &DrawingEngine::strokeFinished, &doc,
                         [this](quint64 frame, quint64 layer, const CelPtr& before, const CelPtr& after) {
                             ++finished;
                             lastBefore = before;
                             lastAfter = after;
                             if (autoCommit)
                                 doc.setCel(frame, layer, after);
                         });
    }

    void drawLine(QPointF a, QPointF b, int steps = 16, float pressure = -1.f)
    {
        engine.beginStroke(sample(a.x(), a.y(), pressure));
        for (int i = 1; i <= steps; ++i) {
            const double t = double(i) / steps;
            engine.addSample(sample(a.x() + (b.x() - a.x()) * t, a.y() + (b.y() - a.y()) * t, pressure));
        }
        engine.endStroke();
    }

    CelPtr currentCel() const { return doc.cel(doc.currentFrameId(), doc.currentLayerId()); }
    QImage image() { return engine.celImage(doc.currentFrameId(), doc.currentLayerId()); }
};

int opaqueRunInColumn(const QImage& img, int x)
{
    int n = 0;
    for (int y = 0; y < img.height(); ++y)
        n += qAlpha(img.pixel(x, y)) > 128 ? 1 : 0;
    return n;
}

} // namespace

class TstDrawing : public QObject {
    Q_OBJECT
private slots:
    void availablePiecesFollowsTheStrokeLength()
    {
        QCOMPARE(StrokeRasterizer::availablePieces(0, false), 0);
        QCOMPARE(StrokeRasterizer::availablePieces(1, false), 0);
        QCOMPARE(StrokeRasterizer::availablePieces(1, true), 0);
        QCOMPARE(StrokeRasterizer::availablePieces(2, false), 1);
        QCOMPARE(StrokeRasterizer::availablePieces(2, true), 2);
        QCOMPARE(StrokeRasterizer::availablePieces(5, false), 4);
        QCOMPARE(StrokeRasterizer::availablePieces(5, true), 5);
    }

    void mouseSampleUsesDefaultPressure()
    {
        const QMouseEvent ev(QEvent::MouseButtonPress, QPointF(1, 1), QPointF(1, 1), Qt::LeftButton, Qt::LeftButton,
                             Qt::NoModifier);
        const InputSample s = InputNormalizer::fromMouse(ev, QPointF(10, 20));
        QVERIFY(!s.hasPressure);
        QCOMPARE(s.device, InputDevice::Mouse);

        Fixture f;
        f.engine.beginStroke(s);
        QCOMPARE(f.engine.liveStroke().points.first().pressure, 1.f); // padrão quando não há pressão
        f.engine.endStroke();
    }

    void tabletSampleCarriesPressureTiltAndEraserTip()
    {
        const QPointingDevice pen(QStringLiteral("pen"), 1, QInputDevice::DeviceType::Stylus,
                                  QPointingDevice::PointerType::Pen,
                                  QInputDevice::Capability::Position | QInputDevice::Capability::Pressure
                                      | QInputDevice::Capability::XTilt | QInputDevice::Capability::YTilt,
                                  1, 1);
        const QPointingDevice eraser(QStringLiteral("eraser"), 2, QInputDevice::DeviceType::Stylus,
                                     QPointingDevice::PointerType::Eraser,
                                     QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 1);

        const QTabletEvent penEv(QEvent::TabletMove, &pen, QPointF(5, 6), QPointF(5, 6), 0.5, 10.f, -20.f, 0.f, 0.0, 0.f,
                                 Qt::NoModifier, Qt::NoButton, Qt::NoButton);
        const InputSample s = InputNormalizer::fromTablet(penEv, QPointF(50, 60));
        QVERIFY(s.hasPressure);
        QCOMPARE(s.device, InputDevice::Stylus);
        QCOMPARE(s.pressure, 0.5f);
        QCOMPARE(s.tiltX, 10.f);
        QCOMPARE(s.tiltY, -20.f);
        QCOMPARE(s.position, QPointF(50, 60));

        const QTabletEvent eraserEv(QEvent::TabletMove, &eraser, QPointF(5, 6), QPointF(5, 6), 1.0, 0.f, 0.f, 0.f, 0.0,
                                    0.f, Qt::NoModifier, Qt::NoButton, Qt::NoButton);
        QCOMPARE(InputNormalizer::fromTablet(eraserEv, QPointF()).device, InputDevice::StylusEraser);
    }

    void strokeDrawsExpectedPixels()
    {
        Fixture f;
        f.engine.setColor(Qt::red);
        f.engine.setWidth(10);
        f.drawLine({20, 50}, {180, 50});

        const QImage img = f.image();
        QCOMPARE(f.finished, 1);
        QVERIFY(f.currentCel());
        QCOMPARE(f.currentCel()->strokeCount(), 1);
        QCOMPARE(img.pixelColor(100, 50), QColor(Qt::red));
        QCOMPARE(img.pixelColor(100, 46), QColor(Qt::red)); // dentro de ±5 px
        QCOMPARE(qAlpha(img.pixel(100, 40)), 0);            // fora do traço
        QCOMPARE(qAlpha(img.pixel(100, 60)), 0);
        QCOMPARE(qAlpha(img.pixel(5, 50)), 0);              // antes do início
    }

    void colorAndWidthChangesApplyToNextStroke()
    {
        Fixture f;
        f.engine.setColor(Qt::blue);
        f.engine.setWidth(4);
        f.drawLine({20, 20}, {180, 20});
        f.engine.setColor(Qt::green);
        f.engine.setWidth(16);
        f.drawLine({20, 70}, {180, 70});

        const QImage img = f.image();
        QCOMPARE(img.pixelColor(100, 20), QColor(Qt::blue));
        QCOMPARE(img.pixelColor(100, 70), QColor(Qt::green));
        QVERIFY(opaqueRunInColumn(img, 100) > 4 + 12); // 4 px + 16 px, com borda suave
        const auto& strokes = f.currentCel()->strokes();
        QCOMPARE(strokes[0].brush.width, 4.f);
        QCOMPARE(strokes[1].brush.width, 16.f);
    }

    void eraserRemovesPixelsAndOnlyThere()
    {
        Fixture f;
        f.engine.setColor(Qt::red);
        f.engine.setWidth(10);
        f.drawLine({20, 50}, {180, 50});
        f.engine.setTool(ToolType::Eraser);
        f.engine.setWidth(20);
        f.drawLine({100, 10}, {100, 90});

        const QImage img = f.image();
        QCOMPARE(qAlpha(img.pixel(100, 50)), 0);               // apagado
        QCOMPARE(img.pixelColor(50, 50), QColor(Qt::red));     // intacto longe da borracha
        QCOMPARE(img.pixelColor(150, 50), QColor(Qt::red));
        QCOMPARE(f.currentCel()->strokeCount(), 2);            // a borracha também é um traço (desfazível)
        QCOMPARE(f.currentCel()->strokes()[1].brush.tool, ToolType::Eraser);
    }

    void stylusEraserTipErasesEvenWithBrushSelected()
    {
        Fixture f;
        f.engine.setColor(Qt::red);
        f.engine.setWidth(10);
        f.drawLine({20, 50}, {180, 50});

        InputSample tip = sample(100, 10, 1.f);
        tip.device = InputDevice::StylusEraser;
        f.engine.setWidth(20);
        f.engine.beginStroke(tip);
        for (int y = 20; y <= 90; y += 10)
            f.engine.addSample(sample(100, y, 1.f));
        f.engine.endStroke();
        QCOMPARE(f.currentCel()->strokes()[1].brush.tool, ToolType::Eraser);
        QCOMPARE(qAlpha(f.image().pixel(100, 50)), 0);
        QCOMPARE(f.engine.brush().tool, ToolType::Brush); // a ferramenta selecionada não mudou
    }

    void pressureControlsWidthWhenAvailable()
    {
        Fixture f;
        f.engine.setWidth(20);
        f.drawLine({20, 25}, {180, 25}, 16, 1.0f);
        f.drawLine({20, 75}, {180, 75}, 16, 0.2f);
        const QImage img = f.image();
        int hard = 0, soft = 0;
        for (int y = 0; y < 50; ++y)
            hard += qAlpha(img.pixel(100, y)) > 128;
        for (int y = 50; y < 100; ++y)
            soft += qAlpha(img.pixel(100, y)) > 128;
        QVERIFY2(hard >= 18 && hard <= 22, qPrintable(QString::number(hard)));
        QVERIFY2(soft >= 5 && soft <= 8, qPrintable(QString::number(soft)));
    }

    void pressureCanBeDisabledOnTheBrush()
    {
        Fixture f;
        f.engine.setWidth(20);
        f.engine.setPressureSensitive(false);
        f.drawLine({20, 25}, {180, 25}, 16, 0.2f);
        int run = 0;
        const QImage img = f.image();
        for (int y = 0; y < 50; ++y)
            run += qAlpha(img.pixel(100, y)) > 128;
        QVERIFY2(run >= 18 && run <= 22, qPrintable(QString::number(run)));
    }

    void singleClickDrawsADot()
    {
        Fixture f;
        f.engine.setColor(Qt::black);
        f.engine.setWidth(12);
        f.engine.beginStroke(sample(100, 50));
        f.engine.endStroke();
        QCOMPARE(f.currentCel()->strokes()[0].points.size(), 1);
        QCOMPARE(f.image().pixelColor(100, 50), QColor(Qt::black));
    }

    void brushColorsAreNormalizedToEightBitRgb()
    {
        Fixture f;
        const QColor hsv = QColor::fromHsv(200, 180, 210); // QColor em HSV, com precisão de 16 bits
        f.engine.setColor(hsv);
        QCOMPARE(f.engine.brush().color.spec(), QColor::Rgb);
        QCOMPARE(f.engine.brush().color, QColor::fromRgba(hsv.rgba()));
        f.drawLine({20, 50}, {60, 50});
        QCOMPARE(f.currentCel()->strokes()[0].brush.color, QColor::fromRgba(hsv.rgba()));
    }

    void tinyMovementsAreIgnored()
    {
        Fixture f;
        f.engine.beginStroke(sample(50, 50));
        f.engine.addSample(sample(50.05, 50.05));
        f.engine.addSample(sample(50.1, 50.0));
        QCOMPARE(f.engine.liveStroke().points.size(), 1);
        f.engine.addSample(sample(60, 50));
        QCOMPARE(f.engine.liveStroke().points.size(), 2);
        f.engine.endStroke();
    }

    void liveDrawingMatchesFullReplayExactly()
    {
        Fixture f;
        QRandomGenerator rng(7);
        const QList<QColor> colors{Qt::red, Qt::blue, Qt::black};
        for (int s = 0; s < 4; ++s) {
            f.engine.setColor(colors[s % 3]);
            f.engine.setWidth(float(3 + s * 4));
            f.engine.setTool(s == 3 ? ToolType::Eraser : ToolType::Brush);
            double x = 20 + rng.bounded(100), y = 20 + rng.bounded(60);
            const float pressure = (s % 2) ? float(rng.generateDouble()) : -1.f;
            f.engine.beginStroke(sample(x, y, pressure));
            for (int i = 0; i < 60; ++i) {
                x += rng.bounded(13) - 6;
                y += rng.bounded(13) - 6;
                f.engine.addSample(sample(x, y, pressure < 0 ? -1.f : float(rng.generateDouble())));
            }
            f.engine.endStroke();
        }
        const QImage live = f.image();
        QVERIFY(!live.isNull());
        QCOMPARE(f.engine.cache().renderCount(), quint64(0)); // o raster ao vivo foi reaproveitado: sem refação

        QImage expected = blank();
        StrokeRasterizer::replay(expected, f.currentCel()->strokes());
        QVERIFY(live == expected);

        f.engine.cache().clear(); // refaz tudo a partir dos traços: precisa dar os mesmos pixels
        QVERIFY(f.image() == expected);
        QCOMPARE(f.engine.cache().renderCount(), quint64(1));
    }

    void cancelledStrokeLeavesNoTrace()
    {
        Fixture f;
        f.engine.setWidth(12);
        f.engine.beginStroke(sample(20, 20));
        for (int x = 30; x < 150; x += 10)
            f.engine.addSample(sample(x, 20));
        QVERIFY(f.engine.isStroking());
        f.engine.cancelStroke();
        QVERIFY(!f.engine.isStroking());
        QCOMPARE(f.finished, 0);
        QVERIFY(f.image().isNull()); // a célula continua vazia
        QVERIFY(!f.currentCel());
    }

    void uncommittedStrokeDoesNotChangeTheDocument()
    {
        Fixture f;
        f.autoCommit = false; // ninguém registra o traço no documento
        f.drawLine({20, 50}, {180, 50});
        QCOMPARE(f.finished, 1);
        QVERIFY(!f.currentCel());
        QVERIFY(f.image().isNull());
        QVERIFY(f.lastAfter && f.lastAfter->strokeCount() == 1); // o conteúdo novo foi montado, só não aplicado
    }

    void strokeFinishedReportsBeforeAndAfter()
    {
        Fixture f;
        f.drawLine({20, 50}, {60, 50});
        QVERIFY(!f.lastBefore);
        QCOMPARE(f.lastAfter->strokeCount(), 1);
        const CelPtr first = f.lastAfter;
        f.drawLine({20, 60}, {60, 60});
        QVERIFY(f.lastBefore.get() == first.get());
        QCOMPARE(f.lastAfter->strokeCount(), 2);
        QVERIFY(f.lastAfter->id() != first->id());
        QCOMPARE(first->strokeCount(), 1); // o conteúdo anterior continua intacto (imutável)
    }

    void drawingTouchesOnlyTheSelectedLayerAndFrame()
    {
        Fixture f;
        const FrameId f0 = f.doc.frameAt(0).id();
        const LayerId top = f.doc.currentLayerId(), below = f.doc.layerAt(1).id;
        f.engine.setColor(Qt::red);
        f.engine.setWidth(10);
        f.drawLine({20, 50}, {180, 50});
        const CelPtr redCel = f.doc.cel(f0, top);
        QVERIFY(redCel);
        for (int fi = 0; fi < f.doc.frameCount(); ++fi) {
            for (int li = 0; li < f.doc.layerCount(); ++li) {
                const bool target = f.doc.frameAt(fi).id() == f0 && f.doc.layerAt(li).id == top;
                QCOMPARE(bool(f.doc.cel(f.doc.frameAt(fi).id(), f.doc.layerAt(li).id)), target);
            }
        }

        f.doc.setCurrentLayerId(below);
        f.engine.setColor(Qt::blue);
        f.drawLine({100, 10}, {100, 90});
        QVERIFY(f.doc.cel(f0, top).get() == redCel.get()); // a outra camada nem foi tocada
        QVERIFY(f.doc.cel(f0, below));

        const QImage topImg = f.engine.celImage(f0, top), belowImg = f.engine.celImage(f0, below);
        QCOMPARE(topImg.pixelColor(50, 50), QColor(Qt::red));
        QCOMPARE(qAlpha(topImg.pixel(100, 20)), 0);
        QCOMPARE(belowImg.pixelColor(100, 20), QColor(Qt::blue));
        QCOMPARE(qAlpha(belowImg.pixel(50, 50)), 0);

        f.doc.setCurrentIndex(1); // outro quadro da mesma camada continua vazio
        QVERIFY(!f.currentCel());
    }

    void erasingOnOneLayerDoesNotEraseAnother()
    {
        Fixture f;
        const LayerId top = f.doc.currentLayerId(), below = f.doc.layerAt(1).id;
        f.engine.setColor(Qt::red);
        f.engine.setWidth(20);
        f.doc.setCurrentLayerId(below);
        f.drawLine({20, 50}, {180, 50});
        f.doc.setCurrentLayerId(top);
        f.engine.setTool(ToolType::Eraser);
        f.drawLine({100, 10}, {100, 90}); // borracha numa camada vazia
        const FrameId f0 = f.doc.currentFrameId();
        QCOMPARE(f.engine.celImage(f0, below).pixelColor(100, 50), QColor(Qt::red)); // intacta
    }

    void newStrokesNeverAlterTheCachedRasterOfTheOldContent()
    {
        Fixture f;
        f.drawLine({20, 50}, {180, 50});
        const CelPtr first = f.currentCel();
        const QImage snapshot = f.engine.cache().raster(*first).image.copy(); // cópia profunda
        f.drawLine({20, 70}, {180, 70});
        QVERIFY(f.engine.cache().raster(*first).image == snapshot);
        QCOMPARE(first->strokeCount(), 1);
        QCOMPARE(f.currentCel()->strokeCount(), 2);
    }

    void switchingBetweenContentVersionsNeverReplays()
    {
        Fixture f;
        const FrameId fr = f.doc.currentFrameId();
        const LayerId ly = f.doc.currentLayerId();
        f.drawLine({20, 50}, {180, 50});
        const CelPtr v1 = f.currentCel();
        f.drawLine({20, 70}, {180, 70});
        const CelPtr v2 = f.currentCel();
        const QImage img2 = f.engine.celImage(fr, ly);

        // Desfazer/refazer = trocar o ponteiro da célula: o raster de cada versão já está em cache.
        for (int i = 0; i < 5; ++i) {
            f.doc.setCel(fr, ly, v1);
            QCOMPARE(qAlpha(f.engine.celImage(fr, ly).pixel(100, 70)), 0);
            f.doc.setCel(fr, ly, v2);
            QVERIFY(f.engine.celImage(fr, ly) == img2);
        }
        QCOMPARE(f.engine.cache().renderCount(), quint64(0));
    }

    void duplicatedFramesShareOneRaster()
    {
        Fixture f;
        f.drawLine({20, 50}, {180, 50});
        const LayerId ly = f.doc.currentLayerId();
        const FrameId copy = f.doc.allocateFrameId();
        f.doc.insertFrame(1, f.doc.frameAt(0).duplicated(copy));

        const CelRaster a = f.engine.celRaster(f.doc.frameAt(0).id(), ly);
        const CelRaster b = f.engine.celRaster(copy, ly);
        QCOMPARE(a.image.cacheKey(), b.image.cacheKey()); // o MESMO buffer de pixels
        QCOMPARE(f.engine.cache().entryCount(), 1);
        QCOMPARE(f.engine.cache().renderCount(), quint64(0));
    }

    void emptyCellsAllocateNothing()
    {
        Fixture f;
        for (int fi = 0; fi < f.doc.frameCount(); ++fi) {
            for (int li = 0; li < f.doc.layerCount(); ++li)
                QVERIFY(f.engine.celImage(f.doc.frameAt(fi).id(), f.doc.layerAt(li).id).isNull());
        }
        QCOMPARE(f.engine.cache().entryCount(), 0);
        QCOMPARE(f.engine.cache().bytesUsed(), qint64(0));
    }

    void changingFrameMidStrokeFinishesTheStrokeOnItsCell()
    {
        Fixture f;
        const FrameId first = f.doc.currentFrameId();
        const LayerId ly = f.doc.currentLayerId();
        f.engine.beginStroke(sample(10, 10));
        f.engine.addSample(sample(60, 60));
        f.doc.setCurrentIndex(1); // usuário navegou no meio do traço
        QVERIFY(!f.engine.isStroking());
        QCOMPARE(f.finished, 1);
        QCOMPARE(f.doc.cel(first, ly)->strokeCount(), 1);
        QVERIFY(!f.doc.cel(f.doc.frameAt(1).id(), ly));
    }

    void changingLayerMidStrokeFinishesTheStrokeOnItsCell()
    {
        Fixture f;
        const FrameId fr = f.doc.currentFrameId();
        const LayerId drawn = f.doc.currentLayerId(), other = f.doc.layerAt(0).id;
        f.engine.beginStroke(sample(10, 10));
        f.engine.addSample(sample(60, 60));
        f.doc.setCurrentLayerId(other);
        QVERIFY(!f.engine.isStroking());
        QCOMPARE(f.doc.cel(fr, drawn)->strokeCount(), 1);
        QVERIFY(!f.doc.cel(fr, other));
    }

    void removingTheFrameOrLayerBeingDrawnCancelsTheStroke()
    {
        {
            Fixture f;
            f.engine.beginStroke(sample(10, 10));
            f.engine.addSample(sample(60, 60));
            f.doc.takeFrame(0);
            QVERIFY(!f.engine.isStroking());
            QCOMPARE(f.finished, 0);
        }
        {
            Fixture f;
            f.engine.beginStroke(sample(10, 10));
            f.engine.addSample(sample(60, 60));
            f.doc.takeLayer(f.doc.currentLayerIndex());
            QVERIFY(!f.engine.isStroking());
            QCOMPARE(f.finished, 0);
        }
    }

    void lockedAndHiddenLayersRejectDrawing()
    {
        Fixture f;
        const LayerId ly = f.doc.currentLayerId();
        QVERIFY(f.engine.canDraw());

        Layer p = *f.doc.layerById(ly);
        p.locked = true;
        f.doc.updateLayer(ly, p);
        QCOMPARE(f.engine.blockReason(), DrawingEngine::BlockReason::LayerLocked);
        QVERIFY(!f.engine.beginStroke(sample(10, 10)));
        QVERIFY(!f.engine.isStroking());

        p.locked = false;
        p.visible = false;
        f.doc.updateLayer(ly, p);
        QCOMPARE(f.engine.blockReason(), DrawingEngine::BlockReason::LayerHidden);
        QVERIFY(!f.engine.beginStroke(sample(10, 10)));

        p.visible = true;
        f.doc.updateLayer(ly, p);
        QVERIFY(f.engine.beginStroke(sample(10, 10)));
        f.engine.cancelStroke();
        QCOMPARE(f.finished, 0);
    }

    void lockingOrHidingTheLayerMidStrokeEndsTheStroke()
    {
        Fixture f;
        const LayerId ly = f.doc.currentLayerId();
        f.engine.beginStroke(sample(10, 10));
        f.engine.addSample(sample(60, 60));
        Layer p = *f.doc.layerById(ly);
        p.locked = true;
        f.doc.updateLayer(ly, p);
        QVERIFY(!f.engine.isStroking());
        QCOMPARE(f.finished, 1); // o que já foi desenhado é mantido
        QVERIFY(f.currentCel());
    }

    void disablingInputFinishesAndBlocksDrawing()
    {
        Fixture f;
        f.engine.beginStroke(sample(10, 10));
        f.engine.addSample(sample(60, 60));
        f.engine.setInputEnabled(false); // ex.: a reprodução começou
        QVERIFY(!f.engine.isStroking());
        QCOMPARE(f.finished, 1);
        QCOMPARE(f.engine.blockReason(), DrawingEngine::BlockReason::InputDisabled);
        QVERIFY(!f.engine.beginStroke(sample(5, 5)));
        QVERIFY(!f.engine.addSample(sample(9, 9)));
        f.engine.setInputEnabled(true);
        QVERIFY(f.engine.beginStroke(sample(5, 5)));
        f.engine.cancelStroke();
    }

    void beginningAStrokeWhileOneIsActiveFinishesTheFirst()
    {
        Fixture f;
        f.engine.beginStroke(sample(10, 10));
        f.engine.addSample(sample(40, 40));
        f.engine.beginStroke(sample(100, 10)); // ex.: perdeu o evento de soltar
        QCOMPARE(f.finished, 1);
        QVERIFY(f.engine.isStroking());
        f.engine.endStroke();
        QCOMPARE(f.finished, 2);
    }

    void cacheStaysWithinBudgetAndStillRendersCorrectly()
    {
        AnimationDocument doc(smallCanvas(), 6);
        DrawingEngine engine(&doc);
        const LayerId ly = doc.currentLayerId();

        for (int i = 0; i < doc.frameCount(); ++i) {
            Stroke s;
            s.brush.color = Qt::red;
            s.brush.width = 10;
            s.points = {StrokePoint{10.f + i * 20.f, 10.f}, StrokePoint{10.f + i * 20.f, 90.f}};
            doc.setCel(doc.frameAt(i).id(), ly, CelContent::create(doc.allocateContentId(), {s}));
        }
        const qint64 oneRaster = engine.celRaster(doc.frameAt(0).id(), ly).image.sizeInBytes();
        QVERIFY(oneRaster > 0 && oneRaster < 200 * 100 * 4); // esparso: bem menor que o canvas
        engine.cache().clear();
        engine.cache().setBudgetBytes(2 * oneRaster + 100); // cabem 2 rasters

        for (int round = 0; round < 3; ++round) {
            for (int i = 0; i < doc.frameCount(); ++i) {
                const QImage img = engine.celImage(doc.frameAt(i).id(), ly);
                QCOMPARE(img.pixelColor(10 + i * 20, 50), QColor(Qt::red));
                QVERIFY(engine.cache().entryCount() <= 2);
            }
        }
        QVERIFY(engine.cache().bytesUsed() <= 2 * oneRaster + 100);
        QVERIFY(engine.cache().renderCount() > 6); // houve descarte e refação
    }

    void scaledReplayDrawsASmallerCopyOfTheSameStrokes()
    {
        Fixture f;
        f.engine.setColor(Qt::red);
        f.engine.setWidth(40);
        f.drawLine({10, 50}, {190, 50});
        QImage small(40, 20, QImage::Format_ARGB32_Premultiplied);
        small.fill(Qt::transparent);
        StrokeRasterizer::replayScaled(small, f.currentCel()->strokes(), 0.2);
        const QColor c = small.pixelColor(20, 10);
        QVERIFY(c.red() > 200 && c.green() < 60 && c.alpha() > 200);
        QCOMPARE(qAlpha(small.pixel(20, 1)), 0);
    }
};

QTEST_MAIN(TstDrawing)
#include "tst_drawing.moc"
