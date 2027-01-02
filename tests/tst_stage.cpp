// Núcleo do Stage/Backstage (sem QML, sem motor): vista (zoom/pan/conversões), limites da área de trabalho, timecode e
// o objeto de vista observável.
#include <cmath>

#include <QRandomGenerator>
#include <QSignalSpy>
#include <QtTest>

#include "stage/StageViewport.h"
#include "stage/Timecode.h"
#include "stage/WorkspaceLimits.h"

using namespace flippad;

namespace {

StageView makeView(QSize stage = QSize(960, 540), QSizeF viewport = QSizeF(800, 600), double expansion = 1.0)
{
    StageView v;
    v.setStageSize(stage);
    WorkspaceLimits limits;
    limits.expansion = expansion;
    v.setWorkspace(limits.workspaceFor(stage));
    v.setViewportSize(viewport);
    return v;
}

bool near(QPointF a, QPointF b, double eps = 1e-6)
{
    return std::abs(a.x() - b.x()) < eps && std::abs(a.y() - b.y()) < eps;
}

} // namespace

class TstStage : public QObject {
    Q_OBJECT
private slots:
    // ---------------------------------------------------------------- StageView
    void fitShowsTheWholeStageCenteredWithTheProjectsAspectRatio()
    {
        StageView v = makeView(QSize(960, 540), QSizeF(800, 600));
        v.fit();
        QVERIFY(v.autoFit());
        QCOMPARE(v.zoom(), 800.0 / 960.0); // limitado pela largura
        const QRectF frame = v.stageRectInViewport();
        QVERIFY(qFuzzyCompare(frame.width() / frame.height(), 960.0 / 540.0)); // proporção do projeto preservada
        QVERIFY(near(frame.center(), QPointF(400, 300)));                       // centralizado
        QVERIFY(frame.left() >= -1e-9 && frame.right() <= 800 + 1e-9);          // cabe
        v.setFitPadding(40);
        QVERIFY(v.stageRectInViewport().left() >= 40 - 1e-9); // com margem
    }

    void autoFitFollowsTheViewportUntilTheUserZoomsOrPans()
    {
        StageView v = makeView();
        v.fit();
        v.setViewportSize(QSizeF(400, 300));
        QVERIFY(v.autoFit());
        QCOMPARE(v.zoom(), 400.0 / 960.0);
        v.zoomAt(2.0, QPointF(100, 100));
        QVERIFY(!v.autoFit());
        const double z = v.zoom();
        v.setViewportSize(QSizeF(900, 700)); // vista manual: o zoom não muda sozinho
        QCOMPARE(v.zoom(), z);
        v.fit();
        QVERIFY(v.autoFit());
    }

    void zoomIsClampedAndActualSizeIsOnePixelPerPixel()
    {
        StageView v = makeView();
        v.setZoom(1000);
        QCOMPARE(v.zoom(), StageView::kMaxZoom);
        v.setZoom(0.0001);
        QCOMPARE(v.zoom(), StageView::kMinZoom);
        v.actualSize();
        QCOMPARE(v.zoom(), 1.0);
        QVERIFY(near(v.toViewport(v.toStage(QPointF(10, 20))), QPointF(10, 20)));
        const double before = v.zoom();
        v.zoomAt(std::nan(""), QPointF(1, 1)); // fator inválido é ignorado
        v.zoomAt(-2, QPointF(1, 1));
        QCOMPARE(v.zoom(), before);
    }

    void zoomAtKeepsTheStagePointUnderTheCursor()
    {
        QRandomGenerator rng(11);
        for (int i = 0; i < 300; ++i) {
            StageView v = makeView();
            v.setZoom(0.4 + rng.generateDouble() * 3);
            v.centerOn(QPointF(300 + rng.bounded(360), 200 + rng.bounded(140))); // longe das bordas da área de trabalho
            const QPointF cursor(rng.bounded(800), rng.bounded(600));
            const QPointF before = v.toStage(cursor);
            v.zoomAt(0.5 + rng.generateDouble() * 2, cursor);
            QVERIFY2(near(v.toStage(cursor), before, 1e-6), "o ponto sob o cursor se moveu durante o zoom");
        }
    }

