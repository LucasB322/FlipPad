// MOTOR DE PINTURA (V.3 fase 3), sem interface: pincéis de carimbo (formato, dureza, textura, opacidade, pressão,
// inclinação), estabilização, borracha, mistura (smudge), preenchimento, conta-gotas, bordas, transparência,
// desfazer/refazer, ao vivo == refazer e projetos grandes.
#include <cmath>

#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QtTest>

#include "drawing/BrushDabs.h"
#include "drawing/Paper.h"
#include "drawing/Stabilizer.h"
#include "drawing/StrokeRasterizer.h"
#include "drawing/StrokeRenderer.h"
#include "history/Commands.h"
#include "history/UndoStack.h"
#include "rendering/FrameRenderer.h"

// π sem M_PI (não existe no MSVC) e sem <numbers> (o moc do Qt 6.4 não consegue ler esse cabeçalho)
constexpr double kPi = 3.14159265358979323846;

using namespace flippad;

namespace {

InputSample pen(double x, double y, float pressure = 1.f, float tx = 0.f, float ty = 0.f)
{
    InputSample s;
    s.position = QPointF(x, y);
    s.pressure = pressure;
    s.hasPressure = true;
    s.tiltX = tx;
    s.tiltY = ty;
    s.device = InputDevice::Stylus;
    return s;
}

InputSample finger(double x, double y)
{
    InputSample s;
    s.position = QPointF(x, y);
    s.device = InputDevice::Touch; // sem pressão: vale 1
    return s;
}

BrushSettings dab(float width = 16, QColor color = QColor(200, 30, 30))
{
    BrushSettings b;
    b.engine = BrushEngine::Dab;
    b.width = width;
    b.color = color;
    return b;
}

struct Rig {
    AnimationDocument doc;
    DrawingEngine engine{&doc};
    FrameRenderer renderer{&engine};
    UndoStack undo;

    explicit Rig(QSize canvas = QSize(200, 100), QRect workspace = QRect())
        : doc([&] {
            AnimationSettings s;
            s.canvasWidth = canvas.width();
            s.canvasHeight = canvas.height();
            return s;
        }(), 2)
    {
        QObject::connect(&engine, &DrawingEngine::strokeFinished, &doc,
                         [this](quint64 f, quint64 l, const CelPtr& before, const CelPtr& after) {
                             undo.push(std::make_unique<SetCelCommand>(&doc, f, l, before, after, QStringLiteral("traço")));
                         });
        if (!workspace.isNull())
            engine.setWorkspaceRect(workspace);
    }
    bool stroke(const BrushSettings& b, const QList<InputSample>& pts)
    {
        engine.setBrush(b);
        if (!engine.beginStroke(pts.first()))
            return false;
        for (int i = 1; i < pts.size(); ++i)
            engine.addSample(pts.at(i));
        return engine.endStroke();
    }
    CelPtr cel() const { return doc.cel(doc.currentFrameId(), doc.currentLayerId()); }
    // pixels da célula atual numa área (do cache: o que o usuário viu ao vivo)
    QImage area(QRect r)
    {
        QImage out(r.size(), QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        const CelPtr c = cel();
        if (c) {
            const CelRaster raster = engine.cache().raster(*c);
            QPainter p(&out);
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.drawImage(raster.origin - r.topLeft(), raster.image);
        }
        return out;
    }
    QImage replayed(QRect r) // refeito do zero a partir dos traços guardados
    {
        QImage out(r.size(), QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        if (const CelPtr c = cel())
            StrokeRenderer::replayAt(out, r.topLeft(), c->strokes());
        return out;
    }
    QRgb px(int x, int y) { return area(QRect(x, y, 1, 1)).pixel(0, 0); }
};

int maxAlpha(const QImage& img)
{
    int m = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            m = qMax(m, qAlpha(img.pixel(x, y)));
    return m;
}

QList<InputSample> line(QPointF a, QPointF b, int n = 12, float pressure = 1.f)
{
    QList<InputSample> out;
    for (int i = 0; i <= n; ++i)
        out << pen(a.x() + (b.x() - a.x()) * i / n, a.y() + (b.y() - a.y()) * i / n, pressure);
    return out;
}

} // namespace

class TstPaint : public QObject {
    Q_OBJECT
private slots:
    // ================================================================================ carimbos
    void theWalkerIsDeterministicWhetherFedAllAtOnceOrPointByPoint()
    {
        BrushSettings b = dab(20);
        b.spacing = 0.13f;
        QList<StrokePoint> pts;
        QRandomGenerator rng(7);
        for (int i = 0; i < 60; ++i)
            pts << StrokePoint{float(rng.bounded(300)), float(rng.bounded(200)), float(rng.generateDouble()), 0, 0};
        QList<Dab> a, c;
        DabWalker w1(b), w2(b);
        for (const StrokePoint& p : pts)
            w1.add(p, [&](const Dab& d) { a << d; });
        for (const StrokePoint& p : pts) { // de novo, como se cada ponto chegasse num evento diferente
            QList<Dab> batch;
            w2.add(p, [&](const Dab& d) { batch << d; });
            c << batch;
        }
        QCOMPARE(a.size(), c.size());
        for (int i = 0; i < a.size(); ++i)
            QVERIFY(a[i].x == c[i].x && a[i].y == c[i].y && a[i].radius == c[i].radius && a[i].alpha == c[i].alpha);
        // espaçamento: carimbos consecutivos a ~spacing * diâmetro
        DabWalker w3(b);
        QList<Dab> straight;
        w3.add(StrokePoint{0, 0, 1, 0, 0}, [&](const Dab& d) { straight << d; });
        w3.add(StrokePoint{100, 0, 1, 0, 0}, [&](const Dab& d) { straight << d; });
        for (int i = 1; i < straight.size(); ++i)
            QVERIFY(qAbs(straight[i].x - straight[i - 1].x - 0.13 * 20) < 1e-6);
    }

