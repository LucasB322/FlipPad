// Testes de ESTRESSE reproduzíveis (sementes fixas): operações aleatórias em lote conferindo, depois de CADA uma,
// que a timeline, o documento e o que está na tela continuam coerentes; que desfazer/refazer em lote devolve
// exatamente a estrutura; que o cache respeita o orçamento sem errar pixels; que salvar/reabrir projetos grandes
// preserva tudo; e que memória (documentos, conteúdos, histórico) é de fato liberada.
#include <QAbstractItemModelTester>
#include <QPointer>
#include <QTemporaryDir>
#include <QtTest>

#include "app/EditorController.h"
#include "persistence/ProjectSerializer.h"
#include "rendering/FrameRenderer.h"
#include "timeline/TimelineModel.h"

using namespace flippad;

namespace {

AnimationSettings canvas()
{
    AnimationSettings s;
    s.canvasWidth = 240;
    s.canvasHeight = 135;
    return s;
}

InputSample sample(double x, double y)
{
    InputSample s;
    s.position = QPointF(x, y);
    return s;
}

void drawLine(EditorController& c, QPointF a, QPointF b, int steps = 6)
{
    c.engine()->beginStroke(sample(a.x(), a.y()));
    for (int i = 1; i <= steps; ++i) {
        const double t = double(i) / steps;
        c.engine()->addSample(sample(a.x() + (b.x() - a.x()) * t, a.y() + (b.y() - a.y()) * t));
    }
    c.engine()->endStroke();
}

struct Rig {
    QTemporaryDir dir;
    EditorController c;
    explicit Rig(int frames = 3)
        : c(canvas(), frames)
    {
        c.setProjectsFolder(dir.path());
    }
    AnimationDocument* doc() { return c.document(); }
};

// O que precisa continuar verdadeiro depois de QUALQUER operação.
bool consistent(EditorController& c, QString* why)
{
    AnimationDocument* d = c.document();
    const auto fail = [&](const QString& text) {
        *why = text;
        return false;
    };
    TimelineModel* tl = c.timeline();
    if (tl->rowCount() != d->frameCount())
        return fail(QStringLiteral("a timeline tem %1 linhas e o documento %2 quadros").arg(tl->rowCount()).arg(d->frameCount()));
    for (int i = 0; i < d->frameCount(); ++i) {
        if (tl->data(tl->index(i), TimelineModel::FrameIdRole).toULongLong() != d->frameAt(i).id())
            return fail(QStringLiteral("a linha %1 da timeline não é o quadro %1 do documento").arg(i));
    }
    QString sceneWhy;
    if (!validateScene(d->scene(), &sceneWhy))
        return fail(QStringLiteral("cena inválida: %1").arg(sceneWhy));
    if (d->currentIndex() < 0 || d->currentIndex() >= d->frameCount())
        return fail(QStringLiteral("quadro atual %1 fora da faixa").arg(d->currentIndex()));
    if (d->currentFrameId() != d->frameAt(d->currentIndex()).id())
        return fail(QStringLiteral("o id do quadro atual não bate com o índice"));
    bool layerFound = false;
    for (int i = 0; i < d->layerCount(); ++i)
        layerFound = layerFound || d->layerAt(i).id == d->currentLayerId();
    if (!layerFound)
        return fail(QStringLiteral("a camada atual não existe mais"));
    if (c.layerCount() != d->layerCount())
        return fail(QStringLiteral("contagem de camadas diferente"));
    return true;
}

// A "estrutura" do projeto: camadas (com propriedades), quadros e o conteúdo (por identidade) de cada célula.
struct Structure {
    QStringList layers;
    QList<quint64> frames;
    QList<QList<const CelContent*>> cels;
    bool operator==(const Structure& o) const { return layers == o.layers && frames == o.frames && cels == o.cels; }
};

Structure structureOf(AnimationDocument* d)
{
    Structure s;
    for (int l = 0; l < d->layerCount(); ++l) {
        const Layer& ly = d->layerAt(l);
        s.layers << QStringLiteral("%1|%2|%3|%4|%5").arg(ly.id).arg(ly.name).arg(ly.visible).arg(ly.locked).arg(ly.opacity, 0, 'f', 4);
    }
    for (int f = 0; f < d->frameCount(); ++f) {
        s.frames << d->frameAt(f).id();
        QList<const CelContent*> row;
        for (int l = 0; l < d->layerCount(); ++l)
            row << d->frameAt(f).cel(d->layerAt(l).id).get();
        s.cels << row;
    }
    return s;
}

CelPtr barContent(AnimationDocument* d, double x, int strokes = 1, float width = 6.f)
{
    QList<Stroke> list;
    for (int i = 0; i < strokes; ++i) {
        Stroke s;
        s.id = d->allocateStrokeId();
        s.brush.width = width;
        const QColor hsv = QColor::fromHsv((i * 47) % 360, 200, 220);
        s.brush.color = QColor::fromRgb(hsv.red(), hsv.green(), hsv.blue()); // 8 bits RGB, como o motor normaliza
        s.points = {StrokePoint{float(x + i * 3), 20.f, 0.5f}, StrokePoint{float(x + i * 3), 110.f, 0.5f}};
        list.append(s);
    }
    return CelContent::create(d->allocateContentId(), std::move(list));
}

} // namespace

