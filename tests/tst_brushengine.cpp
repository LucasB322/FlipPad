// Mega Update, Parte 2 — o MOTOR DE PINCÉIS novo e a LINHA VIVA, sem interface:
//  - curva de pressão, dispersão, variações de tamanho/opacidade/rotação, alinhamento ao caminho, velocidade, pontas
//    afinadas, fluxo (acúmulo), textura com pressão e escala, pontas de imagem (de fábrica e PNG do usuário), Blob;
//  - ao vivo == refazer com todos esses parâmetros (o que o usuário viu é o que fica salvo);
//  - linha viva: determinística, coerente entre traços, presa às pontas, dentro da caixa, cacheada por variação e
//    igual depois de salvar e reabrir;
//  - pincéis antigos: nenhum campo novo no arquivo (projetos antigos continuam iguais).
#include <cmath>

#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtTest>

#include "app/BrushTipSync.h"
#include "brushes/BrushPreset.h"
#include "domain/BrushJson.h"
#include "drawing/BrushDabs.h"
#include "drawing/BrushTips.h"
#include "drawing/LineBoil.h"
#include "drawing/StrokeRenderer.h"
#include "history/Commands.h"
#include "history/UndoStack.h"
#include "persistence/ProjectContainer.h"
#include "persistence/ProjectSerializer.h"
#include "rendering/FrameRenderer.h"

using namespace flippad;