    void shapesHardnessAndGrainProduceTheExpectedCoverage()
    {
        Dab d;
        d.x = 50.5, d.y = 50.5, d.radius = 10;
        BrushSettings round = dab(20);
        QCOMPARE(dabs::coverage(round, d, 50, 50), 1.f);                 // centro
        QCOMPARE(dabs::coverage(round, d, 50 + 12, 50), 0.f);             // fora
        QVERIFY(dabs::coverage(round, d, 58, 58) == 0.f);                 // canto do quadrado envolvente: fora do círculo
        BrushSettings square = round;
        square.shape = BrushShape::Square;
        QCOMPARE(dabs::coverage(square, d, 58, 58), 1.f);                 // o quadrado cobre o canto
        BrushSettings soft = round;
        soft.hardness = 0.f;
        QVERIFY(dabs::coverage(soft, d, 55, 50) < dabs::coverage(round, d, 55, 50)); // borda macia
        QVERIFY(dabs::coverage(soft, d, 55, 50) > 0.f);
        BrushSettings chisel = round;
        chisel.shape = BrushShape::Chisel;
        chisel.roundness = 0.2f;
        chisel.angle = 0; // ponta achatada na vertical: larga em x, fina em y
        QCOMPARE(dabs::coverage(chisel, d, 58, 50), 1.f);
        QCOMPARE(dabs::coverage(chisel, d, 50, 55), 0.f);
        BrushSettings grain = round;
        grain.shape = BrushShape::Grain;
        grain.grain = 0.8f;
        QSet<int> values;
        for (int x = 42; x < 58; ++x)
            values << int(dabs::coverage(grain, d, x, 50) * 100);
        QVERIFY2(values.size() > 4, "a textura de papel varia de pixel para pixel");
        QCOMPARE(dabs::paperNoise(123, -45), dabs::paperNoise(123, -45)); // determinística
    }

    void pressureChangesSizeAndOpacityAndTiltTurnsAndWidensTheTip()
    {
        BrushSettings b = dab(20);
        b.pressureSize = 1.f;
        b.pressureOpacity = 0.6f;
        DabWalker w(b);
        const Dab light = w.makeDab(0, 0, 0.25f, 0, 0), full = w.makeDab(0, 0, 1.f, 0, 0);
        QCOMPARE(full.radius, 10.f);
        QCOMPARE(light.radius, 2.5f);
        QCOMPARE(full.alpha, 1.f);
        QVERIFY(qAbs(light.alpha - (1.f - 0.6f * 0.75f)) < 1e-6);
        b.pressureSensitive = false; // pressão desligada: tudo cheio
        QCOMPARE(DabWalker(b).makeDab(0, 0, 0.1f, 0, 0).radius, 10.f);
        BrushSettings t = dab(20);
        t.tiltAngle = true;
        t.tiltSize = 1.f;
        const Dab tilted = DabWalker(t).makeDab(0, 0, 1, 0, 60); // caneta deitada para "baixo"
        QVERIFY(qAbs(tilted.angle - float(kPi / 2)) < 1e-5);
        QVERIFY(tilted.radius > 10.f);                          // deitada, engrossa
        QCOMPARE(DabWalker(t).makeDab(0, 0, 1, 2, 2).angle, 0.f); // inclinação mínima: ignora (ruído do sensor)
    }