class TstStress : public QObject {
    Q_OBJECT
private slots:
    void randomEditingKeepsEverythingConsistentAndUndoRedoIsExact()
    {
        Rig r(100); // 100 quadros: o modelo da timeline é verificado pelo QAbstractItemModelTester a cada sinal
        QAbstractItemModelTester tester(r.c.timeline(), QAbstractItemModelTester::FailureReportingMode::QtTest);
        const Structure initial = structureOf(r.doc());
        QRandomGenerator rng(77);
        QString why;
        int ops = 0;
        while (ops < 900 && r.c.undoStack()->count() < 430) { // abaixo do limite do histórico (500)
            const int n = r.doc()->frameCount();
            const int pick = int(rng.bounded(100u));
            if (pick < 12) {
                r.c.addFrame();
            } else if (pick < 20) {
                r.c.duplicateFrame();
            } else if (pick < 27 && n > 4) {
                r.c.deleteFrame();
            } else if (pick < 35 && n > 2) {
                r.c.moveFrame(int(rng.bounded(quint32(n))), int(rng.bounded(quint32(n))));
            } else if (pick < 39 && r.c.layerCount() < 10) {
                r.c.addLayer();
            } else if (pick < 43 && r.c.layerCount() > 2) {
                r.c.deleteLayer(r.doc()->layerAt(int(rng.bounded(quint32(r.c.layerCount())))).id);
            } else if (pick < 47) {
                r.c.moveLayerBy(r.doc()->layerAt(int(rng.bounded(quint32(r.c.layerCount())))).id, rng.bounded(2u) ? 1 : -1);
            } else if (pick < 50) {
                const LayerId id = r.doc()->layerAt(int(rng.bounded(quint32(r.c.layerCount())))).id;
                r.c.setLayerVisible(id, rng.bounded(2u));
            } else if (pick < 52) {
                r.c.setLayerOpacity(r.doc()->layerAt(int(rng.bounded(quint32(r.c.layerCount())))).id, 0.1 + 0.9 * rng.generateDouble());
            } else if (pick < 55) {
                r.c.clearCel();
            } else if (pick < 76) {
                drawLine(r.c, {double(rng.bounded(240u)), double(rng.bounded(135u))}, {double(rng.bounded(240u)), double(rng.bounded(135u))});
            } else if (pick < 82) {
                r.c.undo();
            } else if (pick < 86) {
                r.c.redo();
            } else if (pick < 94) {
                r.c.selectFrame(int(rng.bounded(quint32(n))));
            } else {
                r.c.selectLayer(r.doc()->layerAt(int(rng.bounded(quint32(r.c.layerCount())))).id);
            }
            ++ops;
            QVERIFY2(consistent(r.c, &why), qPrintable(QStringLiteral("depois da operação %1: %2").arg(ops).arg(why)));
        }
        QVERIFY(ops > 300);
        const int pushed = r.c.undoStack()->count();
        const Structure finalState = structureOf(r.doc());

        while (r.c.canUndo()) { // desfazer TUDO, conferindo a cada passo
            r.c.undo();
            QVERIFY2(consistent(r.c, &why), qPrintable(QStringLiteral("desfazendo: %1").arg(why)));
        }
        QVERIFY2(structureOf(r.doc()) == initial, "desfazer tudo não devolveu a estrutura inicial");
        while (r.c.canRedo()) {
            r.c.redo();
            QVERIFY2(consistent(r.c, &why), qPrintable(QStringLiteral("refazendo: %1").arg(why)));
        }
        QVERIFY2(structureOf(r.doc()) == finalState, "refazer tudo não devolveu o estado final (mesmos conteúdos)");
        qInfo() << "operações:" << ops << "| passos no histórico:" << pushed << "| quadros ao final:" << r.doc()->frameCount()
                << "| camadas:" << r.c.layerCount();
    }