    void panMovesTheContentWithThePointerAndNeverLosesTheWorkspace()
    {
        StageView v = makeView();
        v.setZoom(2.0);
        v.centerOn(QPointF(480, 270));
        const QPointF stagePoint = v.toStage(QPointF(100, 100));
        v.panBy(QPointF(50, -30)); // arrasta o conteúdo 50 px para a direita e 30 para cima
        QVERIFY(near(v.toViewport(stagePoint), QPointF(150, 70), 1e-6));
        v.panBy(QPointF(-1e9, -1e9)); // arrasto absurdo: o centro fica dentro da área de trabalho
        const QRectF ws(v.workspace()); // o centro pode chegar à borda da área de trabalho, mas nunca passar dela
        QVERIFY(v.center().x() <= ws.right() && v.center().y() <= ws.bottom());
        QVERIFY(v.center().x() >= ws.left() && v.center().y() >= ws.top());
        v.panBy(QPointF(1e9, 1e9));
        QVERIFY(v.center().x() >= ws.left() && v.center().y() >= ws.top());
        QVERIFY(v.center().x() <= ws.right() && v.center().y() <= ws.bottom());
    }

    void coordinatesRoundTripExactlyForAnyZoomAndPan()
    {
        QRandomGenerator rng(2026);
        for (int i = 0; i < 2000; ++i) {
            StageView v = makeView(QSize(200 + rng.bounded(3000), 100 + rng.bounded(2000)),
                                   QSizeF(200 + rng.bounded(2000), 200 + rng.bounded(1400)), rng.generateDouble() * 2);
            v.setZoom(StageView::kMinZoom + rng.generateDouble() * 8);
            v.centerOn(QPointF(rng.bounded(4000) - 1000, rng.bounded(3000) - 800));
            const QPointF p(rng.generateDouble() * 5000 - 1500, rng.generateDouble() * 4000 - 1000);
            QVERIFY(near(v.toStage(v.toViewport(p)), p, 1e-6));
            const QPointF q(rng.generateDouble() * 2000, rng.generateDouble() * 1400);
            QVERIFY(near(v.toViewport(v.toStage(q)), q, 1e-6));
            QVERIFY(near(v.stageToViewport().map(p), v.toViewport(p), 1e-6)); // a matriz do pintor concorda com a conversão
        }
    }

    void visibleStageRectCoversTheViewportAndBackstageIsOutsideTheStage()
    {
        StageView v = makeView(QSize(960, 540), QSizeF(800, 600), 1.0);
        v.setZoom(0.5);
        v.centerOn(QPointF(480, 270));
        const QRectF visible = v.visibleStageRect();
        QVERIFY(visible.width() > 960); // com zoom de 50% a vista mostra o Stage e bastante Backstage
        QVERIFY(visible.contains(QRectF(0, 0, 960, 540)));
        QVERIFY(v.workspace().contains(QRect(0, 0, 960, 540)));
        QVERIFY(v.workspace().left() < 0 && v.workspace().top() < 0);
    }

    void pinchZoomsAroundTheFingersAndPansWithTheirMovement()
    {
        StageView v = makeView();
        v.setZoom(1.0);
        v.centerOn(QPointF(480, 270));
        const QPointF prev(300, 200), now(320, 190);
        const QPointF anchor = v.toStage(prev);
        v.pinch(prev, now, 1.5);
        QCOMPARE(v.zoom(), 1.5);
        QVERIFY2(near(v.toViewport(anchor), now, 1e-6), "o ponto sob os dedos deve acompanhar o centroide");
        v.pinch(now, now, 0.0); // fator inválido é ignorado
        QCOMPARE(v.zoom(), 1.5);
    }

    // ---------------------------------------------------------------- WorkspaceLimits
    void expansionZeroMeansNoBackstageAndTheStageIsAlwaysInside()
    {
        WorkspaceLimits l;
        l.expansion = 0;
        QCOMPARE(l.workspaceFor(QSize(960, 540)), QRect(0, 0, 960, 540));
        for (double e : {0.0, 0.25, 0.5, 1.0, 2.0, 4.0, 99.0, -3.0, std::nan("")}) {
            l.expansion = e;
            const QRect ws = l.workspaceFor(QSize(960, 540));
            QVERIFY(ws.contains(QRect(0, 0, 960, 540)));
            QVERIFY(ws.width() <= WorkspaceLimits::kDefaultMaxSide || ws.width() == 960);
            QCOMPARE(-ws.left(), ws.right() + 1 - 960); // margens simétricas
        }
        l.expansion = 1.0;
        QCOMPARE(l.workspaceFor(QSize(960, 540)), QRect(-960, -540, 2880, 1620));
    }