    void penPressureAndFingerDrawingThroughTheEngine()
    {
        Rig r;
        BrushSettings b = dab(20);
        b.pressureSize = 1.f;
        QVERIFY(r.stroke(b, {pen(20, 30, 0.2f), pen(60, 30, 0.2f)}));
        QVERIFY(r.stroke(b, {pen(20, 70, 1.f), pen(60, 70, 1.f)}));
        int thin = 0, thick = 0; // altura de cada traço
        for (int y = 0; y < 100; ++y) {
            if (qAlpha(r.px(40, y)) > 128)
                (y < 50 ? thin : thick)++;
        }
        QVERIFY2(thin < thick / 2, qPrintable(QStringLiteral("pressão leve deveria afinar: %1 x %2").arg(thin).arg(thick)));
        QCOMPARE(r.cel()->strokes().first().points.first().pressure, 0.2f);
        // dedo: sem pressão (vale 1), traço cheio
        QVERIFY(r.stroke(b, {finger(100, 50), finger(160, 50)}));
        QCOMPARE(r.cel()->strokes().last().points.first().pressure, 1.f);
        QVERIFY(qAlpha(r.px(130, 59)) > 128);
    }

    void opacityDoesNotAccumulateWhereTheStrokeCrossesItself()
    {
        Rig r;
        BrushSettings b = dab(16, QColor(0, 0, 255));
        b.opacity = 0.5f;
        QVERIFY(r.stroke(b, {pen(20, 50), pen(150, 50), pen(20, 52), pen(150, 50)})); // vai e volta 2 vezes
        const QImage img = r.area(QRect(0, 0, 200, 100));
        QVERIFY2(qAbs(maxAlpha(img) - 128) <= 1, qPrintable(QStringLiteral("alfa máximo %1").arg(maxAlpha(img))));
        // outro traço por cima SOMA (são traços diferentes)
        QVERIFY(r.stroke(b, {pen(80, 30), pen(80, 70)}));
        QVERIFY(qAlpha(r.px(80, 50)) > 180);
    }

    void transparentColorsCompositeCorrectly()
    {
        Rig r;
        QVERIFY(r.stroke(dab(20, QColor(255, 0, 0, 128)), {pen(20, 50), pen(100, 50)}));
        QVERIFY(qAbs(qAlpha(r.px(60, 50)) - 128) <= 1);
        QVERIFY(r.stroke(dab(20, QColor(0, 0, 255, 255)), {pen(60, 20), pen(60, 80)}));
        QCOMPARE(qAlpha(r.px(60, 50)), 255);        // opaco por cima
        QCOMPARE(qRed(r.px(60, 50)), 0);
    }

    // ================================================================================ ao vivo == refazer
    void liveDrawingEqualsAFullReplayForEveryBrushKind()
    {
        QRandomGenerator rng(2026);
        const QRect ws(-100, -50, 400, 200);
        for (int scene = 0; scene < 30; ++scene) {
            Rig r(QSize(200, 100), ws);
            for (int k = 0; k < 7; ++k) {
                BrushSettings b = dab(float(2 + rng.bounded(40)), QColor::fromRgb(rng.bounded(256), rng.bounded(256), rng.bounded(256), 120 + rng.bounded(136)));
                b.shape = BrushShape(rng.bounded(4));
                b.hardness = float(rng.generateDouble());
                b.opacity = float(0.2 + rng.generateDouble() * 0.8);
                b.roundness = float(0.2 + rng.generateDouble() * 0.8);
                b.angle = float(rng.bounded(180));
                b.tiltAngle = rng.bounded(2);
                b.tiltSize = float(rng.generateDouble());
                b.pressureOpacity = float(rng.generateDouble());
                b.spacing = float(0.05 + rng.generateDouble() * 0.3);
                const int kind = rng.bounded(5);
                if (kind == 1)
                    b.tool = ToolType::Eraser;
                if (kind == 2)
                    b.engine = BrushEngine::Classic; // clássico com opacidade (máscara)
                if (kind == 3)
                    b.tool = ToolType::Smudge;
                r.engine.setStabilization(rng.bounded(2) ? float(rng.generateDouble()) : 0.f);
                QList<InputSample> pts;
                const int n = 2 + rng.bounded(25);
                for (int i = 0; i < n; ++i)
                    pts << pen(ws.left() + rng.bounded(ws.width()), ws.top() + rng.bounded(ws.height()), float(rng.generateDouble()),
                               float(rng.bounded(120) - 60), float(rng.bounded(120) - 60));
                r.stroke(b, pts);
            }
            if (!r.cel())
                continue;
            const QImage live = r.area(ws);
            QVERIFY2(live == r.replayed(ws), qPrintable(QStringLiteral("cena %1: o desenho ao vivo difere do refazer").arg(scene)));
            r.engine.cache().clear(); // e o cache refeito do zero também
            QVERIFY(r.area(ws) == live);
        }
    }