    void rapidFrameSwitchingAlwaysShowsTheSelectedFramesContent()
    {
        Rig r(300);
        AnimationDocument* d = r.doc();
        const CelPtr scenery = barContent(d, 5, 3, 10.f);
        for (int f = 0; f < d->frameCount(); ++f) {
            d->setCel(d->frameAt(f).id(), d->layerAt(1).id, scenery);                                // compartilhado por todos
            d->setCel(d->frameAt(f).id(), d->layerAt(2).id, barContent(d, 20 + (f * 7) % 200, 1, 6)); // único por quadro
        }
        DrawingEngine fresh(d); // referência: cache próprio e vazio, sem pré-carga
        FrameRenderer reference(&fresh);
        QRandomGenerator rng(13);
        for (int i = 0; i < 900; ++i) {
            const int idx = int(rng.bounded(300u));
            r.c.selectFrame(idx);
            QCOMPARE(d->currentIndex(), idx);
            QCOMPARE(d->currentFrameId(), d->frameAt(idx).id());
            if (i % 3 == 0) {
                const QImage shown = r.c.renderer()->composeFrame(d->currentFrameId());
                QVERIFY2(shown == reference.composeFrame(d->currentFrameId()), qPrintable(QStringLiteral("quadro %1 exibido diferente do esperado").arg(idx)));
                QVERIFY(qAlpha(shown.pixel(20 + (idx * 7) % 200, 60)) > 0); // a barra DESTE quadro está lá
            }
            if (i % 60 == 0)
                QCoreApplication::processEvents(); // pré-carga e sinais trabalham no meio da navegação
        }
    }

    void playPauseCyclesLeaveThePlaybackConsistent()
    {
        Rig r(30);
        r.c.setFps(60);
        QRandomGenerator rng(9);
        for (int i = 0; i < 120; ++i) {
            r.c.play();
            QVERIFY(r.c.isPlaying());
            QTest::qWait(int(rng.bounded(12u)));
            if (i % 5 == 0)
                r.c.selectFrame(int(rng.bounded(30u))); // navegar interrompe a reprodução
            r.c.pause();
            QVERIFY(!r.c.isPlaying());
            const int at = r.doc()->currentIndex();
            QVERIFY(at >= 0 && at < 30);
            QTest::qWait(4);
            QCOMPARE(r.doc()->currentIndex(), at); // pausado de verdade: nada continua avançando em segundo plano
        }
        for (int i = 0; i < 201; ++i)
            r.c.togglePlayback();
        QVERIFY(r.c.isPlaying());
        r.c.pause();
        QString why;
        QVERIFY2(consistent(r.c, &why), qPrintable(why));
    }

