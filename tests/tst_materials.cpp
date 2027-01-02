// Coleção Papercraft (dez/2026): os pincéis que desenham peças de papel, papelão, cartolina e papel amassado, no MOTOR:
//  - ao vivo == refazer, em qualquer pincel, espessura, pressão e recorte (o que se viu é o que fica salvo e exportado);
//  - a peça nunca passa da caixa do traço; a textura anda, gira e cresce com ela;
//  - quadros: a enésima peça de cada quadro sai da mesma folha; quadro repetido, copiado ou reaberto = os mesmos pixels;
//  - camadas, borracha, opacidade, desfazer, linha viva, miniatura e composição do quadro usam o caminho de sempre;
//  - arquivo: v7 só quando há material; sem ele, o projeto continua v6, igual ao de antes;
//  - o registro é aberto: um material novo (madeira) entra com uma ficha, sem mexer no motor.
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>
#include <set>

#include "brushes/BrushCollections.h"
#include "brushes/BrushLibrary.h"
#include "domain/BrushJson.h"
#include "drawing/LineBoil.h"
#include "drawing/MaterialStroke.h"
#include "drawing/StrokeRenderer.h"
#include "history/Commands.h"
#include "history/UndoStack.h"
#include "materials/Material.h"
#include "materials/MaterialPainter.h"
#include "persistence/ProjectSerializer.h"
#include "rendering/FrameRenderer.h"

using namespace flippad;

namespace {

constexpr double kPi = 3.14159265358979323846;

InputSample pen(double x, double y, float pressure = 1.f)
{
    InputSample s;
    s.position = QPointF(x, y);
    s.pressure = pressure;
    s.hasPressure = true;
    s.device = InputDevice::Stylus;
    return s;
}

// uma linha ondulada, com pressão, em amostras irregulares como as de uma caneta de verdade
QList<InputSample> wave(QPointF from, double length, double height, int n = 40)
{
    QList<InputSample> out;
    for (int i = 0; i <= n; ++i) {
        const double t = std::min(1.0, (i + 0.35 * std::sin(i * 2.1)) / n);
        out << pen(from.x() + t * length, from.y() + std::sin(t * 2 * kPi) * height, float(0.3 + 0.7 * std::sin(t * kPi)));
    }
    return out;
}

QList<InputSample> loop(QPointF c, double r, int n = 48)
{
    QList<InputSample> out;
    for (int i = 0; i <= n; ++i)
        out << pen(c.x() + std::cos(2 * kPi * i / n) * r, c.y() + std::sin(2 * kPi * i / n) * r * 0.8);
    return out;
}

struct Rig {
    AnimationDocument doc;
    DrawingEngine engine{&doc};
    UndoStack undo;

    explicit Rig(QSize canvas = QSize(520, 300), int frames = 2)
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
    bool stroke(const BrushSettings& b, const QList<InputSample>& pts, bool look = false)
    {
        engine.setBrush(b);
        if (!engine.beginStroke(pts.first()))
            return false;
        for (int i = 1; i < pts.size(); ++i) {
            engine.addSample(pts.at(i));
            if (look && i % 3 == 0) // a tela olha no meio do traço, uma vez a cada poucas amostras
                engine.celRaster(doc.currentFrameId(), doc.currentLayerId());
        }
        return engine.endStroke();
    }
    CelPtr cel() const { return doc.cel(doc.currentFrameId(), doc.currentLayerId()); }
    QRect canvas() const { return QRect(0, 0, doc.settings().canvasWidth, doc.settings().canvasHeight); }
    QImage shown() // o que a tela mostra (cache)
    {
        QImage out(canvas().size(), QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        const CelRaster raster = engine.celRaster(doc.currentFrameId(), doc.currentLayerId());
        if (!raster.isNull()) {
            QPainter p(&out);
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.drawImage(raster.origin, raster.image);
        }
        return out;
    }
    QImage replayed(const QRect& r) const // refeito do zero, só este pedaço
    {
        QImage out(r.size(), QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        if (const CelPtr c = cel())
            StrokeRenderer::replayAt(out, r.topLeft(), c->strokes());
        return out;
    }
};

BrushSettings brushFor(const materials::Material& m, float width, const QColor& color = QColor())
{
    BrushSettings b;
    b.engine = BrushEngine::Dab;
    b.width = width;
    b.color = QColor::fromRgba((color.isValid() ? color : m.natural).rgba());
    b.spacing = m.brush.spacing;
    b.pressureSize = m.brush.pressure;
    b.blob = m.brush.closed;
    if (m.brush.strip) {
        b.shape = BrushShape::Square;
        b.followPath = true;
    }
    b.material = m.defaults;
    return b;
}

const materials::Material& mat(const char* name)
{
    const materials::Material* m = materials::find(QStringLiteral("flippad.mat.%1@1").arg(QLatin1String(name)));
    if (!m)
        qFatal("material desconhecido: %s", name);
    return *m;
}

QString difference(const QImage& a, const QImage& b)
{
    if (a.size() != b.size())
        return QStringLiteral("tamanhos diferentes");
    int count = 0, worst = 0;
    QPoint at;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x) {
            const QRgb p = reinterpret_cast<const QRgb*>(a.constScanLine(y))[x], q = reinterpret_cast<const QRgb*>(b.constScanLine(y))[x];
            if (p == q)
                continue;
            const int d = std::max({std::abs(qRed(p) - qRed(q)), std::abs(qGreen(p) - qGreen(q)), std::abs(qBlue(p) - qBlue(q)), std::abs(qAlpha(p) - qAlpha(q))});
            if (d > worst)
                worst = d, at = QPoint(x, y);
            ++count;
        }
    return count == 0 ? QString() : QStringLiteral("%1 pontos diferentes, o pior por %2 em (%3, %4)").arg(count).arg(worst).arg(at.x()).arg(at.y());
}

// Deslocar um traço muda o arredondamento das contas da borda: no máximo uns poucos pontos, por quase nada.
bool almostSame(const QImage& a, const QImage& b)
{
    if (a.size() != b.size())
        return false;
    int count = 0, worst = 0;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x) {
            const QRgb p = a.pixel(x, y), q = b.pixel(x, y);
            count += p != q;
            worst = std::max({worst, std::abs(qRed(p) - qRed(q)), std::abs(qGreen(p) - qGreen(q)), std::abs(qBlue(p) - qBlue(q)), std::abs(qAlpha(p) - qAlpha(q))});
        }
    return worst <= 6 && count <= a.width() * a.height() / 500;
}

int painted(const QImage& img, int minAlpha = 200)
{
    int n = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            n += qAlpha(img.pixel(x, y)) >= minAlpha;
    return n;
}

// quantas cores diferentes há no miolo da peça (tinta lisa: uma; papel fino: quase lisa, e deixa ver um pouco do fundo)
int tones(const QImage& img)
{
    std::set<QRgb> seen;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            if (qAlpha(img.pixel(x, y)) >= 210)
                seen.insert(img.pixel(x, y));
    return int(seen.size());
}

} // namespace

