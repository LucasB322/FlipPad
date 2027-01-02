// A coleção Papercraft na interface: a biblioteca, os ajustes de cada material, a cor sugerida e o desenho com o mouse em
// vários quadros, com as telas e os controladores de verdade. (O que os pincéis pintam é testado em tests/tst_materials.cpp.)
#include <QSet>
#include <QThread>

#include <cmath>

#include "Rig.h"
#include "app/QmlTypes.h"
#include "brushes/BrushCollections.h"
#include "materials/Material.h"
#include "rendering/DrawingCanvasItem.h"
#include "rendering/ThumbnailItem.h"

using namespace flippad;
using namespace flippad::papercraft::testing;

namespace {

const QString kCard = QStringLiteral("flippad.papercraft.papelao");

QString preset(const char* name) { return QStringLiteral("flippad.papercraft.%1").arg(QLatin1String(name)); }

QStringList keys(const BrushController& b)
{
    QStringList out;
    for (const QVariant& v : b.paramControls())
        out << v.value<SliderControl*>()->key();
    return out;
}

SliderControl* control(const BrushController& b, const char* key)
{
    for (const QVariant& v : b.paramControls())
        if (v.value<SliderControl*>()->key() == QLatin1String(key))
            return v.value<SliderControl*>();
    return nullptr;
}

int differentPoints(const QImage& a, const QImage& b)
{
    if (a.size() != b.size())
        return -1;
    int n = 0;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x)
            n += a.pixel(x, y) != b.pixel(x, y);
    return n;
}

int tones(const QImage& img)
{
    QSet<QRgb> seen;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            if (qAlpha(img.pixel(x, y)) > 200)
                seen.insert(img.pixel(x, y));
    return int(seen.size());
}

// um traço com o mouse, em coordenadas do quadro
void drag(Rig& rig, QPointF from, QPointF to, int steps = 12)
{
    auto* canvas = rig.window->findChild<DrawingCanvasItem*>();
    const auto at = [&](double t) {
        const QPointF p = from + (to - from) * t + QPointF(0, std::sin(t * 6.283) * 24);
        return canvas->mapToScene(canvas->toItem(p)).toPoint();
    };
    QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, at(0));
    for (int i = 1; i <= steps; ++i)
        QTest::mouseMove(rig.window, at(double(i) / steps));
    QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, at(1));
}

CelPtr cel(const Rig& rig) { return rig.editor.document()->cel(rig.editor.currentFrameId(), rig.editor.currentLayerId()); }

} // namespace