    void theClassicBrushAtFullOpacityMatchesThePreviousEngineWithinRounding()
    {
        // O motor clássico continua o mesmo (curvas, larguras, peças). Mudou só ONDE ele pinta: em ladrilhos fixos, para
        // ao vivo == refazer (ver StrokeRenderer::classicCoverage). A diferença para o caminho antigo é de arredondamento.
        Rig r;
        BrushSettings classic; // padrão: motor clássico, opacidade 100%
        classic.width = 9;
        QVERIFY(r.stroke(classic, {pen(10, 10, 0.5f), pen(80, 60, 1.f), pen(190, 20, 0.3f)}));
        QVERIFY(StrokeRenderer::isClassicDirect(r.cel()->strokes().first()));
        QImage old(200, 100, QImage::Format_ARGB32_Premultiplied); // o caminho de antes da fase 3, direto
        old.fill(Qt::transparent);
        {
            QPainter p(&old);
            StrokeRasterizer::drawStroke(p, r.cel()->strokes().first());
        }
        const QImage now = r.area(QRect(0, 0, 200, 100));
        int worst = 0, changed = 0, inked = 0;
        for (int y = 0; y < 100; ++y)
            for (int x = 0; x < 200; ++x) {
                const QRgb a = now.pixel(x, y), b = old.pixel(x, y);
                const int d = qMax(qMax(qAbs(qRed(a) - qRed(b)), qAbs(qGreen(a) - qGreen(b))), qMax(qAbs(qBlue(a) - qBlue(b)), qAbs(qAlpha(a) - qAlpha(b))));
                worst = qMax(worst, d);
                changed += d > 0;
                inked += qAlpha(b) > 0;
            }
        qInfo("clássico 100%%: diferença máxima %d por canal; %d de %d pixels com tinta mudaram", worst, changed, inked);
        QVERIFY2(worst <= 1, qPrintable(QStringLiteral("diferença máxima %1").arg(worst)));
    }

    // ================================================================================ estabilização
    void stabilizationSmoothsTremorReachesTheEndAndIsStoredInThePoints()
    {
        const auto roughness = [](const QList<StrokePoint>& p) {
            double sum = 0;
            for (int i = 1; i + 1 < p.size(); ++i) {
                const double ax = p[i + 1].x - 2 * p[i].x + p[i - 1].x, ay = p[i + 1].y - 2 * p[i].y + p[i - 1].y;
                sum += ax * ax + ay * ay;
            }
            return sum / qMax(1, int(p.size()) - 2);
        };
        QList<InputSample> shaky;
        for (int i = 0; i <= 60; ++i)
            shaky << pen(10 + i * 3, 50 + ((i % 2) ? 4 : -4)); // tremor de 8 px
        Rig raw, stable;
        raw.engine.setStabilization(0);
        stable.engine.setStabilization(0.8f);
        QVERIFY(raw.stroke(dab(6), shaky));
        QVERIFY(stable.stroke(dab(6), shaky));
        const QList<StrokePoint>& a = raw.cel()->strokes().first().points;
        const QList<StrokePoint>& b = stable.cel()->strokes().first().points;
        QVERIFY2(roughness(b) < roughness(a) / 10, qPrintable(QStringLiteral("%1 x %2").arg(roughness(b)).arg(roughness(a))));
        QCOMPARE(b.last().x, float(shaky.last().position.x())); // alcança onde a caneta parou
        QCOMPARE(b.last().y, float(shaky.last().position.y()));
        QVERIFY(stable.area(QRect(0, 0, 200, 100)) == stable.replayed(QRect(0, 0, 200, 100))); // refazer = o que se viu
        Stabilizer off;
        off.reset(0, StrokePoint{});
        QCOMPARE(off.next(StrokePoint{5, 6, 1, 0, 0}).x, 5.f); // desligado: o ponto passa direto
        QVERIFY(off.catchUp().isEmpty());
    }

    // ================================================================================ borracha
    void theEraserUsesTheBrushShapeAndRespectsOpacityPressureAndStabilization()
    {
        Rig r;
        BrushSettings ink = dab(40, QColor(0, 0, 0));
        QVERIFY(r.stroke(ink, {pen(10, 50), pen(190, 50)}));
        BrushSettings eraser = dab(14);
        eraser.tool = ToolType::Eraser;
        eraser.shape = BrushShape::Square;
        eraser.opacity = 0.7f;
        QVERIFY(r.stroke(eraser, {pen(50, 50), pen(50, 50.5)}));
        QVERIFY(qAbs(qAlpha(r.px(50, 50)) - int(std::lround(255 * 0.3))) <= 1); // 70% removido
        QVERIFY(qAlpha(r.px(56, 56)) < 255);                                     // canto do quadrado também
        eraser.opacity = 1.f;
        eraser.shape = BrushShape::Round;
        eraser.pressureSize = 1.f;
        QVERIFY(r.stroke(eraser, {pen(120, 40, 0.5f), pen(120, 60, 0.5f)})); // meia pressão: apaga com metade da largura
        QCOMPARE(qAlpha(r.px(120, 50)), 0);
        QCOMPARE(qAlpha(r.px(126, 50)), 255);
        r.engine.setStabilization(0.9f);
        QVERIFY(r.stroke(eraser, {pen(150, 45), pen(160, 55), pen(170, 45)}));
        QCOMPARE(r.cel()->strokes().last().brush.tool, ToolType::Eraser);
        QVERIFY(r.area(QRect(0, 0, 200, 100)) == r.replayed(QRect(0, 0, 200, 100)));
    }