    void hardCapsBoundTheMemoryOfTheWorkspace()
    {
        WorkspaceLimits l;
        l.expansion = 4.0;
        for (const QSize stage : {QSize(960, 540), QSize(1920, 1080), QSize(4096, 4096), QSize(16, 16)}) {
            const QRect ws = l.workspaceFor(stage);
            QVERIFY2(qint64(ws.width()) * ws.height() <= qMax<qint64>(l.maxPixels, qint64(stage.width()) * stage.height()),
                     qPrintable(QStringLiteral("%1x%2 estourou o teto de pixels").arg(stage.width()).arg(stage.height())));
            QVERIFY(ws.width() <= qMax(l.maxSide, stage.width()) && ws.height() <= qMax(l.maxSide, stage.height()));
            QVERIFY(ws.contains(QRect(QPoint(0, 0), stage)));
        }
        WorkspaceLimits tight;
        tight.expansion = 4.0;
        tight.maxPixels = 2'000'000;
        const QRect ws = tight.workspaceFor(QSize(960, 540));
        QVERIFY(qint64(ws.width()) * ws.height() <= 2'000'000);
        QVERIFY(ws.width() > 960); // ainda sobra algum Backstage
        tight.maxPixels = 100; // teto menor que o próprio Stage: Backstage some, o Stage permanece
        QCOMPARE(tight.workspaceFor(QSize(960, 540)), QRect(0, 0, 960, 540));
    }

    void clampMoveKeepsDrawingsInsideTheWorkspaceAndLetsOutsiderOnesComeBack()
    {
        const QRect ws(-960, -540, 2880, 1620);
        const QRect inside(100, 100, 200, 100);
        QCOMPARE(WorkspaceLimits::clampMove(inside, ws, QPoint(100000, 100000)), QPoint(ws.right() - inside.right(), ws.bottom() - inside.bottom()));
        QCOMPARE(WorkspaceLimits::clampMove(inside, ws, QPoint(-100000, -100000)), QPoint(ws.left() - inside.left(), ws.top() - inside.top()));
        QCOMPARE(WorkspaceLimits::clampMove(inside, ws, QPoint(30, -20)), QPoint(30, -20)); // movimento normal passa intacto
        const QRect outside(-1200, 100, 100, 100); // já passou da borda esquerda (limite reduzido depois)
        QCOMPARE(WorkspaceLimits::clampMove(outside, ws, QPoint(-50, 0)).x(), 0);    // não pode ir mais para fora
        QCOMPARE(WorkspaceLimits::clampMove(outside, ws, QPoint(400, 0)).x(), 400);  // pode voltar à vontade
        QRandomGenerator rng(5);
        for (int i = 0; i < 500; ++i) { // propriedade: nunca fica mais fora do que estava
            const QRect b(rng.bounded(1500) - 400, rng.bounded(800) - 300, 20 + rng.bounded(600), 20 + rng.bounded(400));
            const QPoint d(rng.bounded(6000) - 3000, rng.bounded(4000) - 2000);
            const QPoint c = WorkspaceLimits::clampMove(b, ws, d);
            const QRect moved = b.translated(c);
            QVERIFY(moved.left() >= qMin(ws.left(), b.left()) && moved.top() >= qMin(ws.top(), b.top()));
            QVERIFY(moved.right() <= qMax(ws.right(), b.right()) && moved.bottom() <= qMax(ws.bottom(), b.bottom()));
        }
    }

    // ---------------------------------------------------------------- Timecode
    void timecodeConvertsTicksUsingTheProjectFps()
    {
        QCOMPARE(timecodeFromTicks(0, 12).toString(), QStringLiteral("00:00:00:00"));
        QCOMPARE(timecodeFromTicks(11, 12).toString(), QStringLiteral("00:00:00:11"));
        QCOMPARE(timecodeFromTicks(12, 12).toString(), QStringLiteral("00:00:01:00"));
        QCOMPARE(timecodeFromTicks(12 * 60 + 5, 12).toString(), QStringLiteral("00:01:00:05"));
        QCOMPARE(timecodeFromTicks(12 * 3600 + 12 * 60 * 2 + 12 * 3 + 7, 12).toString(), QStringLiteral("01:02:03:07"));
        QCOMPARE(timecodeFromTicks(24LL * 3600 * 100, 24).toString(), QStringLiteral("100:00:00:00")); // horas passam de 2 dígitos
        QCOMPARE(timecodeFromTicks(59, 60).toString(), QStringLiteral("00:00:00:59"));
        QCOMPARE(timecodeFromTicks(-5, 12).toString(), QStringLiteral("00:00:00:00")); // nunca negativo
        QCOMPARE(timecodeFromTicks(30, 0).toString(), QStringLiteral("00:00:30:00"));  // fps inválido vira 1
        for (int fps : {1, 8, 12, 15, 24, 25, 30, 60}) { // propriedade: reconstitui os ticks
            for (const qint64 t : QList<qint64>{0, 1, fps - 1, fps, fps + 1, 61LL * fps, 3601LL * fps + 3}) {
                const Timecode tc = timecodeFromTicks(t, fps);
                QCOMPARE((qint64(tc.hours) * 3600 + tc.minutes * 60 + tc.seconds) * fps + tc.frames, t);
                QVERIFY(tc.frames >= 0 && tc.frames < fps);
            }
        }
    }

