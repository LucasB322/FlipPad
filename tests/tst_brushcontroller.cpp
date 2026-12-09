// BrushController + SliderControl: tamanho/opacidade por ferramenta, predefinições, ajustes, borracha com o formato do
// pincel, sincronia com o caminho antigo do EditorController, cores (HSV, hex, recentes, paletas), conta-gotas pela vista
// do Stage e "arrastar e soltar cor" no canvas real (Stage e Backstage). Persistência entre sessões.
#include <QtQuick/QQuickWindow>
#include <QtTest>

#include "app/BrushController.h"
#include "app/EditorController.h"
#include "app/SliderControl.h"
#include "app/StageController.h"
#include "rendering/DrawingCanvasItem.h"

using namespace flippad;

namespace {
AnimationSettings smallCanvas()
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 100;
    return s;
}

InputSample sample(double x, double y, double pressure = 1.0)
{
    InputSample s;
    s.position = QPointF(x, y);
    s.pressure = pressure;
    return s;
}

void drawLine(EditorController& c, QPointF a, QPointF b, int steps = 12)
{
    c.engine()->beginStroke(sample(a.x(), a.y()));
    for (int i = 1; i <= steps; ++i) {
        const double t = double(i) / steps;
        c.engine()->addSample(sample(a.x() + (b.x() - a.x()) * t, a.y() + (b.y() - a.y()) * t));
    }
    c.engine()->endStroke();
}
} // namespace

struct Rig {
    QTemporaryDir dir;
    std::unique_ptr<EditorController> editor = std::make_unique<EditorController>(smallCanvas(), 3);
    std::unique_ptr<StageController> stage;
    std::unique_ptr<BrushController> brushes;
    Rig() { reopen(); }
    // recria os controladores (mesma pasta de dados): simula fechar e abrir o aplicativo
    void reopen()
    {
        brushes.reset();
        stage = std::make_unique<StageController>(editor.get(), dir.filePath(QStringLiteral("interface.ini")));
        brushes = std::make_unique<BrushController>(editor.get(), stage.get(), dir.filePath(QStringLiteral("pinceis")));
    }
    const BrushSettings& brush() const { return editor->engine()->brush(); }
    CelPtr cel() const { return editor->document()->cel(editor->document()->currentFrameId(), editor->document()->currentLayerId()); }
};

class TstBrushController : public QObject {
    Q_OBJECT
private slots:
    void sliderTapDragFineLockAndSteps()
    {
        SliderControl s(QStringLiteral("opacity"), QStringLiteral("Opacidade"), 0, 1, SliderControl::Scale::Linear,
                        SliderControl::Format::Percent);
        QSignalSpy edited(&s, &SliderControl::edited);
        s.setValue(0.5);
        QCOMPARE(edited.count(), 0); // programático não conta como edição
        s.press(0.8); // toque direto: vai para onde tocou
        QCOMPARE(s.value(), 0.8);
        QVERIFY(s.isDragging());
        s.moveTo(0.3); // arraste contínuo
        QCOMPARE(s.value(), 0.3);
        s.beginFine(); // toque longo: a partir daqui 1/10 do movimento, sem pular
        QCOMPARE(s.value(), 0.3);
        s.moveTo(0.8);
        QVERIFY(std::abs(s.value() - 0.35) < 1e-9);
        s.release();
        QVERIFY(!s.isFine()); // o fino do toque longo acaba ao soltar
        s.toggleFineLock(); // botão direito: trava o modo fino
        s.press(0.0);
        QVERIFY(std::abs(s.value() - 0.35) < 1e-9); // tocar no modo fino não pula
        s.moveTo(-1.0);
        QVERIFY(std::abs(s.value() - 0.25) < 1e-9);
        s.release();
        QVERIFY(s.isFine() && s.isFineLocked());
        s.toggleFineLock();
        QVERIFY(!s.isFine());
        s.step(5);
        QVERIFY(std::abs(s.value() - 0.30) < 1e-9);
        s.step(-1000);
        QCOMPARE(s.value(), 0.0); // preso aos limites
        QCOMPARE(s.text(), QStringLiteral("0%"));
        s.press(std::nan(""));
        QCOMPARE(s.value(), 0.0);
        QVERIFY(edited.count() >= 5);

        SliderControl size(QStringLiteral("size"), QStringLiteral("Tamanho"), 1, 200, SliderControl::Scale::Logarithmic,
                           SliderControl::Format::Pixels);
        size.press(0.5); // logarítmico: o meio é ~14 px (mais precisão nos pincéis finos)
        size.release();
        QVERIFY(size.value() > 12 && size.value() < 16);
        QCOMPARE(size.text(), QStringLiteral("%1 px").arg(std::lround(size.value())));
        size.setValue(3.25);
        QCOMPARE(size.text(), QStringLiteral("3.3 px"));
        QVERIFY(std::abs(size.position() - std::log(3.25) / std::log(200.0)) < 1e-9);
    }