    // ================================================================================ mistura (smudge)
    void smudgeDragsColorIntoTheNeighbouringRegion()
    {
        Rig r;
        QVERIFY(r.stroke(dab(60, QColor(255, 0, 0)), {pen(40, 50), pen(70, 50)}));   // vermelho à esquerda
        QVERIFY(r.stroke(dab(60, QColor(0, 0, 255)), {pen(130, 50), pen(160, 50)})); // azul à direita
        const QRgb before = r.px(130, 50);
        QCOMPARE(qRed(before), 0);
        BrushSettings s = dab(24);
        s.tool = ToolType::Smudge;
        s.strength = 0.9f;
        s.hardness = 0.6f;
        QVERIFY(r.stroke(s, line({60, 50}, {150, 50}, 30)));
        const Stroke& smudge = r.cel()->strokes().last();
        QCOMPARE(smudge.brush.tool, ToolType::Smudge);
        QVERIFY(smudge.patch.isValid());
        QVERIFY2(qRed(r.px(130, 50)) > 40, qPrintable(QStringLiteral("o vermelho deveria chegar ao azul: %1").arg(qRed(r.px(130, 50)))));
        QVERIFY(r.area(QRect(0, 0, 200, 100)) == r.replayed(QRect(0, 0, 200, 100)));
    }

    void smudgeIntensityAndOpacityControlTheEffect()
    {
        const auto redCarried = [](float strength, float opacity) { // quanto vermelho chegou longe (x >= 110)
            Rig r;
            r.stroke(dab(60, QColor(255, 0, 0)), {pen(40, 50), pen(70, 50)});
            BrushSettings s = dab(24);
            s.tool = ToolType::Smudge;
            s.strength = strength;
            s.opacity = opacity;
            r.stroke(s, line({60, 50}, {180, 50}, 40));
            double sum = 0;
            for (int x = 110; x < 200; ++x)
                for (int y = 38; y <= 62; ++y)
                    sum += qAlpha(r.px(x, y));
            return sum;
        };
        const double weak = redCarried(0.3f, 1.f), strong = redCarried(0.95f, 1.f);
        QVERIFY2(strong > weak * 2, qPrintable(QStringLiteral("intensidade: %1 x %2").arg(weak).arg(strong)));
        QVERIFY(redCarried(0.95f, 0.3f) < strong); // menos opacidade, menos efeito
        Rig none; // opacidade 0: nada muda, nada vai para o histórico
        none.stroke(dab(60, QColor(255, 0, 0)), {pen(40, 50), pen(70, 50)});
        const int history = none.undo.count();
        BrushSettings s = dab(24);
        s.tool = ToolType::Smudge;
        s.opacity = 0.f;
        QVERIFY(!none.stroke(s, line({60, 50}, {170, 50})));
        QCOMPARE(none.undo.count(), history);
    }

    void smudgeOnlyTouchesTheSelectedLayerAndFrameAndStaysInsideTheWorkspace()
    {
        Rig r(QSize(200, 100), QRect(-20, -10, 240, 120));
        r.doc.setCurrentLayerIndex(1);
        QVERIFY(r.stroke(dab(80, QColor(255, 0, 0)), {pen(20, 50), pen(180, 50)}));
        const CelPtr otherLayer = r.cel();
        r.doc.setCurrentIndex(1);
        QVERIFY(r.stroke(dab(80, QColor(0, 255, 0)), {pen(20, 50), pen(180, 50)}));
        const CelPtr otherFrame = r.cel();
        r.doc.setCurrentIndex(0);
        r.doc.setCurrentLayerIndex(2);
        QVERIFY(r.stroke(dab(80, QColor(0, 0, 255)), {pen(100, 50), pen(110, 50)}));
        BrushSettings s = dab(60);
        s.tool = ToolType::Smudge;
        s.strength = 0.95f;
        QVERIFY(r.stroke(s, line({100, 50}, {400, 50}, 40))); // passa da borda da área de trabalho
        QCOMPARE(r.doc.cel(r.doc.frameAt(0).id(), r.doc.layerAt(1).id).get(), otherLayer.get()); // camada vizinha intacta
        QCOMPARE(r.doc.cel(r.doc.frameAt(1).id(), r.doc.layerAt(2).id).get(), nullptr);         // outro quadro intacto
        QCOMPARE(r.doc.cel(r.doc.frameAt(1).id(), r.doc.layerAt(1).id).get(), otherFrame.get());
        const Stroke& smudge = r.cel()->strokes().last();
        QVERIFY(QRect(-20, -10, 240, 120).contains(smudge.patch.rect())); // nunca fora da área de trabalho
        QVERIFY(qAlpha(r.px(200, 50)) > 0); // a cor foi arrastada até a borda (Backstage)
    }