    void theTimeOfAFrameIsTheSumOfTheDurationsBeforeIt()
    {
        AnimationSettings s;
        s.framesPerSecond = 10;
        AnimationDocument doc(s, 4);
        Scene scene = doc.scene();
        scene.frames[0].setHoldCount(3);
        scene.frames[1].setHoldCount(1);
        scene.frames[2].setHoldCount(8);
        QString why;
        auto d = AnimationDocument::fromScene(s, scene, doc.currentLayerId(), 0, &why);
        QVERIFY2(d, qPrintable(why));
        QCOMPARE(ticksBefore(*d, 0), qint64(0));
        QCOMPARE(ticksBefore(*d, 1), qint64(3));
        QCOMPARE(ticksBefore(*d, 2), qint64(4));
        QCOMPARE(ticksBefore(*d, 3), qint64(12));
        QCOMPARE(timecodeOfFrame(*d, 3).toString(), QStringLiteral("00:00:01:02")); // 12 ticks a 10 fps = 1 s + 2
        QCOMPARE(ticksBefore(*d, 99), qint64(13)); // além do fim: soma tudo
        QCOMPARE(ticksBefore(*d, -4), qint64(0));
    }

    // ---------------------------------------------------------------- StageViewport
    void viewportEmitsChangesAndKeepsTheModeAndMoveCommitFlow()
    {
        StageViewport vp;
        QSignalSpy changed(&vp, &StageViewport::changed);
        vp.setStageSize(QSize(960, 540));
        vp.setViewportSize(QSizeF(800, 600));
        vp.fit();
        QVERIFY(vp.autoFit());
        const int percent = vp.zoomPercent();
        vp.zoomIn();
        QVERIFY(vp.zoomPercent() > percent && !vp.autoFit());
        vp.zoomOut();
        vp.zoomOut();
        QVERIFY(vp.zoomPercent() < percent);
        QVERIFY(changed.count() >= 5);
        vp.actualSize();
        QCOMPARE(vp.zoomPercent(), 100);

        QSignalSpy modeChanged(&vp, &StageViewport::modeChanged);
        QCOMPARE(vp.mode(), StageViewport::Draw);
        vp.setMode(StageViewport::Move);
        vp.setMode(StageViewport::Move); // repetir não notifica
        QCOMPARE(modeChanged.count(), 1);

        QSignalSpy committed(&vp, &StageViewport::moveCommitted);
        vp.setMovePreview(QPoint(5, -3));
        QVERIFY(vp.isMoving());
        QCOMPARE(vp.movePreview(), QPoint(5, -3));
        vp.commitMove();
        QVERIFY(!vp.isMoving());
        QCOMPARE(committed.count(), 1);
        QCOMPARE(committed.first().first().toPoint(), QPoint(5, -3));
        vp.setMovePreview(QPoint(9, 9));
        vp.cancelMove(); // cancelar não confirma nada
        QCOMPARE(committed.count(), 1);
        vp.setMovePreview(QPoint(0, 0));
        vp.commitMove(); // deslocamento nulo também não gera comando
        QCOMPARE(committed.count(), 1);
        vp.setMovePreview(QPoint(2, 2));
        vp.setMode(StageViewport::Pan); // trocar de modo no meio cancela a pré-visualização
        QVERIFY(!vp.isMoving());
        QCOMPARE(committed.count(), 1);
    }

    void zoomLimitsAreReportedForTheButtons()
    {
        StageViewport vp;
        vp.setViewportSize(QSizeF(800, 600));
        for (int i = 0; i < 60; ++i)
            vp.zoomIn();
        QVERIFY(!vp.canZoomIn() && vp.canZoomOut());
        QCOMPARE(vp.zoomPercent(), int(StageView::kMaxZoom * 100));
        for (int i = 0; i < 80; ++i)
            vp.zoomOut();
        QVERIFY(vp.canZoomIn() && !vp.canZoomOut());
        QCOMPARE(vp.zoomPercent(), int(StageView::kMinZoom * 100 + 0.5));
    }
};

QTEST_MAIN(TstStage)
#include "tst_stage.moc"