    void eachToolKeepsItsOwnSizeAndOpacityAndTheEngineFollows()
    {
        Rig r;
        r.stage->selectTool(QStringLiteral("pencil"));
        r.brushes->sizeControl()->press(0); // 1 px
        r.brushes->sizeControl()->moveTo(0.7);
        r.brushes->sizeControl()->release();
        const double paintSize = r.brushes->sizeControl()->value();
        r.brushes->opacityControl()->press(0.4);
        r.brushes->opacityControl()->release();
        QVERIFY(std::abs(double(r.brush().width) - paintSize) < 1e-4);
        const double paintOpacity = r.brushes->opacityControl()->value(); // 0.01 + 0.4 * 0.99
        QVERIFY(std::abs(paintOpacity - 0.406) < 1e-9);
        QVERIFY(std::abs(r.brush().opacity - float(paintOpacity)) < 1e-6f);
        QCOMPARE(r.brush().tool, ToolType::Brush);

        r.stage->selectTool(QStringLiteral("eraser"));
        QCOMPARE(r.brush().tool, ToolType::Eraser);
        QCOMPARE(r.stage->tool(), QStringLiteral("eraser"));
        QVERIFY(std::abs(r.brushes->sizeControl()->value() - paintSize) > 1); // a borracha tem o seu tamanho
        r.brushes->sizeControl()->setValue(50);
        emit r.brushes->sizeControl()->edited(50);
        QCOMPARE(r.brush().width, 50.f);

        r.stage->selectTool(QStringLiteral("smudge"));
        QCOMPARE(r.brush().tool, ToolType::Smudge);
        QCOMPARE(r.brush().engine, BrushEngine::Dab);
        QCOMPARE(r.brushes->presetId(), BrushLibrary::defaultSmudgeId());
        r.brushes->strengthControl()->press(0.2);
        r.brushes->strengthControl()->release();
        QVERIFY(std::abs(r.brush().strength - 0.2f) < 1e-3f);

        r.stage->selectTool(QStringLiteral("pencil")); // volta com os valores de antes
        QVERIFY(std::abs(r.brushes->sizeControl()->value() - paintSize) < 1e-9);
        QVERIFY(std::abs(r.brushes->opacityControl()->value() - paintOpacity) < 1e-9);
        r.stage->selectTool(QStringLiteral("eraser"));
        QCOMPARE(r.brushes->sizeControl()->value(), 50.0);
    }

    void theEraserUsesTheBrushShapeUnlessUnlinked()
    {
        Rig r;
        r.brushes->selectPreset(QStringLiteral("flippad.marcador")); // quadrado
        const BrushShape shape = r.brush().shape;
        QCOMPARE(r.brush().engine, BrushEngine::Dab);
        r.stage->selectTool(QStringLiteral("eraser"));
        QVERIFY(r.brushes->eraserLinked());
        QCOMPARE(r.brush().shape, shape); // mesma forma e dureza do pincel de pintura
        QCOMPARE(r.brushes->presetId(), QStringLiteral("flippad.marcador"));
        r.brushes->selectPreset(QStringLiteral("flippad.giz")); // escolher para a borracha desliga o vínculo
        QVERIFY(!r.brushes->eraserLinked());
        QCOMPARE(r.brush().tool, ToolType::Eraser);
        QCOMPARE(r.brushes->presetId(), QStringLiteral("flippad.giz"));
        r.stage->selectTool(QStringLiteral("pencil"));
        QCOMPARE(r.brushes->presetId(), QStringLiteral("flippad.marcador")); // o pincel de pintura não mudou
        // apagar com o pincel texturizado respeita opacidade e pressão (o traço guarda o pincel completo)
        r.stage->selectTool(QStringLiteral("eraser"));
        drawLine(*r.editor, QPointF(20, 50), QPointF(120, 50));
        QCOMPARE(r.cel()->strokes().constLast().brush.tool, ToolType::Eraser);
        QCOMPARE(r.cel()->strokes().constLast().brush.grain, r.brushes->library().find(QStringLiteral("flippad.giz"))->settings.grain);
    }