    void smudgeOverTransparencyFadesTheColor()
    {
        Rig r;
        QVERIFY(r.stroke(dab(30, QColor(0, 0, 0)), {pen(30, 50), pen(40, 50)}));
        BrushSettings s = dab(20);
        s.tool = ToolType::Smudge;
        s.strength = 0.8f;
        QVERIFY(r.stroke(s, line({35, 50}, {150, 50}, 40)));
        const int near = qAlpha(r.px(70, 50)), mid = qAlpha(r.px(110, 50)), far = qAlpha(r.px(140, 50));
        QVERIFY2(near >= mid && mid >= far && far < 255 && far > 0, qPrintable(QStringLiteral("%1 >= %2 >= %3").arg(near).arg(mid).arg(far)));
    }

    // ================================================================================ desfazer/refazer
    void undoAndRedoRestoreEveryKindOfStrokeExactly()
    {
        Rig r;
        QList<QImage> states{r.area(QRect(0, 0, 200, 100))};
        BrushSettings s = dab(24);
        s.tool = ToolType::Smudge;
        BrushSettings e = dab(10);
        e.tool = ToolType::Eraser;
        e.opacity = 0.5f;
        BrushSettings classic;
        classic.opacity = 0.6f;
        QVERIFY(r.stroke(dab(30, QColor(255, 0, 0)), {pen(20, 50), pen(90, 50)}));
        states << r.area(QRect(0, 0, 200, 100));
        QVERIFY(r.stroke(classic, {pen(10, 20), pen(190, 80)}));
        states << r.area(QRect(0, 0, 200, 100));
        QVERIFY(r.stroke(s, line({40, 50}, {160, 50})));
        states << r.area(QRect(0, 0, 200, 100));
        QVERIFY(r.stroke(e, {pen(60, 10), pen(60, 90)}));
        states << r.area(QRect(0, 0, 200, 100));
        QVERIFY(r.engine.fillAt(QPointF(150, 90), QColor(0, 200, 0)));
        states << r.area(QRect(0, 0, 200, 100));
        for (int i = states.size() - 2; i >= 0; --i) {
            r.undo.undo();
            QVERIFY2(r.area(QRect(0, 0, 200, 100)) == states[i], qPrintable(QStringLiteral("desfazer até o estado %1").arg(i)));
        }
        for (int i = 1; i < states.size(); ++i) {
            r.undo.redo();
            QVERIFY2(r.area(QRect(0, 0, 200, 100)) == states[i], qPrintable(QStringLiteral("refazer até o estado %1").arg(i)));
        }
    }

    // ================================================================================ preenchimento
    void fillPaintsInsideAClosedShapeBehindTheLinesAndStaysInTheStage()
    {
        Rig r(QSize(200, 100), QRect(-50, -50, 300, 200));
        BrushSettings ink = dab(4, QColor(0, 0, 0));
        QVERIFY(r.stroke(ink, {pen(40, 20), pen(120, 20), pen(120, 80), pen(40, 80), pen(40, 20)}));
        QVERIFY(r.engine.fillAt(QPointF(80, 50), QColor(255, 200, 0)));
        QCOMPARE(QColor::fromRgba(qUnpremultiply(r.px(80, 50))), QColor(255, 200, 0)); // dentro
        QCOMPARE(qAlpha(r.px(10, 50)), 0);                                                 // fora não
        QCOMPARE(qRed(r.px(40, 50)), 0);                                                   // a linha continua por cima
        QCOMPARE(r.cel()->strokes().last().brush.tool, ToolType::Fill);
        // fora da forma, dentro do Stage: preenche o Stage inteiro (sem vazar para o Backstage)
        QVERIFY(r.engine.fillAt(QPointF(5, 5), QColor(0, 0, 255)));
        QVERIFY(QRect(0, 0, 200, 100).contains(r.cel()->strokes().last().patch.rect()));
        QCOMPARE(qAlpha(r.px(-10, 5)), 0);
        // repetir o mesmo preenchimento não muda nada: não entra no histórico
        const int history = r.undo.count();
        QVERIFY(!r.engine.fillAt(QPointF(80, 50), QColor(255, 200, 0)));
        QCOMPARE(r.undo.count(), history);
        // trocar a cor de uma área já pintada
        QVERIFY(r.engine.fillAt(QPointF(80, 50), QColor(255, 0, 0)));
        QCOMPARE(QColor::fromRgba(qUnpremultiply(r.px(80, 50))), QColor(255, 0, 0));
        // camada bloqueada recusa
        Layer locked = r.doc.layerAt(r.doc.currentLayerIndex());
        locked.locked = true;
        r.doc.updateLayer(locked.id, locked);
        QVERIFY(!r.engine.fillAt(QPointF(80, 50), QColor(0, 255, 0)));
    }

