// Seleção, transformação e filtros no editor (V.3 fase 5), sem interface: gestos, pré-visualização sem gravar, um passo
// no histórico ao confirmar, nada muda fora da seleção nem nas outras camadas, Stage e Backstage, vários quadros,
// caminho vetorial x pixels, filtros na seleção e cadeia de efeitos da camada, máscaras, desfazer/refazer e desenhos
// grandes.
#include <QElapsedTimer>
#include <algorithm>
#include <QPainter>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "app/EditorController.h"
#include "app/SelectionController.h"
#include "app/StageController.h"
#include "app/TimelineController.h"
#include "drawing/Filters.h"
#include "persistence/ProjectSerializer.h"
#include "rendering/FrameRenderer.h"
#include "timeline/FrameSelection.h"

using namespace flippad;

namespace {
AnimationSettings canvas(int w = 160, int h = 100)
{
    AnimationSettings s;
    s.canvasWidth = w;
    s.canvasHeight = h;
    return s;
}

InputSample sample(double x, double y)
{
    InputSample s;
    s.position = QPointF(x, y);
    return s;
}

void line(EditorController& c, QPointF a, QPointF b, float width = 6, QColor color = QColor(20, 20, 20))
{
    c.setBrushWidth(width);
    c.setBrushColor(color);
    c.engine()->beginStroke(sample(a.x(), a.y()));
    for (int i = 1; i <= 10; ++i)
        c.engine()->addSample(sample(a.x() + (b.x() - a.x()) * i / 10.0, a.y() + (b.y() - a.y()) * i / 10.0));
    c.engine()->endStroke();
}

// imagem da célula na área `area` (transparente onde não há desenho)
QImage cel(EditorController& c, FrameId f, LayerId l, const QRect& area)
{
    QImage img(area.size(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    const CelRaster r = c.engine()->celRaster(f, l);
    if (!r.isNull()) {
        QPainter p(&img);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(r.origin - area.topLeft(), r.image);
    }
    return img;
}

QImage current(EditorController& c, const QRect& area)
{
    return cel(c, c.document()->currentFrameId(), c.document()->currentLayerId(), area);
}

int alphaAt(const QImage& img, const QRect& area, QPoint p)
{
    return qAlpha(img.pixel(p - area.topLeft()));
}

struct Rig {
    QTemporaryDir dir;
    EditorController editor{canvas(), 3};
    StageController stage{&editor, dir.filePath(QStringLiteral("interface.ini"))};
    TimelineController timeline{&editor, dir.filePath(QStringLiteral("timeline.ini"))};
    SelectionController sel{&editor, &stage};
    Rig() { sel.setTimeline(&timeline); }
    AnimationDocument* doc() { return editor.document(); }
    QRect area() const { return editor.engine()->workspaceRect(); }
    void drag(QPointF a, QPointF b, int modifiers = 0)
    {
        sel.pointer(StageViewport::EditPress, a, modifiers);
        for (int i = 1; i <= 5; ++i)
            sel.pointer(StageViewport::EditDrag, a + (b - a) * (i / 5.0), modifiers);
        sel.pointer(StageViewport::EditRelease, b, modifiers);
    }
    // uma camada diferente da atual e sem desenho
    LayerId emptyLayer()
    {
        for (int i = 0; i < doc()->layerCount(); ++i) {
            const LayerId id = doc()->layerAt(i).id;
            bool empty = id != doc()->currentLayerId();
            for (const AnimationFrame& f : doc()->scene().frames)
                empty = empty && !f.cel(id);
            if (empty)
                return id;
        }
        return kInvalidLayerId;
    }
    QList<CelPtr> layerCels(LayerId l)
    {
        QList<CelPtr> out;
        for (const AnimationFrame& f : doc()->scene().frames)
            out << f.cel(l);
        return out;
    }
};
} // namespace

class TstSelection : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    // ------------------------------------------------------------------------------------------ seleção
    void gesturesBuildTheSelection()
    {
        Rig r;
        QVERIFY(r.area().contains(QRect(-10, -10, 180, 120))); // há Backstage em volta do Stage
        r.stage.selectTool(QStringLiteral("select"));
        QCOMPARE(r.stage.tool(), QStringLiteral("select"));
        QCOMPARE(r.stage.viewport()->mode(), StageViewport::Edit);
        // retângulo
        r.sel.setMode(QStringLiteral("rect"));
        r.drag(QPointF(10.2, 10.7), QPointF(40.5, 30.1));
        QVERIFY(r.sel.hasSelection());
        QCOMPARE(r.sel.mask().bounds(), QRect(QPoint(10, 10), QPoint(40, 30))); // borda nos pixels inteiros que o gesto toca
        QCOMPARE(r.sel.selectionLabel(), QStringLiteral("31 × 21 px"));
        QVERIFY(!r.stage.viewport()->editOverlay().selection.isEmpty()); // contorno visível
        // Shift adiciona uma elipse; Alt remove um pedaço
        r.sel.setMode(QStringLiteral("ellipse"));
        r.drag(QPointF(80, 20), QPointF(120, 60), Qt::ShiftModifier);
        QCOMPARE(r.sel.mask().coverageAt(QPoint(20, 20)), 255);
        QCOMPARE(r.sel.mask().coverageAt(QPoint(100, 40)), 255);
        r.sel.setMode(QStringLiteral("rect"));
        r.drag(QPointF(10, 10), QPointF(20, 30), Qt::AltModifier);
        QCOMPARE(r.sel.mask().coverageAt(QPoint(15, 20)), 0);
        QCOMPARE(r.sel.mask().coverageAt(QPoint(30, 20)), 255);
        // "remover" como opção fixa (sem tecla), depois "adicionar"
        r.sel.setOp(QStringLiteral("subtract"));
        r.drag(QPointF(80, 20), QPointF(100, 60));
        QCOMPARE(r.sel.mask().coverageAt(QPoint(90, 40)), 0);
        r.sel.setOp(QStringLiteral("add"));
        r.drag(QPointF(-8, -8), QPointF(-2, -2)); // no Backstage também
        QCOMPARE(r.sel.mask().coverageAt(QPoint(-5, -5)), 255);
        // laço substituindo
        r.sel.setOp(QStringLiteral("replace"));
        r.sel.setMode(QStringLiteral("lasso"));
        r.sel.pointer(StageViewport::EditPress, QPointF(50, 50), 0);
        r.sel.pointer(StageViewport::EditDrag, QPointF(90, 50), 0);
        QVERIFY(!r.stage.viewport()->editOverlay().draft.isEmpty()); // rascunho do laço aparece enquanto desenha
        r.sel.pointer(StageViewport::EditDrag, QPointF(50, 90), 0);
        r.sel.pointer(StageViewport::EditRelease, QPointF(50, 90), 0);
        QVERIFY(r.stage.viewport()->editOverlay().draft.isEmpty());
        QCOMPARE(r.sel.mask().coverageAt(QPoint(30, 20)), 0);
        QCOMPARE(r.sel.mask().coverageAt(QPoint(55, 55)), 255);
        QCOMPARE(r.sel.mask().coverageAt(QPoint(85, 85)), 0);
        // inverter, tudo, limpar; tocar sem arrastar limpa
        r.sel.invert();
        QCOMPARE(r.sel.mask().coverageAt(QPoint(55, 55)), 0);
        QCOMPARE(r.sel.mask().coverageAt(QPoint(5, 5)), 255);
        r.sel.selectAll();
        QCOMPARE(r.sel.mask().bounds(), r.area());
        r.sel.clear();
        QVERIFY(!r.sel.hasSelection());
        r.sel.setMode(QStringLiteral("rect"));
        r.drag(QPointF(10, 10), QPointF(30, 30));
        r.sel.pointer(StageViewport::EditPress, QPointF(5, 5), 0);
        r.sel.pointer(StageViewport::EditRelease, QPointF(5, 5), 0);
        QVERIFY(!r.sel.hasSelection());
        // a seleção não entra no histórico
        QVERIFY(!r.editor.canUndo());
    }

    void automaticSelectionUsesTheCurrentLayer()
    {
        Rig r;
        line(r.editor, QPointF(20, 20), QPointF(60, 20), 8, QColor(200, 30, 30));
        line(r.editor, QPointF(20, 60), QPointF(60, 60), 8, QColor(30, 30, 200));
        r.stage.selectTool(QStringLiteral("select"));
        r.sel.setMode(QStringLiteral("auto"));
        r.sel.toleranceControl()->setValue(10);
        r.sel.pointer(StageViewport::EditPress, QPointF(40, 20), 0);
        QVERIFY(r.sel.mask().coverageAt(QPoint(40, 20)) == 255);
        QCOMPARE(r.sel.mask().coverageAt(QPoint(40, 60)), 0); // o azul não
        r.sel.setContiguous(false);
        r.sel.pointer(StageViewport::EditPress, QPointF(40, 60), Qt::ShiftModifier);
        QVERIFY(r.sel.mask().coverageAt(QPoint(40, 60)) == 255);
        // em outra camada (vazia) o toque pega o vazio inteiro
        r.editor.selectLayer(r.emptyLayer());
        r.sel.pointer(StageViewport::EditPress, QPointF(40, 20), 0);
        QCOMPARE(r.sel.mask().bounds(), r.area());
    }

    // ------------------------------------------------------------------------------------------ transformação
    void transformPreviewsWithoutWritingAndConfirmsOnce()
    {
        Rig r;
        const LayerId l0 = r.doc()->currentLayerId();
        line(r.editor, QPointF(20, 30), QPointF(40, 30));  // esquerda: será movida
        line(r.editor, QPointF(110, 30), QPointF(140, 30)); // direita: fora da seleção
        r.editor.selectLayer(r.doc()->layerAt(1).id);
        line(r.editor, QPointF(20, 70), QPointF(140, 70)); // outra camada
        const LayerId l1 = r.doc()->currentLayerId();
        r.editor.selectLayer(l0);
        const QRect area = r.area();
        const QImage before0 = cel(r.editor, r.doc()->currentFrameId(), l0, area);
        const CelPtr cel0 = r.doc()->cel(r.doc()->currentFrameId(), l0);
        const CelPtr cel1 = r.doc()->cel(r.doc()->currentFrameId(), l1);
        const int steps = r.editor.undoStack()->count();

        r.stage.selectTool(QStringLiteral("select"));
        r.drag(QPointF(10, 15), QPointF(60, 45));
        QVERIFY(r.sel.beginTransform());
        QCOMPARE(r.stage.tool(), QStringLiteral("transform"));
        QVERIFY(r.stage.viewport()->editOverlay().box);
        r.sel.nudge(30, 5);
        r.sel.nudge(-10, 0); // ajuste fino pelo teclado
        r.sel.flushPreview();
        QVERIFY(r.editor.renderer()->hasPreviewOverride());
        // nada foi gravado: mesmos ponteiros e o mesmo histórico
        QCOMPARE(r.doc()->cel(r.doc()->currentFrameId(), l0), cel0);
        QCOMPARE(r.editor.undoStack()->count(), steps);
        QCOMPARE(r.sel.transformLabel(), QStringLiteral("100% · 0°"));
        QVERIFY(r.sel.confirmTransform());
        QVERIFY(!r.sel.transforming());
        QVERIFY(!r.editor.renderer()->hasPreviewOverride());
        QCOMPARE(r.stage.tool(), QStringLiteral("select"));
        QCOMPARE(r.editor.undoStack()->count(), steps + 1);
        QCOMPARE(r.editor.undoText(), QStringLiteral("Transformar"));
        // a outra camada é exatamente a mesma
        QCOMPARE(r.doc()->cel(r.doc()->currentFrameId(), l1), cel1);
        // a parte de fora da seleção ficou idêntica; a de dentro andou 20,5 (translação inteira = cópia exata)
        const QImage after0 = cel(r.editor, r.doc()->currentFrameId(), l0, area);
        for (int y = 0; y < area.height(); ++y)
            for (int x = 0; x < area.width(); ++x) {
                const QPoint p = area.topLeft() + QPoint(x, y);
                const QPoint from = p - QPoint(20, 5);
                const bool inDest = QRect(10, 15, 50, 30).contains(from);
                const bool inSource = QRect(10, 15, 50, 30).contains(p);
                if (inDest)
                    QCOMPARE(after0.pixel(x, y), before0.pixel(from - area.topLeft()));
                else if (!inSource)
                    QCOMPARE(after0.pixel(x, y), before0.pixel(x, y));
                else
                    QCOMPARE(qAlpha(after0.pixel(x, y)), 0); // o lugar de onde saiu ficou vazio
            }
        // a seleção acompanhou o desenho
        QCOMPARE(r.sel.mask().bounds(), QRect(30, 20, 50, 30));
        // desfazer / refazer
        r.editor.undo();
        QCOMPARE(r.doc()->cel(r.doc()->currentFrameId(), l0), cel0);
        r.editor.redo();
        QCOMPARE(cel(r.editor, r.doc()->currentFrameId(), l0, area), after0);
    }

    void cancelToolSwitchFrameChangeAndUndoNeverWrite()
    {
        Rig r;
        line(r.editor, QPointF(20, 30), QPointF(60, 30));
        const CelPtr original = r.doc()->cel(r.doc()->currentFrameId(), r.doc()->currentLayerId());
        const int steps = r.editor.undoStack()->count();
        QVERIFY(r.sel.beginTransform()); // sem seleção: todo o desenho da camada
        r.sel.rotateBy(45);
        r.sel.cancelTransform();
        QVERIFY(!r.editor.renderer()->hasPreviewOverride());
        QVERIFY(r.sel.beginTransform());
        r.sel.scaleBy(2);
        r.stage.selectTool(QStringLiteral("pencil")); // trocar de ferramenta cancela
        QVERIFY(!r.sel.transforming());
        QVERIFY(r.sel.beginTransform());
        r.sel.nudge(5, 5);
        r.editor.nextFrame(); // trocar de quadro cancela
        QVERIFY(!r.sel.transforming());
        r.editor.previousFrame();
        QVERIFY(r.sel.beginTransform());
        r.sel.nudge(5, 5);
        r.editor.undo(); // o desenho muda por baixo: cancela
        QVERIFY(!r.sel.transforming());
        r.editor.redo();
        QCOMPARE(r.doc()->cel(r.doc()->currentFrameId(), r.doc()->currentLayerId()), original);
        QCOMPARE(r.editor.undoStack()->count(), steps);
        // identidade: confirmar não grava nada
        QVERIFY(r.sel.beginTransform());
        QVERIFY(!r.sel.confirmTransform());
        QCOMPARE(r.editor.undoStack()->count(), steps);
        // camada vazia, bloqueada e oculta: recusa
        const LayerId drawn = r.doc()->currentLayerId();
        r.editor.selectLayer(r.emptyLayer());
        QVERIFY(!r.sel.beginTransform());
        QCOMPARE(r.sel.status(), QStringLiteral("Nada desenhado nesta camada."));
        r.editor.selectLayer(drawn);
        r.editor.setLayerLocked(r.doc()->currentLayerId(), true);
        QVERIFY(!r.sel.beginTransform());
        r.stage.selectTool(QStringLiteral("transform")); // escolher a ferramenta também tenta começar; volta para "select"
        QCOMPARE(r.stage.tool(), QStringLiteral("select"));
        r.editor.setLayerLocked(r.doc()->currentLayerId(), false);
        r.editor.setLayerVisible(r.doc()->currentLayerId(), false);
        QVERIFY(!r.sel.beginTransform());
    }

    void wholeDrawingWithSimilarityStaysVector()
    {
        Rig r;
        line(r.editor, QPointF(40, 50), QPointF(80, 50), 6);
        line(r.editor, QPointF(60, 30), QPointF(60, 70), 4);
        const LayerId l = r.doc()->currentLayerId();
        const CelPtr before = r.doc()->cel(r.doc()->currentFrameId(), l);
        QVERIFY(r.sel.beginTransform());
        TransformState s = r.sel.transformState();
        s.scaleX = s.scaleY = 1.5;
        s.rotation = 30;
        s.flipH = true;
        r.sel.setTransformState(s);
        QCOMPARE(r.sel.transformLabel(), QStringLiteral("150% · 30°"));
        QVERIFY(r.sel.confirmTransform());
        const CelPtr after = r.doc()->cel(r.doc()->currentFrameId(), l);
        QCOMPARE(after->strokeCount(), before->strokeCount()); // os traços foram refeitos, sem pixels prontos
        for (const Stroke& st : after->strokes())
            QVERIFY(st.patch.isEmpty());
        QCOMPARE(after->strokes()[0].brush.width, before->strokes()[0].brush.width * 1.5f);
        // o pivô (centro) ficou no lugar
        const QPointF c = s.anchorOnCanvas();
        QVERIFY(QLineF(s.matrix().map(c), c).length() < 1e-6);
    }

    void partialSelectionOrFreeScaleUsesPixelsOnce()
    {
        Rig r;
        line(r.editor, QPointF(20, 50), QPointF(140, 50), 6);
        const LayerId l = r.doc()->currentLayerId();
        const CelPtr before = r.doc()->cel(r.doc()->currentFrameId(), l);
        // seleção parcial: pixels prontos (um traço a mais)
        r.stage.selectTool(QStringLiteral("select"));
        r.drag(QPointF(10, 30), QPointF(80, 70));
        QVERIFY(r.sel.beginTransform());
        r.sel.rotateBy(90);
        QVERIFY(r.sel.confirmTransform());
        const CelPtr after = r.doc()->cel(r.doc()->currentFrameId(), l);
        QCOMPARE(after->strokeCount(), before->strokeCount() + 1);
        QVERIFY(!after->strokes().last().patch.isEmpty());
        // escala livre do desenho inteiro também vai por pixels
        r.sel.clear();
        QVERIFY(r.sel.beginTransform());
        TransformState s = r.sel.transformState();
        s.scaleX = 0.5;
        r.sel.setTransformState(s);
        QVERIFY(r.sel.confirmTransform());
        QCOMPARE(r.doc()->cel(r.doc()->currentFrameId(), l)->strokeCount(), after->strokeCount() + 1);
    }

    void handlesDragFromTheCanvasCoordinates()
    {
        Rig r;
        line(r.editor, QPointF(40, 50), QPointF(100, 50), 10);
        r.stage.viewport()->setViewportSize(QSizeF(800, 600));
        QVERIFY(r.sel.beginTransform());
        const TransformState s0 = r.sel.transformState();
        const QPointF br = s0.quad()[2];
        // arrastar o canto (uniforme por padrão)
        r.sel.pointer(StageViewport::EditPress, br, 0);
        r.sel.pointer(StageViewport::EditDrag, br + QPointF(30, 30), 0);
        QVERIFY(r.sel.transformState().isUniform());
        QVERIFY(r.sel.transformState().scaleX > 1.2);
        // Esc no meio do arrasto (cancelamento do ponteiro) volta ao começo do arrasto
        r.sel.pointer(StageViewport::EditCancel, QPointF(), 0);
        QCOMPARE(r.sel.transformState(), s0);
        // Shift: escala livre
        r.sel.pointer(StageViewport::EditPress, br, Qt::ShiftModifier);
        r.sel.pointer(StageViewport::EditDrag, br + QPointF(30, 0), Qt::ShiftModifier);
        r.sel.pointer(StageViewport::EditRelease, br + QPointF(30, 0), Qt::ShiftModifier);
        QVERIFY(!r.sel.transformState().isUniform());
        // alinhar e espelhar
        r.sel.align(QStringLiteral("left"));
        QVERIFY(std::abs(r.sel.transformState().boundingRect().left()) < 1e-6);
        r.sel.align(QStringLiteral("center"));
        QVERIFY(QLineF(r.sel.transformState().boundingRect().center(), QPointF(80, 50)).length() < 1e-6);
        r.sel.flip(true);
        QVERIFY(r.sel.transformState().flipH);
        // encaixe (Ctrl liga temporariamente): soltar perto da borda de cima encaixa nela
        r.sel.resetTransform();
        const TransformState s1 = r.sel.transformState();
        const QPointF mid = s1.boundingRect().center() + QPointF(20, 0); // dentro da caixa, longe do pivô
        const double up = s1.boundingRect().top() - 1; // quase na borda
        r.sel.pointer(StageViewport::EditPress, mid, Qt::ControlModifier);
        r.sel.pointer(StageViewport::EditDrag, mid - QPointF(0, up), Qt::ControlModifier);
        r.sel.pointer(StageViewport::EditRelease, mid - QPointF(0, up), Qt::ControlModifier);
        QVERIFY2(std::abs(r.sel.transformState().boundingRect().top()) < 1e-6,
                 qPrintable(QString::number(r.sel.transformState().boundingRect().top())));
        r.sel.cancelTransform();
    }

    void moveIntoTheBackstageAndBack()
    {
        Rig r;
        line(r.editor, QPointF(10, 10), QPointF(30, 10), 6);
        const QRect area = r.area();
        QVERIFY(r.sel.beginTransform());
        r.sel.nudge(-30, -12); // para fora do Stage
        QVERIFY(r.sel.confirmTransform());
        QImage img = current(r.editor, area);
        QVERIFY(alphaAt(img, area, QPoint(-10, -2)) > 200); // está no Backstage
        QCOMPARE(alphaAt(img, area, QPoint(20, 10)), 0);
        QVERIFY(r.sel.beginTransform());
        r.sel.nudge(30, 12);
        QVERIFY(r.sel.confirmTransform());
        img = current(r.editor, area);
        QVERIFY(alphaAt(img, area, QPoint(20, 10)) > 200);
        // além do limite da área de trabalho: cortado, nunca fora dela
        r.stage.selectTool(QStringLiteral("select"));
        r.drag(QPointF(0, 0), QPointF(40, 20));
        QVERIFY(r.sel.beginTransform());
        r.sel.nudge(-5000, 0);
        QVERIFY(r.sel.confirmTransform());
        const CelPtr c = r.doc()->cel(r.doc()->currentFrameId(), r.doc()->currentLayerId());
        QVERIFY(!c->strokes().last().patch.isEmpty()); // por pixels (cortado), não vetorial
        QVERIFY(area.contains(c->strokes().last().patch.rect()));
        QVERIFY(area.contains(c->bounds())); // nada do desenho fica além da área de trabalho
    }

    void severalSelectedFramesShareOneUndoStep()
    {
        Rig r;
        const LayerId l = r.doc()->currentLayerId();
        for (int i = 0; i < 3; ++i) {
            r.editor.selectFrame(i);
            line(r.editor, QPointF(20 + 10 * i, 40), QPointF(50 + 10 * i, 40), 6);
        }
        r.editor.selectLayer(r.doc()->layerAt(1).id);
        r.editor.selectFrame(1);
        line(r.editor, QPointF(20, 80), QPointF(140, 80));
        r.editor.selectLayer(l);
        const QList<CelPtr> otherLayer = r.layerCels(r.doc()->layerAt(1).id);
        const QList<CelPtr> before = r.layerCels(l);
        r.timeline.selectRange(0, 2);
        r.sel.setAllSelectedFrames(true);
        QCOMPARE(r.sel.scopeFrameCount(), 3);
        r.editor.selectFrame(1);
        r.timeline.selectRange(0, 2);
        r.stage.selectTool(QStringLiteral("select"));
        r.drag(QPointF(0, 20), QPointF(100, 60));
        const int steps = r.editor.undoStack()->count();
        QVERIFY(r.sel.beginTransform());
        r.sel.nudge(0, 15);
        QVERIFY(r.sel.confirmTransform());
        QCOMPARE(r.editor.undoStack()->count(), steps + 1);
        const QList<CelPtr> after = r.layerCels(l);
        for (int i = 0; i < 3; ++i) {
            QVERIFY(after[i] != before[i]);
            const QImage img = cel(r.editor, r.doc()->frameAt(i).id(), l, r.area());
            QVERIFY(alphaAt(img, r.area(), QPoint(35 + 10 * i, 55)) > 200); // todos desceram 15
            QCOMPARE(alphaAt(img, r.area(), QPoint(35 + 10 * i, 40)), 0);
        }
        QCOMPARE(r.layerCels(r.doc()->layerAt(1).id), otherLayer); // a outra camada não muda
        r.editor.undo();
        QCOMPARE(r.layerCels(l), before);
        // escopo desligado: só o quadro atual
        r.sel.setAllSelectedFrames(false);
        QCOMPARE(r.sel.scopeFrameCount(), 1);
    }

    void sharedDrawingIsTransformedOnce()
    {
        Rig r;
        const LayerId l = r.doc()->currentLayerId();
        line(r.editor, QPointF(20, 40), QPointF(60, 40));
        // o mesmo desenho em dois quadros (duplicar compartilha o conteúdo)
        r.timeline.selectRange(0, 0);
        r.timeline.duplicateSelection();
        QCOMPARE(r.doc()->frameAt(0).cel(l), r.doc()->frameAt(1).cel(l));
        r.timeline.selectRange(0, 1);
        r.sel.setAllSelectedFrames(true);
        r.editor.selectFrame(0);
        r.timeline.selectRange(0, 1);
        QVERIFY(r.sel.beginTransform());
        r.sel.nudge(10, 0);
        QVERIFY(r.sel.confirmTransform());
        QVERIFY(r.doc()->frameAt(0).cel(l) != nullptr);
        QCOMPARE(r.doc()->frameAt(0).cel(l), r.doc()->frameAt(1).cel(l)); // continua compartilhado
    }

    // ------------------------------------------------------------------------------------------ filtros
    void filterInsideSelectionOnlyTouchesTheSelection()
    {
        Rig r;
        const LayerId l = r.doc()->currentLayerId();
        line(r.editor, QPointF(10, 50), QPointF(150, 50), 12, QColor(220, 40, 40));
        r.editor.selectLayer(r.doc()->layerAt(1).id);
        line(r.editor, QPointF(80, 10), QPointF(80, 90), 8);
        const CelPtr other = r.doc()->cel(r.doc()->currentFrameId(), r.doc()->currentLayerId());
        r.editor.selectLayer(l);
        const QRect area = r.area();
        const QImage before = current(r.editor, area);
        r.stage.selectTool(QStringLiteral("select"));
        r.sel.setMode(QStringLiteral("ellipse"));
        r.drag(QPointF(40, 30), QPointF(90, 70));
        QVERIFY(r.sel.beginFilter(QStringLiteral("gaussian")));
        QCOMPARE(r.sel.filterTarget(), QStringLiteral("selection"));
        QCOMPARE(r.sel.filterControls().size(), 1);
        auto* radius = qobject_cast<SliderControl*>(r.sel.filterControls()[0].value<QObject*>());
        QVERIFY(radius);
        radius->press(0.5); // o usuário arrasta o raio
        radius->release();
        r.sel.flushPreview();
        QVERIFY(r.editor.renderer()->hasPreviewOverride());
        QCOMPARE(current(r.editor, area), before); // pré-visualização não grava
        QVERIFY(r.sel.confirmFilter());
        QCOMPARE(r.editor.undoText(), QStringLiteral("Filtro: Desfoque gaussiano"));
        const QImage after = current(r.editor, area);
        int changed = 0;
        for (int y = 0; y < area.height(); ++y)
            for (int x = 0; x < area.width(); ++x) {
                const QPoint p = area.topLeft() + QPoint(x, y);
                if (r.sel.mask().coverageAt(p) == 0)
                    QCOMPARE(after.pixel(x, y), before.pixel(x, y));
                else
                    changed += after.pixel(x, y) != before.pixel(x, y);
            }
        QVERIFY(changed > 100);
        QCOMPARE(r.doc()->cel(r.doc()->currentFrameId(), r.doc()->layerAt(1).id), other);
        // filtros combinados: matiz depois do desfoque, e o ruído não cria tinta no transparente
        QVERIFY(r.sel.beginFilter(QStringLiteral("hsb")));
        LayerEffect hue = r.sel.draftEffect();
        hue.hue = 120;
        r.sel.setDraftEffect(hue);
        QVERIFY(r.sel.confirmFilter());
        QVERIFY(r.sel.beginFilter(QStringLiteral("noise")));
        QVERIFY(r.sel.confirmFilter());
        const QImage combined = current(r.editor, area);
        QCOMPARE(alphaAt(combined, area, QPoint(60, 35)), alphaAt(after, area, QPoint(60, 35))); // alfa preservado
        QCOMPARE(alphaAt(combined, area, QPoint(45, 32)), 0); // longe da linha: continua transparente
        const QColor mid = QColor::fromRgba(qUnpremultiply(combined.pixel(QPoint(65, 50) - area.topLeft())));
        QVERIFY2(mid.green() > mid.red(), qPrintable(mid.name())); // o vermelho virou verde
        // desfazer os três filtros volta exatamente ao original
        r.editor.undo();
        r.editor.undo();
        r.editor.undo();
        QCOMPARE(current(r.editor, area), before);
        r.editor.redo();
        QCOMPARE(current(r.editor, area), after);
    }

    void cancelFilterAndLensBudget()
    {
        Rig r;
        line(r.editor, QPointF(10, 50), QPointF(150, 50), 12);
        const int steps = r.editor.undoStack()->count();
        r.sel.selectAll();
        QVERIFY(r.sel.beginFilter(QStringLiteral("sharpen")));
        QCOMPARE(r.sel.filterControls().size(), 2);
        r.sel.flushPreview();
        r.sel.cancelFilter();
        QVERIFY(!r.editor.renderer()->hasPreviewOverride());
        QCOMPARE(r.editor.undoStack()->count(), steps);
        // lente: cabe no orçamento nesta área pequena
        QVERIFY(r.sel.beginFilter(QStringLiteral("lens")));
        QVERIFY(r.sel.filterAllowed());
        QVERIFY(r.sel.confirmFilter());
        // num quadro enorme com raio grande, a lente é recusada (sem pré-visualização nem gravação)
        QTemporaryDir dir;
        EditorController huge(canvas(4000, 3000), 1);
        StageController hugeStage(&huge, dir.filePath(QStringLiteral("i.ini")));
        SelectionController hugeSel(&huge, &hugeStage);
        line(huge, QPointF(10, 10), QPointF(3990, 2990), 12); // a tinta ocupa o quadro inteiro (na diagonal)
        QVERIFY(hugeSel.beginFilter(QStringLiteral("lens")));
        LayerEffect lens = hugeSel.draftEffect();
        lens.radius = 40;
        hugeSel.setDraftEffect(lens);
        QVERIFY(!hugeSel.filterAllowed());
        QVERIFY(!hugeSel.status().isEmpty());
        hugeSel.flushPreview();
        QVERIFY(!huge.renderer()->hasPreviewOverride());
        const int hugeSteps = huge.undoStack()->count();
        QVERIFY(!hugeSel.confirmFilter());
        QCOMPARE(huge.undoStack()->count(), hugeSteps);
        lens.radius = 4; // raio pequeno: cabe
        hugeSel.setDraftEffect(lens);
        QVERIFY(hugeSel.filterAllowed());
    }

    void layerEffectChainIsNonDestructiveUntilBaked()
    {
        Rig r;
        const LayerId l = r.doc()->currentLayerId();
        line(r.editor, QPointF(10, 50), QPointF(150, 50), 10, QColor(220, 40, 40));
        r.editor.selectFrame(1);
        line(r.editor, QPointF(80, 10), QPointF(80, 90), 10, QColor(220, 40, 40));
        r.editor.selectFrame(0);
        const QList<CelPtr> cels = r.layerCels(l);
        const QImage plain = r.editor.renderer()->composeFrame(r.doc()->frameAt(0).id());
        QVERIFY(!r.sel.hasSelection());
        QVERIFY(r.sel.beginFilter(QStringLiteral("hsb")));
        QCOMPARE(r.sel.filterTarget(), QStringLiteral("layer"));
        r.sel.setFilterTarget(QStringLiteral("selection")); // sem seleção: não muda
        QCOMPARE(r.sel.filterTarget(), QStringLiteral("layer"));
        r.sel.flushPreview();
        QCOMPARE(r.editor.renderer()->composeFrame(r.doc()->frameAt(0).id()), plain); // rascunho só na vista
        QVERIFY(r.sel.confirmFilter());
        QCOMPARE(r.editor.undoText(), QStringLiteral("Efeito: Matiz, saturação e brilho"));
        QCOMPARE(r.layerCels(l), cels); // o desenho não mudou
        QCOMPARE(r.sel.layerEffects().size(), 1);
        const QImage tinted = r.editor.renderer()->composeFrame(r.doc()->frameAt(0).id());
        QVERIFY(tinted != plain);
        // segundo efeito na cadeia
        QVERIFY(r.sel.beginFilter(QStringLiteral("gaussian")));
        QVERIFY(r.sel.confirmFilter());
        QCOMPARE(r.sel.layerEffects().size(), 2);
        // desligar os dois: volta ao original
        r.sel.setLayerEffectEnabled(0, false);
        r.sel.setLayerEffectEnabled(1, false);
        QCOMPARE(r.editor.renderer()->composeFrame(r.doc()->frameAt(0).id()), plain);
        r.sel.setLayerEffectEnabled(0, true);
        r.sel.removeLayerEffect(1);
        QCOMPARE(r.sel.layerEffects().size(), 1);
        QCOMPARE(r.editor.renderer()->composeFrame(r.doc()->frameAt(0).id()), tinted);
        // aplicar definitivamente: os desenhos de todos os quadros viram o resultado e a cadeia esvazia, num só passo
        const int steps = r.editor.undoStack()->count();
        const QImage tinted1 = r.editor.renderer()->composeFrame(r.doc()->frameAt(1).id());
        QVERIFY(r.sel.bakeLayerEffects());
        QCOMPARE(r.editor.undoStack()->count(), steps + 1);
        QVERIFY(r.sel.layerEffects().isEmpty());
        QVERIFY(r.layerCels(l)[0] != cels[0] && r.layerCels(l)[1] != cels[1]);
        QCOMPARE(r.editor.renderer()->composeFrame(r.doc()->frameAt(0).id()), tinted);
        QCOMPARE(r.editor.renderer()->composeFrame(r.doc()->frameAt(1).id()), tinted1);
        r.editor.undo();
        QCOMPARE(r.sel.layerEffects().size(), 1);
        QCOMPARE(r.layerCels(l), cels);
    }

    void masksAndMergeRefusal()
    {
        Rig r;
        r.editor.selectLayer(r.doc()->layerAt(0).id);
        line(r.editor, QPointF(10, 50), QPointF(80, 50), 14);
        r.editor.selectLayer(r.doc()->layerAt(1).id);
        line(r.editor, QPointF(50, 20), QPointF(50, 80), 10, QColor(30, 160, 30));
        const QImage plain = r.editor.renderer()->composeFrame(r.doc()->currentFrameId());
        QVERIFY(r.sel.canMask());
        r.sel.setLayerMask(QStringLiteral("clip"));
        QCOMPARE(r.sel.layerMask(), QStringLiteral("clip"));
        QCOMPARE(r.editor.undoText(), QStringLiteral("Máscara: Recorte"));
        const QImage clipped = r.editor.renderer()->composeFrame(r.doc()->currentFrameId());
        QVERIFY(clipped != plain);
        // o verde só aparece onde há desenho embaixo
        QCOMPARE(clipped.pixel(50, 25), plain.pixel(5, 5)); // só o papel
        QVERIFY(QColor(clipped.pixel(50, 50)).green() > 100);
        r.sel.setLayerMask(QStringLiteral("bogus"));
        QCOMPARE(r.sel.layerMask(), QStringLiteral("clip"));
        // combinar com máscara: recusado
        const int layers = r.doc()->layerCount();
        QVERIFY(!r.timeline.mergeLayerDown(r.doc()->currentLayerId()));
        QCOMPARE(r.doc()->layerCount(), layers);
        r.editor.undo();
        QCOMPARE(r.sel.layerMask(), QStringLiteral("none"));
        // a camada de baixo de todas não tem máscara
        r.editor.selectLayer(r.doc()->layerAt(0).id);
        QVERIFY(!r.sel.canMask());
        r.sel.setLayerMask(QStringLiteral("alpha"));
        QCOMPARE(r.sel.layerMask(), QStringLiteral("none"));
    }

    void effectsAndMasksSurviveSaving()
    {
        Rig r;
        line(r.editor, QPointF(10, 50), QPointF(80, 50), 14);
        r.editor.selectLayer(r.doc()->layerAt(1).id);
        line(r.editor, QPointF(50, 20), QPointF(50, 80), 10);
        QVERIFY(r.sel.beginFilter(QStringLiteral("noise")));
        LayerEffect n = r.sel.draftEffect();
        n.amount = 0.4f;
        n.monochrome = false;
        n.seed = 77;
        r.sel.setDraftEffect(n);
        QVERIFY(r.sel.confirmFilter());
        r.sel.setLayerMask(QStringLiteral("luminance"));
        const QString path = r.dir.filePath(QStringLiteral("efeitos.flippad"));
        QVERIFY(r.editor.saveProject(path));
        const QImage shown = r.editor.renderer()->composeFrame(r.doc()->currentFrameId());
        EditorController other(canvas(), 1);
        QVERIFY(other.openProject(path));
        const Layer& loaded = other.document()->layerAt(1);
        QCOMPARE(loaded.effects.size(), 1);
        QCOMPARE(loaded.effects[0], n);
        QCOMPARE(loaded.mask, LayerMask::Luminance);
        QCOMPARE(other.renderer()->composeFrame(other.document()->frameAt(0).id()), shown);
    }

    // Pintar numa camada com efeito: a vista refaz o efeito só em volta de cada amostra e mostra o mesmo que um cálculo
    // completo; e a região que a tela repinta inclui o alcance do efeito.
    void liveStrokeOnALayerWithEffectsShowsTheFullResult()
    {
        Rig r;
        line(r.editor, QPointF(20, 50), QPointF(140, 50), 10, QColor(200, 40, 40));
        QVERIFY(r.sel.beginFilter(QStringLiteral("gaussian")));
        LayerEffect blur = r.sel.draftEffect();
        blur.radius = 5;
        r.sel.setDraftEffect(blur);
        QVERIFY(r.sel.confirmFilter());
        const LayerId layer = r.doc()->currentLayerId();
        QCOMPARE(r.editor.renderer()->affectedRect(layer, QRect(10, 10, 4, 4)), QRect(10, 10, 4, 4).adjusted(-17, -17, 17, 17));
        FrameRenderer fresh(r.editor.engine()); // sem cache: calcula tudo do zero a cada vez
        const QRectF clip(r.area());
        const auto view = [&](FrameRenderer& renderer) {
            QImage img(r.area().size(), QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            QPainter p(&img);
            p.translate(-r.area().topLeft());
            renderer.paintStage(p, CompositeOptions{}, clip);
            return img;
        };
        view(*r.editor.renderer()); // o efeito da camada parada já está no cache
        r.editor.setBrushWidth(8);
        r.editor.engine()->beginStroke(sample(30, 80));
        int worst = 0;
        for (int k = 1; k <= 12; ++k) {
            r.editor.engine()->addSample(sample(30 + 9 * k, 80 - 4 * (k % 3)));
            const QImage a = view(*r.editor.renderer()), b = view(fresh);
            for (int y = 0; y < a.height(); ++y)
                for (int x = 0; x < a.width(); ++x) {
                    const QRgb p = a.pixel(x, y), q = b.pixel(x, y);
                    worst = std::max({worst, std::abs(qRed(p) - qRed(q)), std::abs(qGreen(p) - qGreen(q)), std::abs(qBlue(p) - qBlue(q))});
                }
        }
        r.editor.engine()->endStroke();
        QVERIFY2(worst <= 2, qPrintable(QString::number(worst)));
        QCOMPARE(view(*r.editor.renderer()), view(fresh));
    }

    // ------------------------------------------------------------------------------------------ sequência aleatória
    // Centenas de operações misturadas (seleções, transformações confirmadas/canceladas, filtros na seleção e na camada,
    // vários quadros, desfazer/refazer): as outras camadas NUNCA mudam e desfazer tudo volta exatamente ao começo.
    void randomEditingNeverTouchesOtherLayersAndUndoesCompletely()
    {
        Rig r;
        const LayerId edit = r.doc()->currentLayerId();
        for (int f = 0; f < 3; ++f) {
            r.editor.selectFrame(f);
            line(r.editor, QPointF(20 + 15 * f, 30), QPointF(120, 70 - 10 * f), 8, QColor::fromHsv(60 * f, 200, 200));
            line(r.editor, QPointF(-40, 10), QPointF(10, 40), 5); // um pedaço no Backstage
        }
        for (int i = 0; i < r.doc()->layerCount(); ++i) {
            const LayerId id = r.doc()->layerAt(i).id;
            if (id == edit)
                continue;
            r.editor.selectLayer(id);
            r.editor.selectFrame(1);
            line(r.editor, QPointF(10, 10 + 20 * i), QPointF(150, 10 + 20 * i), 4);
        }
        r.editor.selectLayer(edit);
        r.editor.selectFrame(0);
        const auto others = [&] {
            QList<CelPtr> cels;
            QList<Layer> layers;
            for (int i = 0; i < r.doc()->layerCount(); ++i) {
                const Layer& l = r.doc()->layerAt(i);
                if (l.id == edit)
                    continue;
                layers << l;
                cels << r.layerCels(l.id);
            }
            return std::make_pair(cels, layers);
        };
        const auto start = others();
        const QList<CelPtr> startEdit = r.layerCels(edit);
        const int startSteps = r.editor.undoStack()->index();
        QRandomGenerator rng(20261206);
        const auto rnd = [&](double a, double b) { return a + (b - a) * rng.generateDouble(); };
        const QStringList types = {"hsb", "gaussian", "noise", "sharpen", "lens"};
        r.stage.selectTool(QStringLiteral("select"));
        int confirmed = 0;
        for (int step = 0; step < 160; ++step) {
            const int op = rng.bounded(10);
            if (op <= 1) { // seleção
                r.stage.selectTool(QStringLiteral("select"));
                r.sel.setMode(QStringList{"rect", "ellipse", "lasso"}[rng.bounded(3)]);
                const QPointF a(rnd(-60, 150), rnd(-40, 100));
                r.drag(a, a + QPointF(rnd(5, 120), rnd(5, 80)), rng.bounded(3) == 0 ? int(Qt::AltModifier) : 0);
            } else if (op == 2) {
                const int k = rng.bounded(3);
                k == 0 ? r.sel.invert() : k == 1 ? r.sel.selectAll() : r.sel.clear();
            } else if (op <= 4) { // transformação
                r.sel.setAllSelectedFrames(rng.bounded(2));
                r.timeline.selectRange(0, rng.bounded(3));
                if (!r.sel.beginTransform())
                    continue;
                TransformState t = r.sel.transformState();
                t.translate += QPointF(rnd(-40, 40), rnd(-40, 40));
                t.rotation = rng.bounded(3) == 0 ? 0 : rnd(-180, 180);
                t.scaleX = rnd(0.4, 1.8);
                t.scaleY = rng.bounded(2) ? t.scaleX : rnd(0.4, 1.8);
                t.flipH = rng.bounded(4) == 0;
                r.sel.setTransformState(t);
                r.sel.flushPreview();
                if (rng.bounded(4) == 0)
                    r.sel.cancelTransform();
                else
                    confirmed += r.sel.confirmTransform();
            } else if (op <= 6) { // filtro
                if (!r.sel.beginFilter(types[rng.bounded(types.size())]))
                    continue;
                if (r.sel.hasSelection() && rng.bounded(3) == 0)
                    r.sel.setFilterTarget(QStringLiteral("layer"));
                r.sel.flushPreview();
                if (rng.bounded(4) == 0)
                    r.sel.cancelFilter();
                else
                    confirmed += r.sel.confirmFilter();
            } else if (op == 7 && !r.sel.layerEffects().isEmpty()) {
                const int k = rng.bounded(3);
                if (k == 0)
                    r.sel.setLayerEffectEnabled(0, rng.bounded(2));
                else if (k == 1)
                    r.sel.removeLayerEffect(0);
                else
                    r.sel.bakeLayerEffects();
            } else if (op == 8) {
                if (r.editor.undoStack()->index() > startSteps) // não desfaz a preparação (as outras camadas)
                    r.editor.undo();
            } else {
                r.editor.redo();
            }
            QVERIFY(!r.editor.renderer()->hasPreviewOverride() || r.sel.transforming() || r.sel.filtering());
            const auto now = others();
            QVERIFY2(now.first == start.first, qPrintable(QStringLiteral("outra camada mudou no passo %1").arg(step)));
            QVERIFY2(now.second == start.second, qPrintable(QStringLiteral("propriedades de outra camada mudaram no passo %1").arg(step)));
        }
        QVERIFY(confirmed > 20);
        r.sel.cancelTransform();
        r.sel.cancelFilter();
        while (r.editor.undoStack()->index() > startSteps)
            r.editor.undo();
        QCOMPARE(r.layerCels(edit), startEdit);
        QVERIFY(r.doc()->layerById(edit)->effects.isEmpty());
        QCOMPARE(others().first, start.first);
    }

    // ------------------------------------------------------------------------------------------ desenho grande
    void largeDrawingsStayResponsive()
    {
        QTemporaryDir dir;
        EditorController editor(canvas(1920, 1080), 2);
        StageController stage(&editor, dir.filePath(QStringLiteral("i.ini")));
        SelectionController sel(&editor, &stage);
        for (int i = 0; i < 40; ++i)
            line(editor, QPointF(50 + i * 45, 60), QPointF(100 + i * 40, 1000), 18, QColor::fromHsv(i * 9, 200, 200));
        const QRect area = editor.engine()->workspaceRect();
        sel.selectAll();
        QElapsedTimer t;
        t.start();
        QVERIFY(sel.beginTransform());
        const qint64 begin = t.restart();
        TransformState s = sel.transformState();
        s.rotation = 20;
        s.scaleX = 0.8;
        sel.setTransformState(s);
        sel.flushPreview();
        const qint64 preview = t.restart();
        QVERIFY(sel.confirmTransform());
        const qint64 confirm = t.restart();
        sel.clear();
        QVERIFY(sel.beginFilter(QStringLiteral("gaussian")));
        LayerEffect g = sel.draftEffect();
        g.radius = 20;
        sel.setDraftEffect(g);
        sel.flushPreview();
        const qint64 layerPreview = t.restart();
        editor.renderer()->composeFrame(editor.document()->currentFrameId());
        sel.cancelFilter();
        sel.selectAll();
        QVERIFY(sel.beginFilter(QStringLiteral("gaussian")));
        sel.setDraftEffect(g);
        sel.flushPreview();
        const qint64 selPreview = t.restart();
        QVERIFY(sel.confirmFilter());
        const qint64 selConfirm = t.restart();
        qInfo().noquote() << QStringLiteral("desenho grande (área %1x%2): soltar %3 ms, prévia transf. %4 ms, confirmar transf. %5 ms, "
                                            "prévia desfoque na camada %6 ms, prévia desfoque na seleção %7 ms, confirmar %8 ms (build de depuração)")
                                 .arg(area.width()).arg(area.height()).arg(begin).arg(preview).arg(confirm).arg(layerPreview)
                                 .arg(selPreview).arg(selConfirm);
        QVERIFY(preview < 5000 && confirm < 8000 && selConfirm < 8000); // limites folgados (sanitizadores, CI lento)
    }
};

QTEST_MAIN(TstSelection)
#include "tst_selection.moc"