    void presetsAdjustmentsAndSmudgePresetsSwitchTheTool()
    {
        Rig r;
        QSignalSpy toolChanged(r.stage.get(), &StageController::toolChanged);
        r.brushes->selectPreset(QStringLiteral("flippad.borrao-texturizado"));
        QCOMPARE(r.brushes->activeTool(), QStringLiteral("smudge"));
        QCOMPARE(r.stage->tool(), QStringLiteral("smudge"));
        QVERIFY(toolChanged.count() > 0);
        r.brushes->selectPreset(QStringLiteral("flippad.guache")); // de volta à pintura
        QCOMPARE(r.stage->tool(), QStringLiteral("pencil"));
        QCOMPARE(r.brush().shape, r.brushes->library().find(QStringLiteral("flippad.guache"))->settings.shape);

        // ajustes básicos aparecem como controles e mudam o pincel e a predefinição
        SliderControl* hardness = nullptr;
        for (const QVariant& v : r.brushes->paramControls())
            if (auto* c = qobject_cast<SliderControl*>(v.value<QObject*>()); c && c->key() == QLatin1String("hardness"))
                hardness = c;
        QVERIFY(hardness);
        hardness->press(0.1);
        hardness->release();
        QVERIFY(std::abs(r.brush().hardness - 0.1f) < 1e-3f);
        QVERIFY(std::abs(r.brushes->library().find(QStringLiteral("flippad.guache"))->settings.hardness - 0.1f) < 1e-3f);
        // a estabilização da predefinição chega ao motor (e o ajuste dela também)
        for (const char* id : {"flippad.nanquim", "flippad.caneta", "flippad.pena"}) {
            r.brushes->selectPreset(QString::fromLatin1(id));
            QCOMPARE(r.editor->engine()->stabilization(), r.brushes->library().find(QString::fromLatin1(id))->stabilization);
        }
        QVERIFY(r.editor->engine()->stabilization() > 0.f);
        for (const QVariant& v : r.brushes->paramControls())
            if (auto* c = qobject_cast<SliderControl*>(v.value<QObject*>()); c && c->key() == QLatin1String("stabilization")) {
                c->press(0.9);
                c->release();
            }
        QVERIFY(std::abs(r.editor->engine()->stabilization() - 0.9f) < 1e-3f);
        // o pincel clássico só mostra os ajustes que ele usa
        r.brushes->selectPreset(BrushLibrary::defaultPaintId());
        QCOMPARE(r.brushes->paramControls().size(), 2);

        // criar predefinição com o tamanho e a opacidade atuais; favoritar; apagar
        r.brushes->sizeControl()->setValue(42);
        emit r.brushes->sizeControl()->edited(42);
        const QString id = r.brushes->saveAsNewPreset(QStringLiteral("Contorno grosso"));
        QVERIFY(!id.isEmpty());
        QCOMPARE(r.brushes->presetId(), id);
        QVERIFY(r.brushes->presetIsCustom());
        QCOMPARE(r.brushes->library().find(id)->settings.width, 42.f);
        r.brushes->toggleFavorite(id);
        bool inFavorites = false;
        for (const QVariant& v : r.brushes->presetsIn(QStringLiteral("Favoritos")))
            inFavorites = inFavorites || v.toMap().value("id").toString() == id;
        QVERIFY(inFavorites);
        QVERIFY(!r.brushes->deletePreset(BrushLibrary::defaultPaintId()));
        QVERIFY(r.brushes->deletePreset(id));
        QCOMPARE(r.brushes->presetId(), BrushLibrary::defaultPaintId()); // volta ao padrão
    }