    void fillInTheBackstageAndMovingAFillKeepsItsPixels()
    {
        Rig r(QSize(200, 100), QRect(-60, -30, 320, 160));
        QVERIFY(r.engine.fillAt(QPointF(-40, -20), QColor(10, 20, 30)));
        QCOMPARE(r.cel()->strokes().last().patch.rect(), QRect(-60, -30, 320, 160)); // no Backstage vale a área de trabalho
        const CelPtr moved = r.cel()->translated(r.doc.allocateContentId(), QPointF(7, -3), [&] { return r.doc.allocateStrokeId(); });
        QCOMPARE(moved->strokes().last().patch.origin, QPoint(-53, -33));
        QCOMPARE(moved->strokes().last().patch.pixels, r.cel()->strokes().last().patch.pixels);
    }

    // ================================================================================ conta-gotas
    void theEyedropperSamplesWhatIsVisible()
    {
        Rig r(QSize(200, 100), QRect(-50, -50, 300, 200));
        QCOMPARE(r.renderer.sampleColor(QPointF(10, 10)), paperColor()); // papel
        QVERIFY(r.stroke(dab(30, QColor(200, 0, 0)), {pen(50, 50), pen(60, 50)}));
        QCOMPARE(r.renderer.sampleColor(QPointF(55, 50)), QColor(200, 0, 0));
        Layer half = r.doc.layerAt(r.doc.currentLayerIndex()); // camada a 50%: mistura com o papel
        half.opacity = 0.5;
        r.doc.updateLayer(half.id, half);
        const QColor mixed = r.renderer.sampleColor(QPointF(55, 50));
        QVERIFY(mixed.red() < 230 && mixed.red() > 150 && mixed.blue() > 50);
        QCOMPARE(r.renderer.sampleColor(QPointF(-30, -30)).alpha(), 0); // Backstage vazio: nada
        QVERIFY(r.stroke(dab(20, QColor(0, 0, 200)), {pen(-30, -30), pen(-25, -30)}));
        QVERIFY(r.renderer.sampleColor(QPointF(-28, -30)).blue() > 0); // desenho no Backstage
    }

    // ================================================================================ transições e bordas
    void changingToolsDuringAStrokeOnlyAffectsTheNextStroke()
    {
        Rig r;
        r.engine.setBrush(dab(20, QColor(255, 0, 0)));
        QVERIFY(r.engine.beginStroke(pen(20, 50)));
        BrushSettings s = dab(20);
        s.tool = ToolType::Smudge;
        r.engine.setBrush(s); // trocar de ferramenta no meio
        r.engine.addSample(pen(80, 50));
        QVERIFY(r.engine.endStroke());
        QCOMPARE(r.cel()->strokes().last().brush.tool, ToolType::Brush); // o traço em andamento manteve o pincel
        QVERIFY(r.engine.beginStroke(pen(30, 50)));
        r.engine.addSample(pen(120, 50));
        QVERIFY(r.engine.endStroke());
        QCOMPARE(r.cel()->strokes().last().brush.tool, ToolType::Smudge);
        // ponta "borracha" da caneta com um pincel de carimbo: apaga com o mesmo formato
        r.engine.setBrush(dab(20));
        InputSample eraserTip = pen(50, 50);
        eraserTip.device = InputDevice::StylusEraser;
        QVERIFY(r.engine.beginStroke(eraserTip));
        r.engine.addSample(pen(52, 50));
        QVERIFY(r.engine.endStroke());
        QCOMPARE(r.cel()->strokes().last().brush.tool, ToolType::Eraser);
        QCOMPARE(r.cel()->strokes().last().brush.engine, BrushEngine::Dab);
        // preencher não é ferramenta de arraste
        BrushSettings f = dab(10);
        f.tool = ToolType::Fill;
        r.engine.setBrush(f);
        QVERIFY(!r.engine.beginStroke(pen(10, 10)));
    }