class TstMaterials : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { brushcollections::addPapercraft(); }

    // ---------------------------------------------------------------- as fichas
    void theCollectionHasTheSixteenMaterialsInFourFamilies()
    {
        const QList<materials::Material> papers = materials::paperMaterials();
        QCOMPARE(papers.size(), 16);
        QMap<QString, int> families;
        QSet<QString> ids, names;
        for (const materials::Material& m : papers) {
            ++families[m.family];
            ids.insert(m.id);
            names.insert(m.name);
            QVERIFY(m.id.startsWith(QLatin1String("flippad.mat.")) && m.id.contains(QLatin1Char('@')));
            QVERIFY2(m.description.size() > 20, qPrintable(m.name));
            QVERIFY(m.natural.isValid());
            QVERIFY(m.controls & materials::ControlTexture);
            QCOMPARE(m.defaults.id, m.id);
            QVERIFY(materials::find(m.id));
            QCOMPARE(materials::find(m.id)->defaults, m.defaults);
        }
        QCOMPARE(ids.size(), 16);
        QCOMPARE(names.size(), 16);
        QCOMPARE(families, (QMap<QString, int>{{"Papel", 4}, {"Papelão", 4}, {"Cartolina", 4}, {"Papel amassado", 4}}));
        // só os controles que fazem sentido: vincos nos amassados, camadas na empilhada, orientação onde há direção
        QVERIFY(mat("papel-amassado").controls & materials::ControlCrease);
        QVERIFY(!(mat("cartolina").controls & materials::ControlCrease));
        QVERIFY(mat("cartolina-em-camadas").controls & materials::ControlLayers);
        QVERIFY(!(mat("papel").controls & materials::ControlLayers));
        QVERIFY(mat("papelao-ondulado").controls & materials::ControlAngle);
    }

    void theBrushLibraryGetsThePapercraftCategory()
    {
        BrushLibrary lib;
        QVERIFY(lib.categories().contains(brushcollections::kPapercraft));
        const QList<BrushPreset> list = lib.inCategory(brushcollections::kPapercraft);
        QCOMPARE(list.size(), 16);
        for (const BrushPreset& p : list) {
            QVERIFY(p.builtin && p.id.startsWith(QLatin1String("flippad.papercraft.")));
            QVERIFY(p.settings.usesMaterial() && !p.description.isEmpty());
            const std::optional<BrushPreset> again = brushjson::fromJson(brushjson::toJson(p), nullptr);
            QVERIFY(again && again->settings == p.settings);
        }
        // são pincéis como os outros: ajustar, restaurar, duplicar, exportar e importar
        const QString id = QStringLiteral("flippad.papercraft.papelao");
        BrushSettings s = lib.find(id)->settings;
        s.material.relief = 0.9f;
        QVERIFY(lib.update(id, s, 0.4f));
        QVERIFY(lib.isModified(id));
        const QString copy = lib.duplicate(id);
        QVERIFY(lib.find(copy)->settings.material.relief > 0.8f);
        BrushLibrary other;
        QString error;
        QVERIFY2(other.load(lib.serialize(), &error), qPrintable(error));
        QCOMPARE(other.find(id)->settings, s);
        QVERIFY(other.find(copy));
        QVERIFY(lib.resetPreset(id));
        QCOMPARE(lib.find(id)->settings, list[4].settings);
        const QStringList imported = other.importData(lib.serialize({id}, false), &error);
        QCOMPARE(imported.size(), 1);
        QVERIFY(other.find(imported.first())->settings.usesMaterial());
        // uma coleção com ids fora do padrão, ou repetida, é recusada
        QVERIFY(!brushcollections::add({}));
        QVERIFY(!brushcollections::add(brushcollections::fromMaterials(QStringLiteral("papercraft"), QStringLiteral("Outra"), {mat("papel").id})));
    }

    // ---------------------------------------------------------------- o traço
    void liveAndReplayAreTheSamePixels_data()
    {
        QTest::addColumn<QString>("id");
        QTest::addColumn<double>("width");
        QTest::addColumn<int>("variation");
        for (const materials::Material& m : materials::paperMaterials())
            for (const double w : {8.0, 34.0, 90.0})
                QTest::addRow("%s %.0f px", qPrintable(m.name), w) << m.id << w << 0;
        for (const char* name : {"papel-rasgado", "papelao", "cartolina-em-camadas", "borda-de-papelao", "recorte"})
            for (const int v : {1, 2, 3, 4})
                QTest::addRow("%s, variação %d", name, v) << mat(name).id << 40.0 << v;
    }
    void liveAndReplayAreTheSamePixels()
    {
        QFETCH(QString, id);
        QFETCH(double, width);
        QFETCH(int, variation);
        Rig rig;
        BrushSettings b = brushFor(*materials::find(id), float(width));
        if (variation == 1) { // variações por carimbo, elipse e textura girada e ampliada
            b.sizeJitter = 0.5f;
            b.angleJitter = 0.6f;
            b.scatter = 0.4f;
            b.roundness = 0.5f;
            b.material.angle = 33;
            b.material.scale = 1.7f;
        } else if (variation == 2) { // pontas que afinam, translúcido
            b.taperStart = 60;
            b.taperEnd = 80;
            b.opacity = 0.6f;
        } else if (variation == 3) { // quadrado que segue o caminho, tudo no máximo
            b.shape = BrushShape::Square;
            b.followPath = true;
            b.material.edge = b.material.relief = b.material.shadow = b.material.crease = 1.f;
            b.material.layers = 5;
        } else if (variation == 4) { // borracha com a borda do material, sobre um traço
            BrushSettings under = brushFor(mat("cartolina"), 120);
            QVERIFY(rig.stroke(under, wave(QPointF(60, 150), 400, 20)));
            b.tool = ToolType::Eraser;
        }
        const QList<InputSample> path = b.blob ? loop(QPointF(250, 150), 90) : wave(QPointF(70, 150), 370, 60);
        QVERIFY(rig.stroke(b, path, true));
        const QImage shown = rig.shown(), whole = rig.replayed(rig.canvas());
        QVERIFY(painted(whole, 30) > 200);
        QVERIFY2(difference(shown, whole).isEmpty(), qPrintable(difference(shown, whole)));
        // refazer só um pedaço (cache, exportação em ladrilhos, miniaturas) dá o mesmo pedaço
        for (const QRect& part : {QRect(0, 0, 140, 300), QRect(133, 77, 201, 123), QRect(300, 140, 220, 160)})
            QVERIFY2(difference(rig.replayed(part), whole.copy(part)).isEmpty(), qPrintable(difference(rig.replayed(part), whole.copy(part))));
    }

    // Pincéis e caminhos sorteados: riscos que saem do Stage, voltas, saltos, pontos repetidos, ajustes nos extremos.
    void anyBrushAndAnyPathStayTheSame()
    {
        const int cases = qEnvironmentVariableIntValue("FLIPPAD_SORTEIOS") > 0 ? qEnvironmentVariableIntValue("FLIPPAD_SORTEIOS") : 80;
        const QList<materials::Material> papers = materials::paperMaterials();
        for (int seed = 1; seed <= cases; ++seed) {
            QRandomGenerator rng(quint32(seed) * 7919u);
            const auto unit = [&] { return float(rng.generateDouble()); };
            const auto maybe = [&](float chance, float value) { return unit() < chance ? value : 0.f; };
            Rig rig(QSize(360, 240));
            rig.engine.setWorkspaceRect(QRect(-120, -80, 600, 400)); // com Backstage
            BrushSettings b = brushFor(papers[rng.bounded(16)], 1.f + 90.f * unit() * unit());
            b.color = QColor::fromRgb(rng.bounded(256), rng.bounded(256), rng.bounded(256));
            b.spacing = std::max(0.04f, unit() * 0.4f);
            b.pressureSize = unit();
            b.opacity = unit() < 0.5f ? 1.f : 0.2f + 0.8f * unit();
            b.sizeJitter = maybe(0.3f, unit());
            b.angleJitter = maybe(0.3f, unit());
            b.scatter = maybe(0.3f, unit());
            b.roundness = unit() < 0.3f ? 0.1f + 0.9f * unit() : 1.f;
            b.angle = maybe(0.4f, 360.f * unit() - 180.f);
            b.shape = unit() < 0.3f ? BrushShape::Square : b.shape;
            b.taperStart = maybe(0.2f, 100.f * unit());
            b.taperEnd = maybe(0.2f, 100.f * unit());
            b.blob = unit() < 0.2f || b.blob;
            MaterialSettings& m = b.material;
            for (float MaterialSettings::*f : {&MaterialSettings::texture, &MaterialSettings::grain, &MaterialSettings::fibers, &MaterialSettings::edge,
                                               &MaterialSettings::crease, &MaterialSettings::relief, &MaterialSettings::shadow, &MaterialSettings::variation})
                if (unit() < 0.5f)
                    m.*f = unit() < 0.3f ? float(rng.bounded(2)) : unit();
            m.scale = unit() < 0.4f ? 0.25f + 3.75f * unit() : 1.f;
            m.angle = maybe(0.4f, 360.f * unit() - 180.f);
            m.layers = 1 + rng.bounded(5);
            if (unit() < 0.25f) { // borracha com a borda do material
                QVERIFY(rig.stroke(brushFor(mat("cartolina"), 150), wave(QPointF(20, 120), 320, 10)));
                b.tool = ToolType::Eraser;
            }
            QList<InputSample> path;
            QPointF at(rng.bounded(460) - 50, rng.bounded(340) - 50);
            const int n = 1 + rng.bounded(28);
            for (int i = 0; i < n; ++i) {
                path << pen(at.x(), at.y(), unit());
                if (unit() > 0.1f) // às vezes a caneta não sai do lugar
                    at += unit() < 0.06f ? QPointF(300 * unit() - 150, 300 * unit() - 150) : QPointF(50 * unit() - 22, 40 * unit() - 20);
            }
            QVERIFY(rig.stroke(b, path, true));
            const QRect area(-120, -80, 600, 400);
            QImage shown(area.size(), QImage::Format_ARGB32_Premultiplied);
            shown.fill(Qt::transparent);
            if (const CelRaster r = rig.engine.celRaster(rig.doc.currentFrameId(), rig.doc.currentLayerId()); !r.isNull()) {
                QPainter p(&shown);
                p.setCompositionMode(QPainter::CompositionMode_Source);
                p.drawImage(r.origin - area.topLeft(), r.image);
            }
            const QImage whole = rig.replayed(area);
            const QString what = QStringLiteral("sorteio %1, %2: %3").arg(seed).arg(b.material.id);
            QVERIFY2(difference(shown, whole).isEmpty(), qPrintable(what.arg(difference(shown, whole))));
            const QRect part = QRect(QPoint(-120 + rng.bounded(400), -80 + rng.bounded(250)), QSize(1 + rng.bounded(200), 1 + rng.bounded(150))).intersected(area);
            const QImage piece = whole.copy(part.translated(-area.topLeft()));
            QVERIFY2(difference(rig.replayed(part), piece).isEmpty(), qPrintable(what.arg(difference(rig.replayed(part), piece))));
            int invalid = 0; // cor pré-multiplicada: nenhum canal passa do alfa
            for (int y = 0; y < whole.height(); ++y) {
                const QRgb* row = reinterpret_cast<const QRgb*>(whole.constScanLine(y));
                for (int x = 0; x < whole.width(); ++x)
                    invalid += qRed(row[x]) > qAlpha(row[x]) || qGreen(row[x]) > qAlpha(row[x]) || qBlue(row[x]) > qAlpha(row[x]);
            }
            QVERIFY2(invalid == 0, qPrintable(what.arg(invalid)));
        }
    }

    void theLiveStrokeIsTheFinalOneAtEveryMoment()
    {
        // no meio do traço, a tela mostra exatamente o traço até ali
        Rig rig;
        const BrushSettings b = brushFor(mat("papel-rasgado"), 44);
        rig.engine.setBrush(b);
        const QList<InputSample> path = wave(QPointF(70, 150), 370, 60);
        QVERIFY(rig.engine.beginStroke(path.first()));
        for (int i = 1; i < path.size(); ++i) {
            rig.engine.addSample(path.at(i));
            if (i % 9 != 0)
                continue;
            QImage now(rig.canvas().size(), QImage::Format_ARGB32_Premultiplied);
            now.fill(Qt::transparent);
            StrokeRenderer::apply(now, QPoint(0, 0), rig.engine.liveStroke());
            QVERIFY2(difference(rig.shown(), now).isEmpty(), qPrintable(QStringLiteral("amostra %1: %2").arg(i).arg(difference(rig.shown(), now))));
        }
        rig.engine.cancelStroke();
        QCOMPARE(painted(rig.shown(), 1), 0);
        QVERIFY(!rig.cel());
    }

    void aSingleTapLeavesAPieceToo()
    {
        for (const materials::Material& m : materials::paperMaterials()) {
            Rig rig;
            QVERIFY(rig.stroke(brushFor(m, 40), {pen(250, 150)}));
            QVERIFY2(painted(rig.shown(), 120) > 400 || m.brush.closed, qPrintable(m.name));
            QVERIFY(difference(rig.shown(), rig.replayed(rig.canvas())).isEmpty());
        }
    }

    // Nada fora da caixa do traço: é por ela que o cache, a exportação e a tela decidem o que desenhar.
    void aPieceNeverLeavesTheStrokeBounds()
    {
        for (const materials::Material& m : materials::paperMaterials()) {
            for (const float width : {4.f, 30.f, 110.f}) {
                Stroke s;
                s.brush = brushFor(m, width);
                s.brush.material.edge = s.brush.material.relief = s.brush.material.shadow = 1.f;
                s.brush.material.seed = 9;
                for (const InputSample& p : m.brush.closed ? loop(QPointF(260, 180), 80) : wave(QPointF(120, 180), 280, 40))
                    s.points << StrokePoint{float(p.position.x()), float(p.position.y()), p.pressure, 0, 0};
                const QRect box = CelContent::strokeBounds(s);
                const QRect big = box.adjusted(-60, -60, 60, 60);
                // desenhado por baixo do pano, sem o recorte de quem respeita a caixa
                QImage free(big.size(), QImage::Format_ARGB32_Premultiplied);
                free.fill(Qt::transparent);
                MaterialStroke::apply(free, big.topLeft(), s, big);
                const QRect inside = box.translated(-big.topLeft());
                int out = 0;
                for (int y = 0; y < free.height(); ++y)
                    for (int x = 0; x < free.width(); ++x)
                        out += qAlpha(free.pixel(x, y)) > 0 && !inside.contains(x, y);
                QVERIFY2(out == 0, qPrintable(QStringLiteral("%1, %2 px: %3 pontos fora da caixa").arg(m.name).arg(width).arg(out)));
                QVERIFY(m.edgeReach <= MaterialSettings::kMaxEdgeReach && m.thickness <= MaterialSettings::kMaxThickness);
            }
        }
    }

    // Não é tinta com uma textura por cima: há superfície, a lateral do lado de baixo, sombra em volta, e cada ajuste muda a peça.
    void theMaterialsLookLikeThemselves()
    {
        const auto render = [](BrushSettings b, bool closed = false) {
            Stroke s;
            s.brush = b;
            s.brush.material.seed = 3;
            for (const InputSample& p : closed ? loop(QPointF(200, 120), 70) : wave(QPointF(80, 120), 240, 24))
                s.points << StrokePoint{float(p.position.x()), float(p.position.y()), p.pressure, 0, 0};
            QImage img(400, 240, QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            StrokeRenderer::apply(img, QPoint(0, 0), s);
            return img;
        };
        QSet<QByteArray> pictures;
        for (const materials::Material& m : materials::paperMaterials()) {
            const QImage piece = render(brushFor(m, 46, QColor(0xC6, 0x9A, 0x62)), m.brush.closed);
            QVERIFY2(tones(piece) > 60, qPrintable(QStringLiteral("%1: %2 tons").arg(m.name).arg(tones(piece)))); // superfície, não cor lisa
            pictures.insert(QByteArray(reinterpret_cast<const char*>(piece.constBits()), piece.sizeInBytes()));
        }
        QCOMPARE(pictures.size(), 16); // nenhum igual a outro
        // a sombra e a lateral ficam embaixo e à direita: a luz vem do alto à esquerda, como na interface
        BrushSettings b = brushFor(mat("cartolina"), 60);
        const QImage lit = render(b);
        BrushSettings flat = b;
        flat.material.relief = flat.material.shadow = 0;
        const QImage plain = render(flat);
        const auto extent = [](const QImage& img) {
            QRect r;
            for (int y = 0; y < img.height(); ++y)
                for (int x = 0; x < img.width(); ++x)
                    if (qAlpha(img.pixel(x, y)) > 24)
                        r |= QRect(x, y, 1, 1);
            return r;
        };
        const QRect with = extent(lit), without = extent(plain);
        QVERIFY(with.bottom() - without.bottom() > without.top() - with.top() + 1);
        // cada ajuste muda o desenho
        for (float MaterialSettings::*field : {&MaterialSettings::texture, &MaterialSettings::grain, &MaterialSettings::fibers, &MaterialSettings::edge,
                                               &MaterialSettings::relief, &MaterialSettings::shadow, &MaterialSettings::scale, &MaterialSettings::angle}) {
            BrushSettings c = b;
            c.material.*field = c.material.*field > 0.5f ? 0.1f + (field == &MaterialSettings::scale ? 0.4f : 0.f) : 0.95f;
            QVERIFY(!difference(render(c), lit).isEmpty());
        }
        BrushSettings creased = brushFor(mat("papel-vincado"), 60);
        BrushSettings smooth = creased;
        smooth.material.crease = 0;
        QVERIFY(!difference(render(creased), render(smooth)).isEmpty());
        BrushSettings stack = brushFor(mat("cartolina-em-camadas"), 80);
        BrushSettings one = stack;
        one.material.layers = 1;
        QVERIFY(!difference(render(stack), render(one)).isEmpty());
        // rasgado: a borda sai do lugar bem mais que no recorte limpo
        const auto wobble = [&](const char* name) {
            const QImage img = render([&] {
                BrushSettings t = brushFor(mat(name), 50);
                t.material.shadow = t.material.relief = 0;
                t.pressureSize = 0;
                return t;
            }());
            int jumps = 0, last = -1;
            for (int x = 110; x < 290; ++x) {
                int top = 0;
                while (top < img.height() && qAlpha(img.pixel(x, top)) < 128)
                    ++top;
                if (last >= 0)
                    jumps += std::abs(top - last) > 1;
                last = top;
            }
            return jumps;
        };
        QVERIFY2(wobble("papel-rasgado") >= wobble("papel") + 8, qPrintable(QStringLiteral("%1 x %2").arg(wobble("papel-rasgado")).arg(wobble("papel"))));
    }

    void theCutoutFillsTheClosedShape()
    {
        Rig rig;
        QVERIFY(rig.stroke(brushFor(mat("recorte"), 6), loop(QPointF(250, 150), 90)));
        const QImage img = rig.shown();
        for (const QPoint& p : {QPoint(250, 150), QPoint(200, 130), QPoint(300, 190)})
            QCOMPARE(qAlpha(img.pixel(p)), 255);
        QVERIFY(painted(img, 250) > int(kPi * 90 * 72 * 0.95));
        // qualquer material pode ser recortado, também com o pincel grosso
        for (const char* name : {"papel", "papelao", "papel-amassado"}) {
            Rig other;
            BrushSettings b = brushFor(mat(name), 40);
            b.blob = true;
            QVERIFY(other.stroke(b, loop(QPointF(250, 150), 70)));
            QCOMPARE(qAlpha(other.shown().pixel(250, 150)), name == QLatin1String("papel-fino") ? 219 : 255);
            QVERIFY(difference(other.shown(), other.replayed(other.canvas())).isEmpty());
        }
    }

    // ---------------------------------------------------------------- quadros
    void theSamePieceOfEachFrameComesFromTheSameSheet()
    {
        Rig rig(QSize(520, 300), 3);
        const QList<InputSample> body = wave(QPointF(90, 120), 300, 30), arm = wave(QPointF(120, 220), 200, 16);
        QList<QImage> frames;
        for (int f = 0; f < 3; ++f) {
            rig.doc.setCurrentIndex(f);
            QVERIFY(rig.stroke(brushFor(mat("papelao"), 60), body));
            QVERIFY(rig.stroke(brushFor(mat("papel-amassado"), 40), arm));
            frames << rig.shown();
            const QList<Stroke> s = rig.cel()->strokes();
            QVERIFY(s[0].brush.material.seed != 0 && s[0].brush.material.seed != s[1].brush.material.seed); // peças diferentes, folhas diferentes
        }
        QVERIFY2(difference(frames[0], frames[1]).isEmpty() && difference(frames[1], frames[2]).isEmpty(), qPrintable(difference(frames[0], frames[1])));
        // um risco de tinta e uma borrachada a mais num quadro não mudam a folha das peças seguintes
        Rig extra(QSize(520, 300), 1);
        QVERIFY(extra.stroke(brushFor(mat("papelao"), 60), body));
        BrushSettings ink;
        ink.width = 3;
        QVERIFY(extra.stroke(ink, {pen(20, 20), pen(60, 24)}));
        ink.tool = ToolType::Eraser;
        QVERIFY(extra.stroke(ink, {pen(20, 20), pen(40, 22)}));
        QVERIFY(extra.stroke(brushFor(mat("papel-amassado"), 40), arm));
        QCOMPARE(extra.cel()->strokes().last().brush.material.seed, rig.cel()->strokes().last().brush.material.seed);
        // a mesma peça redesenhada 24 px ao lado: a textura vai junto, não fica presa ao fundo
        Rig moved(QSize(520, 300), 1);
        QList<InputSample> shifted = body;
        for (InputSample& p : shifted)
            p.position += QPointF(24, 16);
        QVERIFY(moved.stroke(brushFor(mat("papelao"), 60), shifted));
        Rig still(QSize(520, 300), 1);
        QVERIFY(still.stroke(brushFor(mat("papelao"), 60), body));
        QVERIFY2(almostSame(moved.shown().copy(24, 16, 480, 270), still.shown().copy(0, 0, 480, 270)),
                 qPrintable(difference(moved.shown().copy(24, 16, 480, 270), still.shown().copy(0, 0, 480, 270))));
    }

    void editingAndMovingKeepTheTexture()
    {
        Rig rig;
        QVERIFY(rig.stroke(brushFor(mat("papelao-ondulado"), 60), wave(QPointF(120, 150), 220, 24)));
        const QImage before = rig.shown();
        const auto ids = [&] { return rig.doc.allocateStrokeId(); };
        const auto draw = [&](const CelPtr& c) {
            QImage out(rig.canvas().size(), QImage::Format_ARGB32_Premultiplied);
            out.fill(Qt::transparent);
            StrokeRenderer::replayAt(out, QPoint(0, 0), c->strokes());
            return out;
        };
        // mover: os mesmos pixels em outro lugar
        const CelPtr moved = rig.cel()->translated(901, QPointF(40, -20), ids);
        QVERIFY2(almostSame(draw(moved).copy(40, 0, 460, 270), before.copy(0, 20, 460, 270)),
                 qPrintable(difference(draw(moved).copy(40, 0, 460, 270), before.copy(0, 20, 460, 270))));
        // girar e ampliar: a textura gira e cresce junto
        QTransform t;
        t.translate(250, 150);
        t.rotate(30);
        t.scale(1.5, 1.5);
        t.translate(-250, -150);
        const CelPtr turned = rig.cel()->transformed(902, t, ids);
        QVERIFY(turned);
        const MaterialSettings m = turned->strokes().first().brush.material;
        QVERIFY(std::abs(m.angle - 30.f) < 0.01f && std::abs(m.scale - 1.5f) < 0.001f);
        QVERIFY(painted(draw(turned)) > painted(before) * 1.8);
        // espelhar duas vezes devolve o desenho
        const CelPtr twice = rig.cel()->mirrored(903, Qt::Horizontal, rig.canvas(), ids)->mirrored(904, Qt::Horizontal, rig.canvas(), ids);
        QCOMPARE(twice->strokes().first().brush.material, rig.cel()->strokes().first().brush.material);
    }

    void layersOpacityEraserAndUndoWorkAsAlways()
    {
        Rig rig;
        QVERIFY(rig.stroke(brushFor(mat("cartolina"), 90), wave(QPointF(80, 150), 340, 20)));
        const QImage card = rig.shown();
        // a borracha comum fura a peça
        BrushSettings eraser;
        eraser.tool = ToolType::Eraser;
        eraser.width = 30;
        QVERIFY(rig.stroke(eraser, {pen(250, 60), pen(250, 240)}));
        QCOMPARE(qAlpha(rig.shown().pixel(250, 150)), 0);
        QVERIFY(difference(rig.shown(), rig.replayed(rig.canvas())).isEmpty());
        rig.undo.undo();
        QVERIFY(difference(rig.shown(), card).isEmpty());
        // com o papel rasgado na mão, a borracha rasga
        BrushSettings tear = brushFor(mat("papel-rasgado"), 40);
        tear.tool = ToolType::Eraser;
        QVERIFY(rig.stroke(tear, {pen(250, 60), pen(250, 240)}));
        QCOMPARE(qAlpha(rig.shown().pixel(250, 150)), 0);
        rig.undo.undo();
        // outra camada, por cima: a peça de baixo não muda, e a composição mostra a sombra de uma na outra
        Layer above;
        above.id = rig.doc.allocateLayerId();
        above.name = QStringLiteral("Por cima");
        QVERIFY(rig.doc.insertLayer(rig.doc.currentLayerIndex() + 1, above));
        QVERIFY(rig.doc.setCurrentLayerId(above.id));
        QVERIFY(rig.stroke(brushFor(mat("papelao"), 50, QColor(0x3C, 0x6F, 0xC0)), wave(QPointF(140, 150), 220, 10)));
        FrameRenderer renderer(&rig.engine);
        const QImage frame = renderer.composeFrame(rig.doc.currentFrameId(), false).convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const QImage top = rig.shown();
        QCOMPARE(QColor(frame.pixel(250, 150)), QColor(top.pixel(250, 150)));
        int darker = 0;
        for (int x = 150; x < 350; ++x)
            for (int y = 160; y < 200; ++y)
                if (qAlpha(top.pixel(x, y)) > 10 && qAlpha(top.pixel(x, y)) < 200 && qAlpha(card.pixel(x, y)) == 255)
                    darker += qGray(frame.pixel(x, y)) < qGray(card.pixel(x, y));
        QVERIFY2(darker > 60, qPrintable(QString::number(darker)));
        // opacidade do traço: a peça inteira, sem escurecer onde ela passa duas vezes
        Rig half;
        BrushSettings pale = brushFor(mat("papel"), 40);
        pale.opacity = 0.5f;
        QVERIFY(half.stroke(pale, {pen(80, 150), pen(400, 150), pen(80, 150), pen(400, 150)}));
        QCOMPARE(qAlpha(half.shown().pixel(240, 150)), 128);
        QVERIFY(!renderer.frameThumbnail(rig.doc.currentFrameId(), 160).isNull());
    }

    void aLivingLineMovesThePieceAndKeepsItsSheet()
    {
        Stroke s;
        s.brush = brushFor(mat("cartolina-colorida"), 40);
        s.brush.animation = StrokeAnimation::preset(LineAnimation::LineBoil);
        s.brush.material.seed = 21;
        for (const InputSample& p : wave(QPointF(80, 120), 260, 26))
            s.points << StrokePoint{float(p.position.x()), float(p.position.y()), p.pressure, 0, 0};
        const auto at = [&](int frame) {
            QImage img(420, 240, QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            StrokeRenderer::apply(img, QPoint(0, 0), boil::animate(s, frame));
            return img;
        };
        QVERIFY(!difference(at(0), at(2)).isEmpty());
        QVERIFY(difference(at(0), at(6)).isEmpty()); // o ciclo se repete
        QCOMPARE(boil::animate(s, 2).brush.material, s.brush.material);
    }

    // A miniatura sai do desenho pronto, quando ele existe, e é a mesma que sairia dos traços. Com a pré-carga ligada, as
    // peças de papel são feitas em segundo plano: quem mostra a miniatura espera sem parar a interface.
    void thumbnailsReuseThePictureAndNeverDiffer()
    {
        Rig rig(QSize(640, 360), 6);
        for (int f = 0; f < 6; ++f) {
            rig.doc.setCurrentIndex(f);
            QVERIFY(rig.stroke(brushFor(mat("papelao"), 60), wave(QPointF(80 + 10 * f, 120), 340, 30)));
            QVERIFY(rig.stroke(brushFor(mat("papel-rasgado"), 40), wave(QPointF(120, 250 - 8 * f), 300, 20)));
        }
        QList<QImage> ready, redone, later;
        {
            FrameRenderer renderer(&rig.engine); // tudo em cache, como logo depois de desenhar
            for (int f = 0; f < 6; ++f)
                ready << renderer.frameThumbnail(rig.doc.frameAt(f).id(), 120);
        }
        rig.engine.cache().clear();
        rig.engine.cache().setBudgetBytes(0); // sem memória para guardar nada: refeitas dos traços
        {
            FrameRenderer renderer(&rig.engine);
            QVERIFY(!renderer.isPreparingThumbnail(rig.doc.frameAt(3).id(), 0, 120));
            for (int f = 0; f < 6; ++f)
                redone << renderer.frameThumbnail(rig.doc.frameAt(f).id(), 120);
        }
        rig.engine.cache().setBudgetBytes(ContentRasterCache::kDefaultBudgetBytes);
        rig.engine.cache().clear();
        {
            FrameRenderer renderer(&rig.engine);
            const FrameId last = rig.doc.frameAt(1).id();
            QVERIFY(!renderer.isPreparingThumbnail(last, 0, 120)); // sem pré-carga (ferramentas, exportação): na hora
            renderer.setPrefetchEnabled(true);
            for (int f = 0; f < 6; ++f) {
                const FrameId id = rig.doc.frameAt(f).id();
                QTRY_VERIFY(!renderer.isPreparingThumbnail(id, 0, 120));
                QTRY_VERIFY(!renderer.isPreparingThumbnail(id, rig.doc.currentLayerId(), 120));
                later << renderer.frameThumbnail(id, 120);
            }
            rig.engine.cache().waitForPrefetch();
            QVERIFY(rig.engine.cache().prefetchCount() >= 1);
        }
        for (int f = 0; f < 6; ++f) {
            QVERIFY2(difference(ready[f], redone[f]).isEmpty(), qPrintable(difference(ready[f], redone[f])));
            QVERIFY2(difference(later[f], redone[f]).isEmpty(), qPrintable(difference(later[f], redone[f])));
        }
    }

    // ---------------------------------------------------------------- arquivo
    void savingAndReopeningKeepsEveryPixel()
    {
        Rig rig;
        QVERIFY(rig.stroke(brushFor(mat("papelao-bruto"), 60), wave(QPointF(80, 120), 340, 30)));
        QVERIFY(rig.stroke(brushFor(mat("recorte"), 6), loop(QPointF(300, 190), 50)));
        const QImage before = rig.shown();
        const QJsonObject json = ProjectSerializer::toJson(rig.doc).object();
        QCOMPARE(json.value("version").toInt(), ProjectSerializer::kNewestFormatVersion);
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("papel.flipad"));
        QString error;
        QVERIFY2(ProjectSerializer::save(rig.doc, path, &error), qPrintable(error));
        const LoadResult loaded = ProjectSerializer::load(path);
        QVERIFY2(loaded.ok(), qPrintable(loaded.error));
        const CelPtr cel = loaded.document->cel(loaded.document->currentFrameId(), loaded.document->currentLayerId());
        QVERIFY(cel);
        QCOMPARE(cel->strokes(), rig.cel()->strokes());
        QImage again(before.size(), QImage::Format_ARGB32_Premultiplied);
        again.fill(Qt::transparent);
        StrokeRenderer::replayAt(again, QPoint(0, 0), cel->strokes());
        QVERIFY2(difference(before, again).isEmpty(), qPrintable(difference(before, again)));
    }

    void projectsWithoutMaterialsStayInTheOldFormat()
    {
        Rig rig;
        BrushSettings ink;
        ink.engine = BrushEngine::Dab;
        ink.width = 20;
        QVERIFY(rig.stroke(ink, wave(QPointF(80, 120), 340, 30)));
        const QJsonObject json = ProjectSerializer::toJson(rig.doc).object();
        QCOMPARE(json.value("version").toInt(), 6);
        QVERIFY(!QJsonDocument(json).toJson().contains("material"));
        // e num arquivo v6 o campo não existe: se alguém o puser à mão, é ignorado (como qualquer campo desconhecido)
        Rig paper;
        QVERIFY(paper.stroke(brushFor(mat("papel"), 40), wave(QPointF(80, 120), 340, 30)));
        QJsonObject forged = ProjectSerializer::toJson(paper.doc).object();
        QCOMPARE(forged.value("version").toInt(), 7);
        forged["version"] = 6;
        const LoadResult r = ProjectSerializer::fromJson(QJsonDocument(forged));
        QVERIFY(r.ok());
        QVERIFY(!r.document->cel(r.document->currentFrameId(), r.document->currentLayerId())->strokes().first().brush.material.active());
    }

    void badMaterialValuesAreRefusedWithAReason_data()
    {
        QTest::addColumn<QString>("json");
        QTest::newRow("não é objeto") << QStringLiteral("3");
        QTest::newRow("sem id") << QStringLiteral("{\"texture\":0.5}");
        QTest::newRow("textura demais") << QStringLiteral("{\"id\":\"x\",\"texture\":1.5}");
        QTest::newRow("escala zero") << QStringLiteral("{\"id\":\"x\",\"scale\":0}");
        QTest::newRow("camadas demais") << QStringLiteral("{\"id\":\"x\",\"layers\":50}");
        QTest::newRow("semente negativa") << QStringLiteral("{\"id\":\"x\",\"seed\":-1}");
        QTest::newRow("texto no lugar de número") << QStringLiteral("{\"id\":\"x\",\"relief\":\"muito\"}");
    }
    void badMaterialValuesAreRefusedWithAReason()
    {
        QFETCH(QString, json);
        QJsonObject o;
        o["material"] = QJsonDocument::fromJson(QStringLiteral("[%1]").arg(json).toUtf8()).array().first();
        BrushSettings b;
        QString error;
        QVERIFY(!brushv3::read(o, &b, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!b.material.active());
    }

    // Um material que este programa não conhece (de uma versão mais nova) vira tinta lisa: o desenho não some nem quebra.
    void anUnknownMaterialIsDrawnAsPlainInk()
    {
        Rig rig;
        BrushSettings b = brushFor(mat("papel"), 40, QColor(200, 40, 40));
        b.material.id = QStringLiteral("flippad.mat.do-futuro@3");
        QVERIFY(!MaterialStroke::usable(b));
        QVERIFY(rig.stroke(b, wave(QPointF(80, 120), 340, 30)));
        QCOMPARE(rig.shown().pixel(250, 122), qRgb(200, 40, 40));
        QVERIFY(difference(rig.shown(), rig.replayed(rig.canvas())).isEmpty());
        QCOMPARE(rig.cel()->strokes().first().brush.material.id, b.material.id); // e o nome continua guardado
    }

    // ---------------------------------------------------------------- o registro é aberto
    void aNewMaterialNeedsOnlyItsCard()
    {
        materials::Material wood;
        wood.id = QStringLiteral("teste.mat.madeira@1");
        wood.name = QStringLiteral("Madeira");
        wood.family = QStringLiteral("Madeira");
        wood.description = QStringLiteral("Tábua com veios compridos, só para este teste.");
        wood.natural = QColor(0xA8, 0x74, 0x45);
        wood.controls = materials::ControlTexture | materials::ControlAngle;
        wood.defaults.texture = 0.8f;
        wood.thickness = 6;
        wood.build = [](materials::TileBuilder& b) {
            b.noise(b.tone, 160, 6, 0.8);
            b.noise(b.height, 120, 5, 0.6);
            b.speckle(b.grain, 0.2);
        };
        QVERIFY(materials::add(wood));
        QVERIFY(!materials::add(wood)); // repetido
        materials::Material tooThick = wood;
        tooThick.id = QStringLiteral("teste.mat.tronco@1");
        tooThick.thickness = 40;
        QVERIFY(!materials::add(tooThick)); // passaria da caixa do traço
        // vira pincel, desenha, salva e reabre sem nenhuma outra mudança
        const brushcollections::Collection c = brushcollections::fromMaterials(QStringLiteral("marcenaria"), QStringLiteral("Marcenaria"), {wood.id});
        QCOMPARE(c.presets.size(), 1);
        QCOMPARE(c.presets.first().id, QStringLiteral("flippad.marcenaria.madeira"));
        QVERIFY(brushcollections::add(c));
        QVERIFY(BrushLibrary().categories().contains(QStringLiteral("Marcenaria")));
        Rig rig;
        BrushSettings b = c.presets.first().settings;
        b.color = wood.natural;
        QVERIFY(rig.stroke(b, wave(QPointF(80, 120), 340, 30)));
        QVERIFY(tones(rig.shown()) > 60);
        QVERIFY(difference(rig.shown(), rig.replayed(rig.canvas())).isEmpty());
        const LoadResult again = ProjectSerializer::fromJson(ProjectSerializer::toJson(rig.doc));
        QVERIFY(again.ok());
        QCOMPARE(again.document->cel(again.document->currentFrameId(), again.document->currentLayerId())->strokes(), rig.cel()->strokes());
    }

    // A superfície se repete sem emenda, e a mesma ficha dá sempre a mesma superfície (outro aparelho, outra sessão).
    void theSurfacesAreSeamlessAndDeterministic()
    {
        for (const materials::Material& m : materials::paperMaterials()) {
            const std::shared_ptr<const materials::Tile> t = materials::tile(m);
            QVERIFY(t && t->texels.size() == size_t(materials::Tile::kSide) * materials::Tile::kSide);
            // a diferença entre as colunas da emenda é do tamanho da diferença entre duas colunas vizinhas quaisquer
            const auto step = [&](int x) {
                double sum = 0;
                for (int y = 0; y < materials::Tile::kSide; ++y)
                    sum += std::abs(int(t->at(x, y).tone) - int(t->at(x + 1, y).tone)) + std::abs(int(t->at(x, y).creaseX) - int(t->at(x + 1, y).creaseX));
                return sum / materials::Tile::kSide;
            };
            double usual = 0;
            for (int x = 40; x < 472; x += 8)
                usual = std::max(usual, step(x));
            QVERIFY2(step(materials::Tile::kSide - 1) <= usual * 1.6 + 2, qPrintable(QStringLiteral("%1: emenda %2, normal %3").arg(m.name).arg(step(511)).arg(usual)));
        }
        // uma amostra fixa: se o desenho de uma superfície mudar, o id dela precisa de uma versão nova ("@2"), para os
        // projetos já feitos continuarem iguais
        const materials::Material& m = mat("papel-amassado");
        const QImage sample = materials::sheet(m.defaults, QColor(200, 180, 150), QSize(96, 96));
        QCOMPARE(sample, materials::sheet(m.defaults, QColor(200, 180, 150), QSize(96, 96)));
    }

    // Os projetos guardam o nome do material, não o desenho dele. Se a superfície de um material mudar de aparência, os
    // projetos já feitos mudariam junto: a nova precisa de outro id ("@2"). Aqui, a média de tom de 16 partes de cada
    // superfície, com folga de 3 em 255 para as contas de cada processador.
    void theSurfacesOfSavedProjectsNeverChange()
    {
        const auto signature = [](const materials::Material& m) {
            MaterialSettings s;
            s.id = m.id;
            s.texture = s.relief = s.crease = 1.f;
            s.grain = s.fibers = s.variation = 0.f;
            const QImage img = materials::sheet(s, QColor(128, 128, 128), QSize(64, 64));
            QByteArray out;
            for (int by = 0; by < 4; ++by)
                for (int bx = 0; bx < 4; ++bx) {
                    int sum = 0;
                    for (int y = 0; y < 16; ++y)
                        for (int x = 0; x < 16; ++x)
                            sum += qRed(img.pixel(bx * 16 + x, by * 16 + y));
                    out.append(char(sum / (16 * 16)));
                }
            return out;
        };
        const QHash<QString, QByteArray> frozen = {
            {QStringLiteral("flippad.mat.papel@1"), "868685808584837f8282807c80807f7d"},
            {QStringLiteral("flippad.mat.papel-rustico@1"), "7979797e7f7a7e7a8a847d7f7e7e8681"},
            {QStringLiteral("flippad.mat.papel-fino@1"), "77777b7e78797b7d7b7b7b7b7b7c7b7a"},
            {QStringLiteral("flippad.mat.papel-rasgado@1"), "7e7f7f837e7f7e837f7d81827f818181"},
            {QStringLiteral("flippad.mat.papelao@1"), "84838181838383858684858485848483"},
            {QStringLiteral("flippad.mat.papelao-ondulado@1"), "6d6d6c6c6a6b6b6c8a888b8c79787877"},
            {QStringLiteral("flippad.mat.papelao-bruto@1"), "5e647075696c7c7370767778747d7475"},
            {QStringLiteral("flippad.mat.borda-de-papelao@1"), "7272757878797a7c7a7c7e817a797a7c"},
            {QStringLiteral("flippad.mat.cartolina@1"), "838382818282828181818281807f8181"},
            {QStringLiteral("flippad.mat.cartolina-colorida@1"), "838482808282817e8080807e7d7d7e81"},
            {QStringLiteral("flippad.mat.cartolina-em-camadas@1"), "7a797c7d75757a7d7575787c77787a7b"},
            {QStringLiteral("flippad.mat.recorte@1"), "7979787a7878797a7979797a7a7b7a7b"},
            {QStringLiteral("flippad.mat.papel-amassado@1"), "95958a858988807886817b797b74696d"},
            {QStringLiteral("flippad.mat.papel-enrugado@1"), "7779797983857d7570626a7a6c717a7e"},
            {QStringLiteral("flippad.mat.papel-dobrado@1"), "657d8182667f8482657f8382617b807e"},
            {QStringLiteral("flippad.mat.papel-vincado@1"), "797c737c7979817d847f7e7c797c7c7a"},
        };
        for (const materials::Material& m : materials::paperMaterials()) {
            const QByteArray now = signature(m), then = QByteArray::fromHex(frozen.value(m.id));
            if (qEnvironmentVariableIsSet("FLIPPAD_MOSTRAR_SUPERFICIES")) { // para acrescentar um material novo à lista
                qInfo("{QStringLiteral(\"%s\"), \"%s\"},", qPrintable(m.id), now.toHex().constData());
                continue;
            }
            QCOMPARE(then.size(), now.size());
            for (int i = 0; i < now.size(); ++i)
                QVERIFY2(std::abs(int(uchar(now[i])) - int(uchar(then[i]))) <= 3, qPrintable(QStringLiteral("%1, parte %2: %3, era %4").arg(m.id).arg(i).arg(uchar(now[i])).arg(uchar(then[i]))));
        }
    }

    // O preço: medido em tst_materials com -v2 (não é um limite apertado: máquinas de CI variam muito).
    void drawingAPieceIsQuick()
    {
        Rig rig(QSize(1920, 1080), 1);
        for (const char* name : {"papel", "papelao", "papel-rasgado", "cartolina-em-camadas"}) {
            const BrushSettings b = brushFor(mat(name), 60);
            rig.stroke(b, {pen(100, 100), pen(140, 100)}); // a superfície já desenhada
            rig.engine.setBrush(b);
            const QList<InputSample> path = wave(QPointF(200, 540), 1500, 200, 120);
            QVERIFY(rig.engine.beginStroke(path.first()));
            QElapsedTimer clock;
            clock.start();
            for (int i = 1; i < path.size(); ++i) {
                rig.engine.addSample(path.at(i));
                rig.engine.celRaster(rig.doc.currentFrameId(), rig.doc.currentLayerId());
            }
            const double ms = clock.nsecsElapsed() / 1e6 / (path.size() - 1);
            qInfo("%s: %.2f ms por amostra", name, ms);
            QVERIFY2(ms < 60, qPrintable(QStringLiteral("%1: %2 ms por amostra").arg(QLatin1String(name)).arg(ms)));
            rig.engine.cancelStroke();
        }
    }
};

QTEST_MAIN(TstMaterials)
#include "tst_materials.moc"