    void exportImportAndRestoreThroughTheController()
    {
        Rig r;
        const QString id = r.brushes->saveAsNewPreset(QStringLiteral("Para trocar"));
        QVERIFY(r.brushes->exportCurrent());
        QCOMPARE(r.brushes->importableFiles().size(), 1);
        QVERIFY(r.brushes->importableFiles().first().endsWith(QLatin1String(".flipbrush")));
        QCOMPARE(r.brushes->importFile(r.brushes->importableFiles().first()), 1);
        QVERIFY(r.brushes->status().contains(QStringLiteral("importado")));
        QFile bad(r.brushes->exchangeFolder() + QStringLiteral("/ruim.flipbrush"));
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("{\"format\":\"outro\"}");
        bad.close();
        QCOMPARE(r.brushes->importFile(bad.fileName()), 0);
        QVERIFY(r.brushes->status().contains(QStringLiteral("Não foi possível importar")));

        // ajuste num padrão (pelo controle de ajustes) + restaurar
        r.brushes->selectPreset(QStringLiteral("flippad.nanquim"));
        const float factory = r.brushes->library().find(QStringLiteral("flippad.nanquim"))->settings.hardness;
        for (const QVariant& v : r.brushes->paramControls())
            if (auto* c = qobject_cast<SliderControl*>(v.value<QObject*>()); c && c->key() == QLatin1String("hardness")) {
                c->press(0.0);
                c->release();
            }
        QCOMPARE(r.brushes->library().find(QStringLiteral("flippad.nanquim"))->settings.hardness, 0.f);
        r.brushes->restoreDefaults();
        QCOMPARE(r.brushes->library().find(QStringLiteral("flippad.nanquim"))->settings.hardness, factory);
        QCOMPARE(r.brush().hardness, factory); // o pincel em uso também voltou
        QVERIFY(r.brushes->library().find(id)); // o personalizado ficou
        QVERIFY(r.brushes->exportFavorites());
    }

    void legacyEditorSettersStayInSync()
    {
        Rig r;
        r.editor->setBrushWidth(14);
        QCOMPARE(r.brushes->sizeControl()->value(), 14.0);
        r.editor->setBrushColor(QColor("#E8453C"));
        QCOMPARE(r.brushes->color(), QColor("#E8453C"));
        QCOMPARE(r.brushes->hex(), QStringLiteral("#E8453C"));
        r.editor->setEraser(true);
        QCOMPARE(r.brushes->activeTool(), QStringLiteral("erase"));
        QCOMPARE(r.stage->tool(), QStringLiteral("eraser"));
        r.editor->setEraser(false);
        QCOMPARE(r.stage->tool(), QStringLiteral("pencil"));
        QCOMPARE(r.brushes->sizeControl()->value(), 14.0);
        QCOMPARE(r.brush().color, QColor("#E8453C"));
    }