    void strokesAtTheCanvasEdgesAreClippedWithoutCrashing()
    {
        Rig stage(QSize(200, 100)); // sem Backstage: as bordas do canvas são o limite
        for (const BrushShape shape : {BrushShape::Round, BrushShape::Square, BrushShape::Chisel, BrushShape::Grain}) {
            BrushSettings b = dab(200, QColor(0, 120, 0));
            b.shape = shape;
            QVERIFY(stage.stroke(b, {pen(-500, -500), pen(0, 0), pen(199, 99), pen(5000, 5000)}));
        }
        BrushSettings s = dab(200);
        s.tool = ToolType::Smudge;
        QVERIFY2(!stage.stroke(s, {pen(0, 0), pen(199, 0), pen(199, 99)}), "misturar verde com verde não muda nada: não vai para o histórico");
        QVERIFY(stage.engine.fillAt(QPointF(0, 0), QColor(255, 255, 255))); // agora há o que misturar, encostado na borda
        BrushSettings stripe = dab(30, QColor(0, 0, 0));
        QVERIFY(stage.stroke(stripe, {pen(0, 50), pen(60, 50)}));
        QVERIFY(stage.stroke(s, {pen(0, 50), pen(199, 50), pen(199, 99)}));
        const CelRaster raster = stage.engine.cache().raster(*stage.cel());
        QVERIFY(QRect(0, 0, 200, 100).contains(raster.rect()));
        QCOMPARE(qAlpha(stage.px(0, 0)), 255);   // a borda não "puxa" transparência de fora do canvas
        QCOMPARE(qAlpha(stage.px(199, 99)), 255);
        QVERIFY(stage.area(QRect(0, 0, 200, 100)) == stage.replayed(QRect(0, 0, 200, 100)));
    }

    // ================================================================================ desenhos grandes
    void largeDrawingsUpdateOnlyTheDirtyRegionAndDeriveIncrementally()
    {
        Rig r(QSize(1920, 1080));
        QRandomGenerator rng(99);
        for (int k = 0; k < 300; ++k) { // muitos traços grandes
            BrushSettings b = dab(float(10 + rng.bounded(60)), QColor::fromRgb(rng.generate()));
            b.shape = BrushShape(rng.bounded(4));
            QList<InputSample> pts;
            for (int i = 0; i < 6; ++i)
                pts << pen(rng.bounded(1920), rng.bounded(1080), float(rng.generateDouble()));
            QVERIFY(r.stroke(b, pts));
        }
        const quint64 rendersBefore = r.engine.cache().renderCount();
        // um traço novo: cada amostra atualiza só a área perto da caneta
        QSignalSpy dirty(&r.engine, &DrawingEngine::celImageChanged);
        r.engine.setBrush(dab(30));
        QVERIFY(r.engine.beginStroke(pen(900, 500)));
        QElapsedTimer t;
        t.start();
        for (int i = 1; i <= 200; ++i)
            r.engine.addSample(pen(900 + i * 2, 500 + (i % 7)));
        const double perSampleMs = double(t.nsecsElapsed()) / 1e6 / 200;
        QVERIFY(r.engine.endStroke());
        qint64 largest = 0;
        for (const QList<QVariant>& args : dirty) {
            const QRect d = args.at(2).toRect();
            largest = qMax<qint64>(largest, qint64(d.width()) * d.height());
        }
        QVERIFY2(largest > 0 && largest < 80 * 80, qPrintable(QStringLiteral("maior área suja: %1 px").arg(largest)));
        QCOMPARE(r.engine.cache().renderCount(), rendersBefore); // nenhuma refação completa durante o desenho
        qInfo("custo por amostra num quadro 1920x1080 com 300 traços: %.3f ms (Debug)", perSampleMs);
        QVERIFY(perSampleMs < 50); // folga grande (Debug, 1 núcleo); a medição de verdade está no bench_stress
    }

    void theSmudgerNeverReadsOrWritesOutsideItsClip()
    {
        // A mistura só vê a área permitida (camada/quadro/área de trabalho), mesmo que a imagem seja maior que ela.
        QImage img(80, 40, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        for (int y = 0; y < 40; ++y)
            for (int x = 40; x < 80; ++x)
                img.setPixel(x, y, qPremultiply(qRgba(220, 30, 30, 255))); // vermelho só à direita, FORA do recorte
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 40; ++x)
                img.setPixel(x, y, qPremultiply(qRgba(30, 30, 220, 255))); // azul à esquerda, dentro
        const QImage before = img;
        BrushSettings b;
        b.engine = BrushEngine::Dab;
        b.tool = ToolType::Smudge;
        b.width = 16;
        b.strength = 0.9f;
        b.hardness = 1;
        Smudger smudger(b);
        DabWalker walker(b);
        const QRect clip(0, 0, 40, 40);
        for (int x = 70; x >= 10; x -= 2) // arrasta da direita (fora) para a esquerda (dentro)
            smudger.apply(img, QPoint(0, 0), clip, walker.makeDab(x, 20, 1.f, 0.f, 0.f));
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 80; ++x) {
                if (x >= 40)
                    QCOMPARE(img.pixel(x, y), before.pixel(x, y)); // fora do recorte: nada muda
                else
                    QVERIFY2(qRed(img.pixel(x, y)) < 60, qPrintable(QStringLiteral("vermelho vazou para %1,%2").arg(x).arg(y)));
            }
    }
};

QTEST_MAIN(TstPaint)
#include "tst_paint.moc"