    void fastContinuousDrawingKeepsDataIntact()
    {
        Rig r(12);
        r.c.addLayer();
        QRandomGenerator rng(31);
        for (int i = 0; i < 1500; ++i) {
            r.c.selectFrame(int(rng.bounded(12u)));
            r.c.selectLayer(r.doc()->layerAt(1 + int(rng.bounded(4u))).id);
            r.c.engine()->setWidth(float(2 + rng.bounded(14u)));
            drawLine(r.c, {double(rng.bounded(240u)), double(rng.bounded(135u))}, {double(rng.bounded(240u)), double(rng.bounded(135u))},
                     3 + int(rng.bounded(6u)));
            if (i % 11 == 10)
                r.c.undo();
            if (i % 17 == 16)
                r.c.redo();
            if (i % 250 == 249)
                QCoreApplication::processEvents();
        }
        QString why;
        QVERIFY2(consistent(r.c, &why), qPrintable(why));
        DrawingEngine fresh(r.doc());
        FrameRenderer reference(&fresh);
        for (int f = 0; f < r.doc()->frameCount(); ++f) {
            const FrameId id = r.doc()->frameAt(f).id();
            QVERIFY2(r.c.renderer()->composeFrame(id) == reference.composeFrame(id), qPrintable(QStringLiteral("quadro %1").arg(f)));
        }
    }

    void layerCreateDeleteCyclesStayConsistent()
    {
        Rig r(10);
        QRandomGenerator rng(21);
        QString why;
        for (int cycle = 0; cycle < 50; ++cycle) {
            r.c.addLayer();
            for (int f = 0; f < 4; ++f) {
                r.c.selectFrame(f * 2);
                drawLine(r.c, {double(rng.bounded(240u)), 20}, {double(rng.bounded(240u)), 110});
            }
            if (r.c.layerCount() > 3)
                r.c.deleteLayer(r.doc()->layerAt(int(rng.bounded(quint32(r.c.layerCount())))).id);
            r.c.moveLayerBy(r.doc()->layerAt(int(rng.bounded(quint32(r.c.layerCount())))).id, rng.bounded(2u) ? 1 : -1);
            if (cycle % 5 == 0) {
                r.c.undo();
                r.c.undo();
                r.c.redo();
            }
            QVERIFY2(consistent(r.c, &why), qPrintable(QStringLiteral("ciclo %1: %2").arg(cycle).arg(why)));
        }
    }

    void largeProjectRoundTripsThroughTheFileInBothWays()
    {
        Rig r(150);
        AnimationDocument* d = r.doc();
        QRandomGenerator rng(4);
        for (int f = 0; f < d->frameCount(); ++f) {
            for (int l = 0; l < d->layerCount(); ++l) {
                if (l == 0 || (f % 10 != 0 && f > 0 && l == 1)) {
                    d->setCel(d->frameAt(f).id(), d->layerAt(l).id, d->frameAt(f > 0 ? f - 1 : 0).cel(d->layerAt(l).id)); // compartilhado
                    if (f == 0 || !d->frameAt(f).cel(d->layerAt(l).id))
                        d->setCel(d->frameAt(f).id(), d->layerAt(l).id, barContent(d, 10 + double(rng.bounded(200u)), 4));
                } else {
                    d->setCel(d->frameAt(f).id(), d->layerAt(l).id, barContent(d, 10 + double(rng.bounded(200u)), 1 + int(rng.bounded(5u))));
                }
            }
        }
        const QString path = r.dir.filePath(QStringLiteral("grande.flippad.json"));
        QVERIFY2(r.c.saveProject(path), qPrintable(r.c.lastError()));
        const LoadResult back = ProjectSerializer::load(path);
        QVERIFY2(back.ok(), qPrintable(back.error));
        QCOMPARE(back.document->frameCount(), d->frameCount());
        QCOMPARE(back.document->layerCount(), d->layerCount());
        for (int f = 0; f < d->frameCount(); ++f) {
            for (int l = 0; l < d->layerCount(); ++l) {
                const CelPtr a = d->frameAt(f).cel(d->layerAt(l).id);
                const CelPtr b = back.document->frameAt(f).cel(back.document->layerAt(l).id);
                QCOMPARE(bool(a), bool(b));
                if (a)
                    QVERIFY2(a->strokes() == b->strokes(), qPrintable(QStringLiteral("quadro %1 camada %2").arg(f).arg(l)));
            }
        }
        // o compartilhamento de conteúdo é restaurado (o arquivo grava cada conteúdo uma só vez)
        QCOMPARE(back.document->frameAt(1).cel(back.document->layerAt(0).id).get(), back.document->frameAt(0).cel(back.document->layerAt(0).id).get());

        // e pelo caminho em segundo plano, com o resultado idêntico na tela
        Rig other(3);
        QSignalSpy done(&other.c, &EditorController::ioFinished);
        other.c.openProjectAsync(path);
        QVERIFY(done.wait(60000));
        QVERIFY2(done.first().at(0).toBool(), qPrintable(done.first().at(2).toString()));
        QCOMPARE(other.c.frameCount(), 150);
        for (int f : {0, 1, 37, 99, 149})
            QVERIFY(other.c.renderer()->composeFrame(other.doc()->frameAt(f).id()) == r.c.renderer()->composeFrame(d->frameAt(f).id()));
    }