    void colorsHsvHexPreviousRecentsAndPalettes()
    {
        Rig r;
        r.brushes->setHsv(0.0, 1.0, 1.0);
        QCOMPARE(r.brush().color, QColor(255, 0, 0));
        r.brushes->setHsv(1.0 / 3.0, 1.0, 0.5);
        QCOMPARE(r.brushes->color().green(), 128);
        QCOMPARE(r.brushes->previousColor(), QColor(255, 0, 0));
        QVERIFY(std::abs(r.brushes->saturationControl()->value() - 1.0) < 1e-9);
        r.brushes->brightnessControl()->press(1.0); // controle de brilho
        r.brushes->brightnessControl()->release();
        QCOMPARE(r.brushes->color(), QColor(0, 255, 0));
        r.brushes->setHsv(0.6, 0.0, 0.5); // cinza: a matiz pedida continua (o anel não "pula")
        QVERIFY(std::abs(r.brushes->hue() - 0.6) < 1e-9);
        r.brushes->saturationControl()->press(1.0);
        r.brushes->saturationControl()->release();
        QVERIFY(r.brushes->color().blue() > r.brushes->color().red()); // matiz 0.6 = azul
        QVERIFY(r.brushes->setHex(QStringLiteral("1f63ff")));
        QCOMPARE(r.brushes->color(), QColor("#1F63FF"));
        QVERIFY(!r.brushes->setHex(QStringLiteral("#12")));
        QVERIFY(!r.brushes->setHex(QStringLiteral("azul")));
        QCOMPARE(r.brushes->color(), QColor("#1F63FF"));
        r.brushes->setHsv(std::nan(""), 1, 1);
        QCOMPARE(r.brushes->color(), QColor("#1F63FF"));

        // recentes: só as cores USADAS no desenho (traço ou preenchimento), não a borracha
        QVERIFY(r.brushes->recentColors().isEmpty());
        drawLine(*r.editor, QPointF(10, 20), QPointF(90, 20));
        QCOMPARE(r.brushes->recentColors().size(), 1);
        QCOMPARE(r.brushes->recentColors().first().value<QColor>(), QColor("#1F63FF"));
        r.stage->selectTool(QStringLiteral("eraser"));
        drawLine(*r.editor, QPointF(10, 20), QPointF(40, 20));
        QCOMPARE(r.brushes->recentColors().size(), 1);

        const int before = int(r.brushes->palettes().size());
        const int p = r.brushes->createPalette(QStringLiteral("Céu"));
        QCOMPARE(p, before);
        r.brushes->addColorToPalette(p);
        QCOMPARE(r.brushes->palettes().at(p).toMap().value("colors").toList().size(), 1);

        r.reopen(); // tudo volta ao abrir de novo
        QCOMPARE(r.brushes->color(), QColor("#1F63FF"));
        QCOMPARE(int(r.brushes->palettes().size()), before + 1);
        QCOMPARE(r.brushes->recentColors().size(), 1);
        QCOMPARE(r.brushes->activeTool(), QStringLiteral("erase"));
        r.brushes->removeColorFromPalette(p, 0);
        r.brushes->deletePalette(p);
        QCOMPARE(int(r.brushes->palettes().size()), before);
    }

    void toolStateAndCustomPresetsPersist()
    {
        Rig r;
        r.brushes->selectPreset(QStringLiteral("flippad.lapis-macio"));
        r.brushes->sizeControl()->setValue(17);
        emit r.brushes->sizeControl()->edited(17);
        const QString id = r.brushes->saveAsNewPreset(QStringLiteral("Meu lápis"));
        r.brushes->toggleFavorite(id);
        r.reopen();
        QCOMPARE(r.brushes->presetId(), id);
        QCOMPARE(r.brushes->sizeControl()->value(), 17.0);
        QVERIFY(r.brushes->library().isFavorite(id));
        QCOMPARE(r.brush().width, 17.f);
    }

    void eyedropperPicksTheVisibleColorAndReturnsToThePreviousTool()
    {
        Rig r;
        r.brushes->setColor(QColor("#E8453C"));
        r.brushes->sizeControl()->setValue(20);
        emit r.brushes->sizeControl()->edited(20);
        drawLine(*r.editor, QPointF(20, 50), QPointF(180, 50));
        r.brushes->setColor(Qt::black);
        r.stage->selectTool(QStringLiteral("smudge"));
        r.brushes->startEyedropper();
        QCOMPARE(r.stage->tool(), QStringLiteral("eyedropper"));
        QCOMPARE(r.stage->viewport()->mode(), StageViewport::Pick);
        emit r.stage->viewport()->pickRequested(QPointF(100, 50), false); // arrastando: a cor acompanha
        QCOMPARE(r.brushes->color(), QColor("#E8453C"));
        QCOMPARE(r.stage->tool(), QStringLiteral("eyedropper"));
        emit r.stage->viewport()->pickRequested(QPointF(100, 90), false); // papel do Stage
        QCOMPARE(r.brushes->color().alpha(), 255);
        QVERIFY(r.brushes->color() != QColor("#E8453C"));
        emit r.stage->viewport()->pickRequested(QPointF(100, 50), true); // soltar confirma e volta
        QCOMPARE(r.brushes->color(), QColor("#E8453C"));
        QCOMPARE(r.stage->tool(), QStringLiteral("smudge"));
        // no Backstage vazio não há cor: nada muda
        r.brushes->startEyedropper();
        emit r.stage->viewport()->pickRequested(QPointF(-500, -500), true);
        QCOMPARE(r.brushes->color(), QColor("#E8453C"));
        QCOMPARE(r.stage->tool(), QStringLiteral("smudge"));
    }