namespace {

InputSample pen(double x, double y, float pressure = 1.f)
{
    InputSample s;
    s.position = QPointF(x, y);
    s.pressure = pressure;
    s.hasPressure = true;
    s.device = InputDevice::Stylus;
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

QList<InputSample> line(QPointF a, QPointF b, int n = 24, float pressure = 1.f)
{
    QList<InputSample> out;
    for (int i = 0; i <= n; ++i)
        out << pen(a.x() + (b.x() - a.x()) * i / n, a.y() + (b.y() - a.y()) * i / n, pressure);
    return out;
}

struct Rig {
    AnimationDocument doc;
    DrawingEngine engine{&doc};
    UndoStack undo;

    explicit Rig(QSize canvas = QSize(240, 140), int frames = 2)
        : doc([&] {
            AnimationSettings s;
            s.canvasWidth = canvas.width();
            s.canvasHeight = canvas.height();
            return s;
        }(), frames)
    {
        QObject::connect(&engine, &DrawingEngine::strokeFinished, &doc,
                         [this](quint64 f, quint64 l, const CelPtr& before, const CelPtr& after) {
                             undo.push(std::make_unique<SetCelCommand>(&doc, f, l, before, after, QStringLiteral("traço")));
                         });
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
    QRect canvas() const { return QRect(0, 0, doc.settings().canvasWidth, doc.settings().canvasHeight); }
    // o que a tela mostra (cache) no quadro atual
    QImage area(QRect r)
    {
        QImage out(r.size(), QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        const CelRaster raster = engine.celRaster(doc.currentFrameId(), doc.currentLayerId());
        if (!raster.isNull()) {
            QPainter p(&out);
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.drawImage(raster.origin - r.topLeft(), raster.image);
        }
        return out;
    }
    QImage replayed(QRect r, int frameIndex = -1) // refeito do zero (com a linha viva do quadro, se pedido)
    {
        QImage out(r.size(), QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        if (const CelPtr c = cel())
            StrokeRenderer::replayAt(out, r.topLeft(), frameIndex < 0 ? c->strokes() : boil::animate(c->strokes(), frameIndex));
        return out;
    }
};

int inkPixels(const QImage& img, int minAlpha = 40)
{
    int n = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            n += qAlpha(img.pixel(x, y)) >= minAlpha;
    return n;
}

// altura da tinta numa coluna (espessura do traço horizontal ali)
int columnThickness(const QImage& img, int x)
{
    int n = 0;
    for (int y = 0; y < img.height(); ++y)
        n += qAlpha(img.pixel(x, y)) >= 100;
    return n;
}

QRect inkRect(const QImage& img)
{
    QRect r;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            if (qAlpha(img.pixel(x, y)) > 0)
                r |= QRect(x, y, 1, 1);
    return r;
}

} // namespace

class TstBrushEngine : public QObject {
    Q_OBJECT
private slots:
    // ================================================================================ pressão
    void pressureCurvesBendTheResponseButKeepTheEnds()
    {
        BrushSettings b;
        QVERIFY(b.linearPressure());
        for (float p : {0.f, 0.13f, 0.5f, 0.87f, 1.f})
            QCOMPARE(b.curvedPressure(p), p); // a reta não muda nada (traços antigos iguais)
        BrushSettings soft = b;
        soft.pressureCurve = {0.1f, 0.6f, 0.4f, 0.95f}; // pouca força já pinta forte
        BrushSettings firm = b;
        firm.pressureCurve = {0.6f, 0.05f, 0.9f, 0.4f}; // precisa apertar
        QVERIFY(soft.curvedPressure(0.3f) > 0.5f);
        QVERIFY(firm.curvedPressure(0.3f) < 0.15f);
        for (const BrushSettings& c : {soft, firm}) {
            QVERIFY(c.curvedPressure(0.f) < 0.01f);
            QVERIFY(c.curvedPressure(1.f) > 0.99f);
            float last = -1.f;
            for (int i = 0; i <= 50; ++i) { // sempre crescente
                const float v = c.curvedPressure(float(i) / 50.f);
                QVERIFY(v >= last - 1e-5f);
                last = v;
            }
        }
        // e a curva muda a espessura de verdade: mesma pressão 0,3, traço mais grosso com a curva suave
        Rig a, c;
        BrushSettings thin = dab(30);
        thin.pressureSize = 1.f;
        BrushSettings thick = thin;
        thick.pressureCurve = soft.pressureCurve;
        QVERIFY(a.stroke(thin, line({20, 70}, {220, 70}, 20, 0.3f)));
        QVERIFY(c.stroke(thick, line({20, 70}, {220, 70}, 20, 0.3f)));
        QVERIFY(columnThickness(c.area(c.canvas()), 120) > columnThickness(a.area(a.canvas()), 120) + 6);
    }

    // ================================================================================ ao vivo == refazer
    void liveEqualsReplayWithEveryNewParameter()
    {
        QRandomGenerator rng(2027);
        const QList<tips::TipInfo> builtinTips = tips::builtin();
        for (int scene = 0; scene < 24; ++scene) {
            Rig r;
            for (int k = 0; k < 5; ++k) {
                BrushSettings b = dab(float(4 + rng.bounded(30)), QColor::fromRgb(rng.bounded(256), rng.bounded(256), rng.bounded(256), 255));
                b.opacity = float(0.3 + rng.generateDouble() * 0.7);
                b.hardness = float(rng.generateDouble());
                b.spacing = float(0.05 + rng.generateDouble() * 0.6);
                b.scatter = float(rng.generateDouble() * 2);
                b.sizeJitter = float(rng.generateDouble());
                b.opacityJitter = float(rng.generateDouble());
                b.angleJitter = float(rng.generateDouble());
                b.followPath = rng.bounded(2);
                b.speedSize = float(rng.generateDouble() * 2 - 1);
                b.taperStart = float(rng.bounded(80));
                b.flow = rng.bounded(2) ? 1.f : float(0.1 + rng.generateDouble() * 0.8);
                b.grain = float(rng.generateDouble());
                b.pressureGrain = float(rng.generateDouble());
                b.pressureScatter = float(rng.generateDouble());
                b.pressureRoundness = float(rng.generateDouble());
                b.roundness = float(0.3 + rng.generateDouble() * 0.7);
                b.grainScale = float(0.5 + rng.generateDouble() * 2.5);
                b.pressureCurve = {float(rng.generateDouble()), float(rng.generateDouble()), float(rng.generateDouble()),
                                   float(rng.generateDouble())};
                if (rng.bounded(2))
                    b.tip = builtinTips.at(rng.bounded(int(builtinTips.size()))).id;
                if (rng.bounded(4) == 0)
                    b.tool = ToolType::Eraser;
                QList<InputSample> pts;
                const int n = 2 + rng.bounded(20);
                for (int i = 0; i < n; ++i)
                    pts << pen(rng.bounded(240), rng.bounded(140), float(rng.generateDouble()));
                r.stroke(b, pts);
            }
            if (!r.cel())
                continue;
            const QImage live = r.area(r.canvas());
            QVERIFY2(live == r.replayed(r.canvas()), qPrintable(QStringLiteral("cena %1: ao vivo difere do refazer").arg(scene)));
            r.engine.cache().clear();
            QVERIFY(r.area(r.canvas()) == live);
        }
    }

    void strokesThatFinishAtTheEndMatchTheReplay()
    {
        // afinar o fim e o Blob só ficam prontos ao soltar a caneta: o raster salvo é refeito com o traço inteiro
        for (int kind = 0; kind < 2; ++kind) {
            Rig r;
            BrushSettings b = dab(18);
            if (kind == 0)
                b.taperEnd = 80;
            else
                b.blob = true;
            QList<InputSample> loop;
            for (int i = 0; i <= 40; ++i) {
                const double a = 2 * 3.14159265358979 * i / 40;
                loop << pen(120 + std::cos(a) * 50, 70 + std::sin(a) * 40);
            }
            QVERIFY(r.stroke(b, kind == 0 ? line({20, 70}, {220, 70}) : loop));
            QVERIFY(r.area(r.canvas()) == r.replayed(r.canvas()));
        }
    }

    // ================================================================================ cada parâmetro faz o que diz
    void tapersThinBothEnds()
    {
        Rig r;
        BrushSettings b = dab(24);
        b.taperStart = 70;
        b.taperEnd = 70;
        QVERIFY(r.stroke(b, line({20, 70}, {220, 70}, 40)));
        const QImage img = r.area(r.canvas());
        const int middle = columnThickness(img, 120);
        QVERIFY(middle >= 20);
        QVERIFY2(columnThickness(img, 28) < middle / 2, "o começo não afinou");
        QVERIFY2(columnThickness(img, 212) < middle / 2, "o fim não afinou");
    }

    void scatterSpreadsInsideTheContentBox()
    {
        Rig plain, scattered;
        BrushSettings b = dab(6);
        b.spacing = 0.5f;
        QVERIFY(plain.stroke(b, line({30, 70}, {210, 70})));
        b.scatter = 3.f;
        QVERIFY(scattered.stroke(b, line({30, 70}, {210, 70})));
        const QRect a = inkRect(plain.area(plain.canvas())), c = inkRect(scattered.area(scattered.canvas()));
        QVERIFY2(c.height() > a.height() * 3, qPrintable(QStringLiteral("%1 x %2").arg(c.height()).arg(a.height())));
        // tudo o que foi pintado cabe na caixa do conteúdo (o raster e as miniaturas dependem disso)
        QVERIFY(scattered.cel()->bounds().contains(c));
    }

    void sizeJitterAndFlowChangeTheMarks()
    {
        // carimbos separados (espaçamento 2 diâmetros): com variação, os tamanhos diferem
        Rig fixed, jittered;
        BrushSettings b = dab(12);
        b.spacing = 1.5f;
        QVERIFY(fixed.stroke(b, line({20, 70}, {220, 70})));
        b.sizeJitter = 1.f;
        QVERIFY(jittered.stroke(b, line({20, 70}, {220, 70})));
        QSet<int> heightsFixed, heightsJittered;
        const QImage f = fixed.area(fixed.canvas()), j = jittered.area(jittered.canvas());
        for (int x = 20; x < 220; ++x) {
            if (columnThickness(f, x))
                heightsFixed.insert(columnThickness(f, x));
            if (columnThickness(j, x))
                heightsJittered.insert(columnThickness(j, x));
        }
        QVERIFY(heightsJittered.size() > heightsFixed.size() + 3);
        // fluxo baixo: o traço que passa duas vezes no mesmo lugar acumula; fluxo 1 não
        for (float flow : {1.f, 0.25f}) {
            Rig r;
            BrushSettings s = dab(20, QColor(0, 0, 0));
            s.hardness = 0.f;
            s.flow = flow;
            QList<InputSample> back = line({40, 70}, {200, 70});
            QList<InputSample> forth = line({200, 70}, {40, 70});
            back.append(forth.mid(1));
            QVERIFY(r.stroke(s, back));
            Rig once;
            QVERIFY(once.stroke(s, line({40, 70}, {200, 70})));
            const int twice = qAlpha(r.area(r.canvas()).pixel(120, 76)), single = qAlpha(once.area(once.canvas()).pixel(120, 76));
            if (flow == 1.f)
                QCOMPARE(twice, single);
            else
                QVERIFY2(twice > single + 10, qPrintable(QStringLiteral("%1 vs %2").arg(twice).arg(single)));
        }
    }

    void followPathTurnsTheTipWithTheStroke()
    {
        // ponta chata e fina: alinhada ao caminho, a espessura de um traço horizontal e de um vertical é a mesma
        const auto thickness = [](bool follow, bool vertical) {
            Rig r;
            BrushSettings b = dab(24);
            b.roundness = 0.2f;
            b.angle = 90;
            b.followPath = follow;
            r.stroke(b, vertical ? line({120, 10}, {120, 130}) : line({20, 70}, {220, 70}));
            const QRect ink = inkRect(r.area(r.canvas()));
            return vertical ? ink.width() : ink.height();
        };
        QVERIFY(std::abs(thickness(true, false) - thickness(true, true)) <= 2);
        QVERIFY(std::abs(thickness(false, false) - thickness(false, true)) > 10); // sem alinhar: muda com a direção
    }

    // ================================================================================ pontas de imagem
    void builtinTipsAreOriginalDeterministicAndStampTheirShape()
    {
        const QList<tips::TipInfo> all = tips::builtin();
        QVERIFY(all.size() >= 30);
        QSet<QString> categories;
        for (const tips::TipInfo& t : all) {
            categories.insert(t.category);
            const QImage m = tips::mask(t.id);
            QVERIFY2(!m.isNull() && m.format() == QImage::Format_Alpha8, qPrintable(t.id));
            QVERIFY2(inkPixels(m.convertToFormat(QImage::Format_ARGB32_Premultiplied), 1) > 100, qPrintable(t.id));
            QVERIFY(tips::mask(t.id) == m); // pedir de novo dá a mesma imagem
        }
        QCOMPARE(categories, (QSet<QString>{"Natureza", "Cenários", "Texturas", "Elementos"}));
        // um carimbo só (espaçamento grande) da estrela: o centro pinta, o vão entre duas pontas não
        Rig r;
        BrushSettings b = dab(100, QColor(0, 0, 0));
        b.tip = QStringLiteral("flippad.tip.estrela@1");
        b.spacing = 5.f;
        QVERIFY(r.stroke(b, {pen(120, 70)}));
        const QImage img = r.area(r.canvas());
        QVERIFY(qAlpha(img.pixel(120, 72)) > 200);
        QVERIFY(qAlpha(img.pixel(120 + 30, 70 - 30)) < 30); // entre as pontas de cima e da direita
        QVERIFY(qAlpha(img.pixel(120, 70 - 42)) > 150);     // a ponta de cima
    }

    void userPngTipsUseAlphaOrDarknessAndTravelWithTheProject()
    {
        // com transparência: vale o alfa (a cor não importa)
        QImage withAlpha(40, 40, QImage::Format_ARGB32);
        withAlpha.fill(Qt::transparent);
        QPainter(&withAlpha).fillRect(10, 10, 20, 20, QColor(255, 255, 0)); // amarelo opaco num fundo transparente
        QString error;
        const QString a = tips::addImage(withAlpha, &error);
        QVERIFY2(a.startsWith("sha1-"), qPrintable(error));
        QCOMPARE(tips::mask(a).size(), QSize(20, 20)); // as bordas vazias saem
        // sem transparência: o escuro pinta
        QImage noAlpha(30, 30, QImage::Format_RGB32);
        noAlpha.fill(Qt::white);
        QPainter(&noAlpha).fillRect(5, 5, 10, 20, Qt::black);
        const QString b = tips::addImage(noAlpha, &error);
        QCOMPARE(tips::mask(b).size(), QSize(10, 20));
        QImage white(10, 10, QImage::Format_RGB32);
        white.fill(Qt::white);
        QVERIFY(tips::addImage(white, &error).isEmpty());
        QVERIFY(error.contains("branca"));
        // o formato próprio confere o conteúdo
        QVERIFY(tips::registerEncoded(a, tips::encode(tips::mask(a)), &error));
        QVERIFY(!tips::registerEncoded(a, tips::encode(tips::mask(b)), &error));
        // desenhar com a ponta do usuário, salvar e reabrir: a ponta vai junto no projeto
        Rig r;
        BrushSettings brush = dab(30, QColor(0, 0, 200));
        brush.tip = a;
        QVERIFY(r.stroke(brush, line({30, 70}, {210, 70})));
        const QImage before = r.area(r.canvas());
        syncProjectTips(r.doc);
        QCOMPARE(r.doc.brushTips().size(), 1);
        QTemporaryDir dir;
        const QString path = dir.filePath("ponta.flipad");
        QVERIFY(ProjectSerializer::save(r.doc, path, &error));
        const QJsonObject json = QJsonDocument::fromJson(container::jsonOfFile(path)).object();
        QCOMPARE(json.value("brushTips").toArray().size(), 1);
        QCOMPARE(json.value("brushTips").toArray().at(0).toObject().value("id").toString(), a);
        LoadResult loaded = ProjectSerializer::load(path);
        QVERIFY2(loaded.document, qPrintable(loaded.error));
        QCOMPARE(loaded.document->brushTips().size(), 1);
        registerProjectTips(*loaded.document);
        DrawingEngine engine(loaded.document.get());
        const CelPtr cel = loaded.document->cel(loaded.document->currentFrameId(), loaded.document->currentLayerId());
        QImage after(r.canvas().size(), QImage::Format_ARGB32_Premultiplied);
        after.fill(Qt::transparent);
        StrokeRenderer::replayAt(after, QPoint(0, 0), cel->strokes());
        QVERIFY(after == before);
        // um projeto sem pontas do usuário não ganha o campo
        Rig plain;
        QVERIFY(plain.stroke(dab(10), line({30, 70}, {210, 70})));
        syncProjectTips(plain.doc);
        QVERIFY(ProjectSerializer::save(plain.doc, dir.filePath("simples.flipad"), &error));
        QVERIFY(!QJsonDocument::fromJson(container::jsonOfFile(dir.filePath("simples.flipad"))).object().contains("brushTips"));
    }

    // ================================================================================ Blob
    void blobFillsTheShapeTheStrokeEncloses()
    {
        Rig r;
        BrushSettings b = dab(6, QColor(20, 120, 20));
        b.blob = true;
        QList<InputSample> loop;
        for (int i = 0; i <= 48; ++i) {
            const double a = 2 * 3.14159265358979 * i / 48;
            loop << pen(120 + std::cos(a) * 50, 70 + std::sin(a) * 40);
        }
        QVERIFY(r.stroke(b, loop));
        const QImage img = r.area(r.canvas());
        QCOMPARE(qAlpha(img.pixel(120, 70)), 255); // o miolo encheu
        QCOMPARE(qAlpha(img.pixel(10, 10)), 0);    // fora, nada
        // sem Blob, o miolo fica vazio
        Rig ring;
        b.blob = false;
        QVERIFY(ring.stroke(b, loop));
        QCOMPARE(qAlpha(ring.area(ring.canvas()).pixel(120, 70)), 0);
    }

    // ================================================================================ os 3 baldes
    void theThreeBucketsFillDifferently()
    {
        // um anel preto com uma falha de ~8 px à direita (12 px de arco menos as pontas redondas)
        const auto ring = [](Rig& r) {
            BrushSettings b = dab(4, QColor(0, 0, 0));
            b.hardness = 1.f;
            QList<InputSample> pts;
            for (int i = 0; i <= 120; ++i) {
                const double a = 0.15 + (2 * 3.14159265358979 - 0.3) * i / 120; // deixa 0,3 rad aberto
                pts << pen(120 + std::cos(a) * 40, 70 + std::sin(a) * 40);
            }
            QVERIFY(r.stroke(b, pts));
        };
        const QPointF inside(120, 70), outside(10, 10);
        // normal: vaza pela falha e enche tudo
        {
            Rig r;
            ring(r);
            QVERIFY(r.engine.fillAt(inside, QColor(0, 160, 0), 32, DrawingEngine::FillMode::Region, 0));
            const QImage img = r.area(r.canvas());
            QVERIFY(qAlpha(img.pixel(int(outside.x()), int(outside.y()))) > 200);
        }
        // fecha falhas: fica dentro e encosta na linha
        {
            Rig r;
            ring(r);
            QVERIFY(r.engine.fillAt(inside, QColor(0, 160, 0), 32, DrawingEngine::FillMode::CloseGaps, 10));
            const QImage img = r.area(r.canvas());
            QCOMPARE(qAlpha(img.pixel(int(outside.x()), int(outside.y()))), 0);
            QCOMPARE(qGreen(img.pixel(120, 70)), 160);
            QCOMPARE(qAlpha(img.pixel(120 + 36, 70)), 255); // perto da linha, por dentro: cheio
            QCOMPARE(r.undo.count(), 2);
        }
        // todas as camadas: o anel numa camada, a cor numa camada vazia por cima — só dentro do anel
        {
            Rig r;
            BrushSettings b = dab(4, QColor(0, 0, 0));
            QList<InputSample> closed;
            for (int i = 0; i <= 120; ++i) {
                const double a = 2 * 3.14159265358979 * i / 120;
                closed << pen(120 + std::cos(a) * 40, 70 + std::sin(a) * 40);
            }
            QVERIFY(r.stroke(b, closed));
            Layer color;
            color.id = r.doc.allocateLayerId();
            color.name = QStringLiteral("Cor");
            QVERIFY(r.doc.insertLayer(r.doc.layerCount(), color));
            QVERIFY(r.doc.setCurrentLayerId(color.id));
            Rig plain; // na camada vazia, o balde normal enche tudo
            QVERIFY(plain.engine.fillAt(inside, QColor(200, 0, 0), 32, DrawingEngine::FillMode::Region, 0));
            QVERIFY(qAlpha(plain.area(plain.canvas()).pixel(10, 10)) > 200);
            QVERIFY(r.engine.fillAt(inside, QColor(200, 0, 0), 32, DrawingEngine::FillMode::AllLayers, 0));
            const QImage img = r.area(r.canvas()); // a camada "Cor"
            QCOMPARE(qAlpha(img.pixel(10, 10)), 0);
            QCOMPARE(qRed(img.pixel(120, 70)), 200);
            // a camada das linhas não mudou
            QVERIFY(r.doc.cel(r.doc.currentFrameId(), color.id));
        }
    }

    // ================================================================================ arquivo
    void newFieldsRoundTripAndOldBrushesStayUntouched()
    {
        BrushSettings b = dab(12);
        b.scatter = 1.25f;
        b.sizeJitter = 0.5f;
        b.opacityJitter = 0.25f;
        b.angleJitter = 0.75f;
        b.followPath = true;
        b.speedSize = -0.5f;
        b.taperStart = 30;
        b.taperEnd = 40;
        b.flow = 0.4f;
        b.pressureGrain = 0.3f;
        b.pressureScatter = 0.6f;
        b.pressureRoundness = 0.2f;
        b.grainScale = 2.f;
        b.pressureCurve = {0.1f, 0.5f, 0.6f, 0.9f};
        b.tip = QStringLiteral("flippad.tip.folha@1");
        b.blob = true;
        b.animation = StrokeAnimation::preset(LineAnimation::Organic);
        b.animation.seed = 4242;
        QJsonObject o;
        brushv3::write(b, o);
        BrushSettings back = dab(12);
        QString error;
        QVERIFY2(brushv3::read(o, &back, &error), qPrintable(error));
        QVERIFY(back == b);
        // fora da faixa: recusado com o motivo
        QJsonObject bad = o;
        bad["scatter"] = 99;
        QVERIFY(!brushv3::read(bad, &back, &error));
        QVERIFY(error.contains("scatter"));
        // no projeto
        Rig r;
        QVERIFY(r.stroke(b, line({30, 70}, {210, 70})));
        QVERIFY(r.stroke(dab(8), line({30, 40}, {210, 40}))); // um pincel sem nada novo
        QTemporaryDir dir;
        QVERIFY(ProjectSerializer::save(r.doc, dir.filePath("p.flipad"), &error));
        LoadResult loaded = ProjectSerializer::load(dir.filePath("p.flipad"));
        QVERIFY2(loaded.document, qPrintable(loaded.error));
        const QList<Stroke> strokes = loaded.document->cel(loaded.document->currentFrameId(), loaded.document->currentLayerId())->strokes();
        QCOMPARE(strokes.size(), 2);
        QVERIFY(strokes[0].brush == r.cel()->strokes()[0].brush);
        QVERIFY(strokes[1].brush.hasDefaultV3());
        const QByteArray json = container::jsonOfFile(dir.filePath("p.flipad"));
        QCOMPARE(json.count("\"scatter\""), 1); // só o traço novo tem os campos da Parte 2
        // na biblioteca de pincéis (.flipbrush): descrição e ponta do usuário viajam junto
        BrushPreset p;
        p.id = "teste";
        p.name = "Teste";
        p.category = "Meus pincéis";
        p.settings = b;
        p.description = "Para testar";
        p.tipData = QByteArray("dados");
        const auto pb = brushjson::fromJson(brushjson::toJson(p), &error);
        QVERIFY2(pb, qPrintable(error));
        QJsonObject fromPreset, original; // a predefinição não guarda cor nem ferramenta (vêm do uso): compara o resto
        brushv3::write(pb->settings, fromPreset);
        brushv3::write(b, original);
        QCOMPARE(fromPreset, original);
        QCOMPARE(pb->description, p.description);
        QCOMPARE(pb->tipData, p.tipData);
    }

    // ================================================================================ linha viva
    void boilPhasesCycleDeterministically()
    {
        StrokeAnimation a = StrokeAnimation::preset(LineAnimation::LineBoil); // a cada 2 quadros, 3 variações
        QCOMPARE(a.every, 2);
        QList<quint32> variants;
        for (int f = 0; f < 12; ++f)
            variants << boil::phaseAt(a, f).variant;
        QCOMPARE(variants, (QList<quint32>{0, 0, 1, 1, 2, 2, 0, 0, 1, 1, 2, 2}));
        QCOMPARE(boil::variantKey(a, 0), boil::variantKey(a, 6)); // mesma variação = mesma chave (cache)
        QVERIFY(boil::variantKey(a, 0) != boil::variantKey(a, 2));
        a.randomness = 1.f; // sempre nova
        QVERIFY(boil::variantKey(a, 0) != boil::variantKey(a, 6));
        StrokeAnimation hand = StrokeAnimation::preset(LineAnimation::HandDrawn);
        QCOMPARE(boil::variantKey(hand, 0), boil::variantKey(hand, 37)); // irregular, mas parada no tempo
        StrokeAnimation organic = StrokeAnimation::preset(LineAnimation::Organic); // passa suavemente
        QVERIFY(boil::phaseAt(organic, 1).blend > 0.f);
        QVERIFY(StrokeAnimation().isStatic()); // o padrão: parado
    }

    void animatedStrokesMoveCoherentlyAndStayInTheirBox()
    {
        BrushSettings b = dab(6);
        b.animation = StrokeAnimation::preset(LineAnimation::LineBoil);
        b.animation.amount = 1.f;
        b.animation.position = 1.f;
        b.animation.edge = 0.f;     // só o campo: dois traços que se cruzam andam juntos
        b.animation.stability = 0.f;
        Stroke h, v;
        h.brush = v.brush = b;
        for (int i = 0; i <= 20; ++i) {
            h.points << StrokePoint{float(20 + i * 10), 70.f, 1.f, 0.f, 0.f};
            v.points << StrokePoint{120.f, float(i * 7), 1.f, 0.f, 0.f};
        }
        const Stroke h2 = boil::animate(h, 2), v2 = boil::animate(v, 2);
        // os pontos que estavam em (120, 70) nos dois traços continuam juntos (o campo depende só da posição). Os pontos
        // originais ficam nos índices múltiplos do adensamento: 10 px em 4 pedaços (h) e 7 px em 3 (v)
        QCOMPARE(h.points[10].x, 120.f);
        QCOMPARE(v.points[10].y, 70.f);
        const StrokePoint ph = h2.points[40], pv = v2.points[30];
        QVERIFY2(std::hypot(double(ph.x - pv.x), double(ph.y - pv.y)) < 0.01, qPrintable(QStringLiteral("%1,%2 x %3,%4").arg(ph.x).arg(ph.y).arg(pv.x).arg(pv.y)));
        QVERIFY(std::hypot(ph.x - 120.0, ph.y - 70.0) > 0.5); // e não ficaram parados
        // moveu de verdade, e dentro do limite que a caixa do traço reserva
        double moved = 0;
        const QRect box = CelContent::strokeBounds(h);
        for (const StrokePoint& p : h2.points) {
            QVERIFY(box.contains(QPoint(int(p.x), int(p.y))));
            moved = std::max(moved, std::abs(p.y - 70.0));
        }
        QVERIFY(moved > 1.0);
        QVERIFY(moved <= b.animation.maxDisplacement(b.width));
        // determinístico, e quadros da mesma variação são iguais
        QVERIFY(boil::animate(h, 2).points == h2.points);
        QVERIFY(boil::animate(h, 8).points == h2.points);
        QVERIFY(boil::animate(h, 4).points != h2.points);
        // estabilidade alta prende as pontas
        Stroke pinned = h;
        pinned.brush.animation.stability = 1.f;
        const Stroke p2 = boil::animate(pinned, 2);
        QVERIFY(std::hypot(p2.points.first().x - 20.0, p2.points.first().y - 70.0) < 0.01);
        // mistura, balde e texto nunca se movem
        Stroke fill = h;
        fill.brush.tool = ToolType::Fill;
        fill.patch = RasterPatch{QPoint(0, 0), QSize(1, 1), QByteArray(4, '\xff')};
        QVERIFY(boil::animate(fill, 2) == fill);
    }

    void animatedCelsRenderPerFrameFromTheCacheAndSurviveReopening()
    {
        Rig r(QSize(240, 140), 8);
        BrushSettings b = dab(8, QColor(0, 0, 0));
        b.animation = StrokeAnimation::preset(LineAnimation::LineBoil);
        b.animation.amount = 1.f;
        QVERIFY(r.stroke(b, line({30, 70}, {210, 70})));
        QVERIFY(r.cel()->isAnimated());
        // o mesmo conteúdo em todos os quadros (desenho "segurado"): cada quadro mostra a variação dele
        const CelPtr cel = r.cel();
        for (int f = 1; f < 8; ++f)
            r.doc.setCel(r.doc.frameAt(f).id(), r.doc.currentLayerId(), cel);
        const auto at = [&](int f) { return r.engine.celRaster(r.doc.frameAt(f).id(), r.doc.currentLayerId()); };
        const QImage f0 = r.engine.cache().fullImage(at(0)), f2 = r.engine.cache().fullImage(at(2));
        QVERIFY(f0 != f2);
        const quint64 renders = r.engine.cache().variantRenderCount();
        QVERIFY(r.engine.cache().fullImage(at(6)) == f0); // ciclo de 3 variações a cada 2 quadros: 6 = 0
        QCOMPARE(r.engine.cache().variantRenderCount(), renders); // veio do cache
        QVERIFY(f0 == [&] { // igual a refazer do zero a variação daquele quadro
            QImage img(r.canvas().size(), QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            StrokeRenderer::replayAt(img, QPoint(0, 0), boil::animate(cel->strokes(), 0));
            return img;
        }());
        // desenhar por cima de um desenho vivo: nada pula, e o resultado é o refazer da variação do quadro atual
        r.doc.setCurrentIndex(2);
        QVERIFY(r.stroke(dab(5, QColor(255, 0, 0)), line({60, 20}, {60, 120})));
        QVERIFY(r.area(r.canvas()) == r.replayed(r.canvas(), 2));
        // salvar e reabrir: a mesma animação, os mesmos pixels
        QTemporaryDir dir;
        QString error;
        QVERIFY(ProjectSerializer::save(r.doc, dir.filePath("vivo.flipad"), &error));
        LoadResult loaded = ProjectSerializer::load(dir.filePath("vivo.flipad"));
        QVERIFY2(loaded.document, qPrintable(loaded.error));
        DrawingEngine engine(loaded.document.get());
        const CelRaster again = engine.celRaster(loaded.document->frameAt(0).id(), loaded.document->currentLayerId());
        QVERIFY(engine.cache().fullImage(again) == f0);
    }

    void layerWarpIsDeterministicAndBounded()
    {
        QImage img(120, 80, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter(&img).fillRect(40, 30, 40, 20, Qt::black);
        StrokeAnimation a = StrokeAnimation::preset(LineAnimation::LineBoil);
        a.amount = 1.f;
        const QImage w0 = boil::warp(img, QPoint(0, 0), a, 0, 1.0);
        QCOMPARE(w0.size(), img.size());
        QVERIFY(w0 != img);
        QVERIFY(boil::warp(img, QPoint(0, 0), a, 0, 1.0) == w0);
        QVERIFY(boil::warp(img, QPoint(0, 0), a, 6, 1.0) == w0);
        QVERIFY(boil::warp(img, QPoint(0, 0), a, 2, 1.0) != w0);
        // a tinta não anda mais que o alcance declarado
        const QRect ink = inkRect(w0);
        const int reach = boil::warpReach(a);
        QVERIFY(QRect(40 - reach, 30 - reach, 40 + 2 * reach, 20 + 2 * reach).contains(ink));
        QVERIFY(boil::warp(img, QPoint(0, 0), StrokeAnimation(), 3, 1.0) == img); // parada: nada muda
    }
};

QTEST_MAIN(TstBrushEngine)
#include "tst_brushengine.moc"