class TstPinceis : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { registerQmlTypes(); }
    void init()
    {
        g_messages.clear();
        qInstallMessageHandler(collectMessages);
    }
    void cleanup()
    {
        qInstallMessageHandler(nullptr);
        QVERIFY2(g_messages.isEmpty(), qPrintable(g_messages.join(QLatin1Char('\n'))));
    }

    // Categoria própria, quatro famílias, dezesseis pincéis: cada um com nome, descrição e a prévia do material.
    void theLibraryHasThePapercraftShelves_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("computador") << QSize(1180, 720);
        QTest::newRow("celular em pé") << QSize(390, 844);
        QTest::newRow("celular deitado") << QSize(844, 390);
    }
    void theLibraryHasThePapercraftShelves()
    {
        QFETCH(QSize, size);
        Rig rig(false, size);
        QVERIFY(rig.window);
        rig.item("editorView")->setProperty("brushLibraryOpen", true);
        QTRY_VERIFY(rig.item("brushLibraryPanel"));
        QQuickItem* panel = rig.item("brushLibraryPanel");
        QTRY_VERIFY(rig.item("category_Papercraft"));
        panel->setProperty("category", QStringLiteral("Papercraft"));
        for (const char* family : {"brushFamily_Papel", "brushFamily_Papelão", "brushFamily_Cartolina", "brushFamily_Papel amassado"})
            QTRY_VERIFY2(rig.item(family), family);
        QList<QQuickItem*> all, cards;
        rig.items(panel, &all);
        for (QQuickItem* i : std::as_const(all))
            if (i->objectName().startsWith(QLatin1String("preset_flippad.papercraft.")))
                cards << i;
        QCOMPARE(cards.size(), 16);
        QTRY_VERIFY(cards.last()->mapToScene(QPointF()).y() > cards.first()->mapToScene(QPointF()).y() + 300); // as prateleiras se arrumaram
        const QRectF shelf = rig.item("brushShelves")->mapRectToScene(rig.item("brushShelves")->boundingRect());
        for (QQuickItem* card : std::as_const(cards)) {
            const QRectF r = card->mapRectToScene(card->boundingRect());
            QVERIFY2(r.width() >= 150 && r.left() >= shelf.left() - 1 && r.right() <= shelf.right() + 1, qPrintable(card->objectName()));
            for (QQuickItem* other : std::as_const(cards)) // um cartão nunca fica sobre o outro
                if (other != card)
                    QVERIFY2(!r.adjusted(1, 1, -1, -1).intersects(other->mapRectToScene(other->boundingRect())),
                             qPrintable(card->objectName() + QLatin1String(" x ") + other->objectName()));
            QQuickItem* image = nullptr;
            QList<QQuickItem*> inside;
            rig.items(card, &inside);
            for (QQuickItem* i : std::as_const(inside))
                if (i->objectName() == QLatin1String("presetPreview"))
                    image = i;
            QVERIFY(image);
            QTRY_COMPARE(image->property("status").toInt(), 1); // Image.Ready
        }
        // as prévias: uma amostra e um traço, uma diferente da outra
        QList<QImage> pictures;
        for (const BrushPreset& p : rig.brushes.library().inCategory(brushcollections::kPapercraft)) {
            QVERIFY(!p.name.isEmpty() && !p.description.isEmpty());
            const QImage img = BrushController::renderPreview(p, QSize(180, 54), 0);
            QVERIFY2(tones(img) > 30, qPrintable(p.name));
            for (const QImage& other : std::as_const(pictures))
                QVERIFY2(differentPoints(img, other) > 400, qPrintable(p.name));
            pictures << img;
        }
        // a busca acha pelo nome e pela descrição do material
        rig.brushes.setSearch(QStringLiteral("papelão"));
        QVERIFY(rig.brushes.presetsIn(QString()).size() >= 4);
        rig.brushes.setSearch(QStringLiteral("rasgad"));
        QVERIFY(!rig.brushes.presetsIn(QString()).isEmpty());
        rig.brushes.setSearch(QString());
    }

    // Escolher no cartão; o painel mostra o material, a prévia grande e só os ajustes que ele tem.
    void aPaperBrushShowsOnlyWhatItsMaterialHas()
    {
        Rig rig;
        rig.item("editorView")->setProperty("brushLibraryOpen", true);
        rig.workspace.setPinned(QStringLiteral("pinceis"), true); // a biblioteca fica aberta depois de escolher
        QTRY_VERIFY(rig.item("brushLibraryPanel"));
        rig.item("brushLibraryPanel")->setProperty("category", QStringLiteral("Papercraft"));
        QTRY_VERIFY(rig.item("preset_flippad.papercraft.papel"));
        QTest::qWait(300); // a janela assentou
        QVERIFY(rig.click("preset_flippad.papercraft.papel"));
        QTRY_COMPARE(rig.brushes.presetId(), preset("papel"));
        QCOMPARE(rig.brushes.presetMaterial(), QStringLiteral("Papel"));
        QTRY_VERIFY(rig.item("materialPreview"));
        QCOMPARE(rig.item("presetDescription")->property("text").toString(), rig.brushes.presetDescription());

        for (const materials::Material& m : materials::paperMaterials()) {
            rig.brushes.selectPreset(preset(m.id.section(QLatin1Char('.'), -1).section(QLatin1Char('@'), 0, 0).toUtf8().constData()));
            QCOMPARE(rig.brushes.presetMaterial(), m.name);
            const QStringList k = keys(rig.brushes);
            QCOMPARE(k.contains(QStringLiteral("matCrease")), bool(m.controls & materials::ControlCrease));
            QCOMPARE(k.contains(QStringLiteral("matAngle")), bool(m.controls & materials::ControlAngle));
            QCOMPARE(k.contains(QStringLiteral("matLayers")), bool(m.controls & materials::ControlLayers));
            QCOMPARE(k.contains(QStringLiteral("matEdge")), bool(m.controls & materials::ControlEdge));
            for (const char* useful : {"spacing", "pressureSize", "angle", "sizeJitter", "angleJitter"}) // espaçamento, pressão, rotação e variação
                QVERIFY2(k.contains(QLatin1String(useful)), useful);
            for (const char* useless : {"hardness", "flow", "grain", "grainScale", "opacityJitter"}) // coisas de tinta
                QVERIFY2(!k.contains(QLatin1String(useless)), useless);
            QCOMPARE(QSet<QString>(k.begin(), k.end()).size(), k.size());
        }
        // e um pincel de tinta continua com os dele, sem nada de material
        rig.brushes.selectPreset(QStringLiteral("flippad.nanquim"));
        QCOMPARE(rig.brushes.presetMaterial(), QString());
        for (const QString& k : keys(rig.brushes))
            QVERIFY2(!k.startsWith(QLatin1String("mat")), qPrintable(k));
        QTRY_VERIFY(!rig.item("materialPreview"));
    }

    // Papelão preto não parece papelão: a cor natural entra no lugar da tinta de fábrica. A cor de quem escolheu fica.
    void theNaturalColorIsOfferedNeverImposed()
    {
        Rig rig;
        const QColor ink = rig.brushes.color();
        rig.brushes.selectPreset(kCard);
        const QColor kraft = rig.brushes.color();
        QCOMPARE(kraft.rgb(), materials::find(QStringLiteral("flippad.mat.papelao@1"))->natural.rgb());
        rig.brushes.selectPreset(preset("papel"));
        QVERIFY(rig.brushes.color() != kraft); // de um papel para outro, a sugestão acompanha
        rig.brushes.selectPreset(QStringLiteral("flippad.nanquim"));
        QCOMPARE(rig.brushes.color().rgb(), ink.rgb()); // a tinta volta
        rig.brushes.setColor(QColor(200, 30, 60));
        rig.brushes.selectPreset(kCard);
        QCOMPARE(rig.brushes.color().rgb(), qRgb(200, 30, 60)); // cor escolhida: ninguém mexe
        rig.brushes.selectPreset(QStringLiteral("flippad.nanquim"));
        QCOMPARE(rig.brushes.color().rgb(), qRgb(200, 30, 60));
    }

    // Desenhar com o mouse em quadros diferentes: a mesma peça, a mesma folha; camada, desfazer, miniatura e exportação.
    void drawingOnSeveralFrames()
    {
        Rig rig;
        rig.brushes.selectPreset(kCard);
        QImage first;
        for (int f = 0; f < 3; ++f) {
            rig.editor.selectFrame(f);
            drag(rig, QPointF(300, 260), QPointF(760, 300));
            QVERIFY2(cel(rig), qPrintable(QString::number(f)));
            const Stroke s = cel(rig)->strokes().constLast();
            QCOMPARE(s.brush.material.id, QStringLiteral("flippad.mat.papelao@1"));
            const QImage shown = rig.editor.engine()->celImage(rig.editor.currentFrameId(), rig.editor.currentLayerId());
            QVERIFY(tones(shown) > 100);
            if (f == 0)
                first = shown;
            else
                QCOMPARE(differentPoints(shown, first), 0);
        }
        // desfazer e refazer
        rig.editor.undo();
        QVERIFY(!cel(rig));
        rig.editor.redo();
        QCOMPARE(differentPoints(rig.editor.engine()->celImage(rig.editor.currentFrameId(), rig.editor.currentLayerId()), first), 0);
        // o quadro composto (o que é exportado) tem a peça e a sombra dela no papel
        FrameRenderer renderer(rig.editor.engine());
        const QImage frame = renderer.composeFrame(rig.editor.currentFrameId(), true);
        QVERIFY(tones(frame) > 100);
        // a miniatura da linha do tempo mostra o desenho
        QList<QQuickItem*> all;
        rig.items(rig.window->contentItem(), &all);
        int thumbs = 0;
        for (QQuickItem* i : std::as_const(all))
            if (auto* t = qobject_cast<ThumbnailItem*>(i); t && t->isVisible()) {
                QTRY_VERIFY(!t->isWaiting());
                ++thumbs;
            }
        QVERIFY(thumbs > 0);
    }

    // Personalizar: os ajustes ficam no pincel, a cópia é do usuário, e tudo volta ao reabrir o aplicativo.
    void customizingIsKept()
    {
        QTemporaryDir dir;
        AnimationSettings settings;
        EditorController editor{settings, 1};
        StageController stage{&editor, dir.filePath(QStringLiteral("p.ini"))};
        QString copy;
        {
            BrushController b{&editor, &stage, dir.path()};
            b.selectPreset(preset("papel-amassado"));
            QVERIFY(control(b, "matCrease") && control(b, "matScale"));
            control(b, "matCrease")->press(1.0);
            control(b, "matCrease")->release();
            QVERIFY(b.presetCanReset());
            b.setToggle(QStringLiteral("blob"), true);
            b.setToggle(QStringLiteral("strip"), true);
            const BrushSettings s = editor.engine()->brush();
            QVERIFY(s.blob && s.shape == BrushShape::Square && s.followPath);
            QVERIFY(std::abs(s.material.crease - float(control(b, "matCrease")->value())) < 1e-4f);
            copy = b.duplicatePreset(b.presetId());
            QVERIFY(b.presetIsCustom());
            QVERIFY(b.renamePreset(copy, QStringLiteral("Papel do vilão")));
            QVERIFY(b.resetPreset(preset("papel-amassado")));
        }
        BrushController again{&editor, &stage, dir.path()};
        QCOMPARE(again.presetId(), copy);
        QCOMPARE(again.presetName(), QStringLiteral("Papel do vilão"));
        QCOMPARE(again.presetMaterial(), QStringLiteral("Papel amassado"));
        const BrushPreset* p = again.library().find(copy);
        QVERIFY(p && p->settings.blob && p->settings.material.crease > again.library().find(preset("papel-amassado"))->settings.material.crease);
        QVERIFY(again.exportCurrent());
        QCOMPARE(again.importFile(again.importableFiles().value(0)), 1);
        QCOMPARE(again.presetMaterial(), QStringLiteral("Papel amassado"));
    }

    // A borracha ligada ao pincel de papel rasga o papel; a ponta de imagem não se aplica a uma peça.
    void theLinkedEraserTearsThePaper()
    {
        Rig rig;
        rig.brushes.selectPreset(preset("papel-rasgado"));
        rig.brushes.sizeControl()->setValue(90);
        drag(rig, QPointF(300, 280), QPointF(760, 280));
        rig.stage.selectTool(QStringLiteral("eraser"));
        drag(rig, QPointF(520, 200), QPointF(540, 400));
        const QList<Stroke> strokes = cel(rig)->strokes();
        QCOMPARE(strokes.size(), 2);
        QCOMPARE(strokes[1].brush.tool, ToolType::Eraser);
        QVERIFY(strokes[1].brush.usesMaterial());
        rig.brushes.setActiveTool(QStringLiteral("paint"));
        rig.brushes.setTip(QStringLiteral("tip.estrela"));
        QVERIFY(rig.brushes.library().find(preset("papel-rasgado"))->settings.tip.isEmpty());
    }

    // Trocar de pincel com a biblioteca aberta enquanto a janela muda de tamanho, de categoria e de busca: nada quebra.
    void switchingBrushesWhileEverythingMoves()
    {
        Rig rig;
        rig.item("editorView")->setProperty("brushLibraryOpen", true);
        QTRY_VERIFY(rig.item("brushLibraryPanel"));
        QQuickItem* panel = rig.item("brushLibraryPanel");
        const QList<BrushPreset> papers = rig.brushes.library().inCategory(brushcollections::kPapercraft);
        const QStringList categories = {QStringLiteral("Papercraft"), QStringLiteral("Favoritos"), QStringLiteral("Tinta"), QStringLiteral("Papercraft")};
        const QList<QSize> sizes = {QSize(1180, 720), QSize(390, 844), QSize(844, 390), QSize(820, 1180)};
        for (int i = 0; i < 48; ++i) {
            panel->setProperty("category", categories[i % 4]);
            rig.brushes.selectPreset(i % 5 == 4 ? QStringLiteral("flippad.nanquim") : papers[i % 16].id);
            rig.window->resize(sizes[(i / 3) % 4]); // no mesmo instante, antes de qualquer layout
            if (i % 7 == 0)
                rig.brushes.setSearch(i % 2 ? QStringLiteral("papel") : QString());
            if (i % 3 != 0)
                QTest::qWait(3);
        }
        rig.brushes.setSearch(QString());
        panel->setProperty("category", QStringLiteral("Papercraft"));
        QTRY_VERIFY(rig.item("brushFamily_Papel"));
    }

    // Abrir um projeto cheio de peças de papel: a interface continua respondendo enquanto as miniaturas são feitas.
    void openingAPaperProjectDoesNotFreezeTheInterface()
    {
        Rig rig;
        while (rig.editor.document()->frameCount() < 16)
            rig.editor.addFrame();
        DrawingEngine* engine = rig.editor.engine();
        for (int f = 0; f < rig.editor.document()->frameCount(); ++f) {
            rig.editor.selectFrame(f);
            for (int k = 0; k < 5; ++k) {
                rig.brushes.selectPreset(preset(k % 2 ? "papelao" : "papel-rasgado"));
                InputSample s;
                s.position = QPointF(200, 150 + 80 * k + 5 * f);
                QVERIFY(engine->beginStroke(s));
                for (int i = 1; i <= 20; ++i) {
                    s.position = QPointF(200 + 30 * i, 150 + 80 * k + 5 * f + 20 * std::sin(i * 0.5));
                    engine->addSample(s);
                }
                QVERIFY(engine->endStroke());
            }
        }
        const QString path = rig.dir.filePath(QStringLiteral("papel.flipad"));
        QVERIFY(rig.editor.saveProject(path));
        QVERIFY(rig.editor.openProject(path));
        int waited = 0;
        const auto settled = [&] {
            QList<QQuickItem*> all;
            rig.items(rig.window->contentItem(), &all);
            int shown = 0, waiting = 0;
            for (QQuickItem* i : std::as_const(all))
                if (auto* t = qobject_cast<ThumbnailItem*>(i); t && t->isVisible() && t->frameId() > 0) {
                    ++shown;
                    waiting += t->isWaiting();
                }
            waited = std::max(waited, waiting);
            return shown > 0 && waiting == 0;
        };
        QTest::qWait(1);
        QTRY_VERIFY(settled());
        QVERIFY(waited > 0 || QThread::idealThreadCount() < 2); // (com um núcleo só, tudo é feito na hora)
        // e o que aparece é o desenho, não o papel em branco
        const int middle = rig.editor.document()->frameCount() / 2;
        FrameRenderer renderer(rig.editor.engine());
        QVERIFY(tones(renderer.layerThumbnail(rig.editor.document()->frameAt(middle).id(), rig.editor.currentLayerId(), 96)) > 60);
    }
};

QTEST_MAIN(TstPinceis)
#include "tst_pinceis.moc"