    void droppingAColorOnTheCanvasFillsTheRegionUnderIt()
    {
        Rig r;
        QQuickWindow window;
        auto item = std::make_unique<DrawingCanvasItem>();
        item->setParentItem(window.contentItem());
        item->setPosition(QPointF(10, 10));
        item->setSize(QSizeF(400, 200));
        item->setRenderer(r.editor->renderer());
        item->setViewport(r.stage->viewport());
        window.resize(420, 220);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        r.stage->viewport()->fit();
        r.brushes->setCanvas(item.get());
        // um quadrado fechado no meio do Stage
        r.brushes->setColor(Qt::black);
        r.brushes->sizeControl()->setValue(3);
        emit r.brushes->sizeControl()->edited(3);
        drawLine(*r.editor, QPointF(60, 20), QPointF(140, 20));
        drawLine(*r.editor, QPointF(140, 20), QPointF(140, 80));
        drawLine(*r.editor, QPointF(140, 80), QPointF(60, 80));
        drawLine(*r.editor, QPointF(60, 80), QPointF(60, 20));
        const int steps = r.editor->undoStack()->count();

        const QPointF inside = item->mapToScene(item->toItem(QPointF(100, 50)));
        QVERIFY(r.brushes->dropColor(inside, QColor("#26C281")));
        QCOMPARE(r.editor->undoStack()->count(), steps + 1);
        QCOMPARE(r.editor->undoStack()->undoText(), QStringLiteral("Preenchimento"));
        QCOMPARE(r.brushes->color(), QColor("#26C281")); // a cor solta vira a cor atual
        const QImage frame = r.editor->renderer()->composeFrame(r.editor->document()->currentFrameId());
        QCOMPARE(frame.pixelColor(100, 50), QColor("#26C281"));
        QVERIFY(frame.pixelColor(20, 50) != QColor("#26C281")); // fora do contorno não muda
        QVERIFY(!r.brushes->colorDragActive());

        // fora do canvas: nada
        QVERIFY(!r.brushes->dropColor(QPointF(-50, -50), Qt::red));
        QCOMPARE(r.editor->undoStack()->count(), steps + 1);
        r.editor->undo(); // desfazer tira o preenchimento
        QVERIFY(r.editor->renderer()->composeFrame(r.editor->document()->currentFrameId()).pixelColor(100, 50) != QColor("#26C281"));
        // camada bloqueada: nada, com aviso
        r.editor->setLayerLocked(r.editor->document()->currentLayerId(), true);
        const int locked = r.editor->undoStack()->count();
        QVERIFY(!r.brushes->dropColor(inside, Qt::red));
        QVERIFY(!r.brushes->status().isEmpty());
        QCOMPARE(r.editor->undoStack()->count(), locked);
    }

    void smudgeThroughTheControllerIsOneNamedUndoStep()
    {
        Rig r;
        r.brushes->setColor(QColor("#1F63FF"));
        r.brushes->sizeControl()->setValue(16);
        emit r.brushes->sizeControl()->edited(16);
        drawLine(*r.editor, QPointF(20, 50), QPointF(100, 50));
        const int steps = r.editor->undoStack()->count();
        r.stage->selectTool(QStringLiteral("smudge"));
        drawLine(*r.editor, QPointF(60, 50), QPointF(60, 90), 20);
        QCOMPARE(r.editor->undoStack()->count(), steps + 1);
        QCOMPARE(r.editor->undoStack()->undoText(), QStringLiteral("Mistura"));
        QVERIFY(r.cel()->strokes().constLast().patch.isValid());
        QCOMPARE(r.brushes->recentColors().size(), 1); // misturar não conta como "cor usada"
    }
};

QTEST_MAIN(TstBrushController)
#include "tst_brushcontroller.moc"