    void cacheBudgetIsRespectedAndRastersStayCorrectUnderRandomAccess()
    {
        Rig r(120);
        AnimationDocument* d = r.doc();
        for (int f = 0; f < d->frameCount(); ++f)
            for (int l = 1; l < 4; ++l)
                d->setCel(d->frameAt(f).id(), d->layerAt(l).id, barContent(d, 5 + (f * 5 + l * 40) % 220, 6, 12.f));
        DrawingEngine fresh(d);
        FrameRenderer reference(&fresh);
        const qint64 budget = 300'000; // cabem poucos rasters
        r.c.engine()->cache().setBudgetBytes(budget);
        QRandomGenerator rng(8);
        for (int i = 0; i < 700; ++i) {
            const FrameId id = d->frameAt(int(rng.bounded(120u))).id();
            const QImage image = r.c.renderer()->composeFrame(id);
            QVERIFY(r.c.engine()->cache().bytesUsed() <= budget);
            if (i % 6 == 0)
                QVERIFY(image == reference.composeFrame(id));
            if (i % 100 == 99)
                QCoreApplication::processEvents();
        }
        QVERIFY(r.c.engine()->cache().renderCount() > 120); // houve muito descarte e refação...
    }

    void closedProjectsAndOldHistoryAreReallyReleased()
    {
        { // (a) abrir outro projeto libera o documento, os conteúdos e os caches do anterior
            Rig r(3);
            drawLine(r.c, {20, 50}, {200, 50});
            QPointer<AnimationDocument> doc = r.doc();
            std::weak_ptr<const CelContent> content = r.doc()->cel(r.doc()->frameAt(0).id(), r.doc()->currentLayerId());
            QVERIFY(!content.expired());
            r.c.renderer()->composeFrame(r.doc()->frameAt(0).id()); // enche caches e miniaturas
            r.c.renderer()->frameThumbnail(r.doc()->frameAt(0).id(), 112);
            r.c.newProject();
            QTest::qWait(50); // deleteLater da sessão antiga
            QVERIFY(doc.isNull());
            QVERIFY2(content.expired(), "o conteúdo do projeto fechado continua vivo (vazamento)");
        }
        { // (b) o limite do histórico solta as versões antigas de uma célula
            Rig r(1);
            std::weak_ptr<const CelContent> first;
            for (int i = 0; i < 700; ++i) {
                drawLine(r.c, {20, 20.0 + (i % 90)}, {200, 20.0 + (i % 90)}, 3);
                if (i == 0)
                    first = r.c.document()->cel(r.c.document()->frameAt(0).id(), r.c.document()->currentLayerId());
            }
            QVERIFY(r.c.undoStack()->count() <= 500);
            QVERIFY2(first.expired(), "a 1ª versão da célula ficou presa na memória depois de sair do histórico");
        }
        { // (c) apagar o quadro e limpar o histórico libera o conteúdo
            Rig r(3);
            r.c.selectFrame(1);
            drawLine(r.c, {20, 50}, {200, 50});
            std::weak_ptr<const CelContent> content = r.doc()->cel(r.doc()->frameAt(1).id(), r.doc()->currentLayerId());
            r.c.deleteFrame();
            QVERIFY(!content.expired()); // o histórico ainda guarda (dá para desfazer)
            r.c.undoStack()->clear();
            QVERIFY(content.expired());
        }
    }
};

QTEST_MAIN(TstStress)
#include "tst_stress.moc"
