#include <memory>
#include <QtTest>

#include "animation/PlaybackController.h"

using namespace flippad;

namespace {

constexpr qint64 ms = 1'000'000; // ns

class FakeClock : public IClock {
public:
    qint64 now = 0;
    qint64 nowNs() const override { return now; }
};

AnimationSettings settings(int fps)
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 100;
    s.framesPerSecond = fps;
    return s;
}

struct Rig {
    std::shared_ptr<FakeClock> clock = std::make_shared<FakeClock>();
    AnimationDocument doc;
    PlaybackController playback;
    explicit Rig(int fps = 10, int frames = 4)
        : doc(settings(fps), frames)
        , playback(&doc, clock)
    {
    }
    void at(qint64 timeMs)
    {
        clock->now = timeMs * ms;
        playback.advanceTo(clock->now);
    }
};

} // namespace

class TstPlayback : public QObject {
    Q_OBJECT
private slots:
    void framesFollowTheClockNotTheNumberOfTicks()
    {
        Rig r; // 10 fps => 100 ms por quadro, 4 quadros
        r.playback.play();
        QCOMPARE(r.doc.currentIndex(), 0);
        r.at(99);
        QCOMPARE(r.doc.currentIndex(), 0);
        r.at(100);
        QCOMPARE(r.doc.currentIndex(), 1);
        r.at(250);
        QCOMPARE(r.doc.currentIndex(), 2);
        r.at(399);
        QCOMPARE(r.doc.currentIndex(), 3);
        r.at(400); // loop
        QCOMPARE(r.doc.currentIndex(), 0);
        r.at(1000); // tick 10 => 10 % 4 = 2
        QCOMPARE(r.doc.currentIndex(), 2);
        r.playback.pause();
    }

    void startsFromTheCurrentFrame()
    {
        Rig r;
        r.doc.setCurrentIndex(2);
        r.clock->now = 5000 * ms;
        r.playback.play();
        QCOMPARE(r.doc.currentIndex(), 2);
        r.at(5100);
        QCOMPARE(r.doc.currentIndex(), 3);
        r.at(5200);
        QCOMPARE(r.doc.currentIndex(), 0);
        r.playback.pause();
    }

    void lateTicksSkipFramesInsteadOfAccumulatingDelay()
    {
        Rig r;
        r.playback.play();
        r.at(550); // a interface travou: o disparo chegou 4 quadros atrasado
        QCOMPARE(r.doc.currentIndex(), 1); // tick 5 -> 5 % 4
        QCOMPARE(r.playback.skippedTicks(), quint64(4));
        r.at(600); // o ritmo continua alinhado ao relógio, sem "atraso acumulado"
        QCOMPARE(r.doc.currentIndex(), 2);
        QCOMPARE(r.playback.skippedTicks(), quint64(4));
        r.playback.pause();
    }

    void pauseKeepsTheCurrentFrameAndIgnoresLaterTicks()
    {
        Rig r;
        QSignalSpy playing(&r.playback, &PlaybackController::playingChanged);
        r.playback.play();
        r.at(250);
        QCOMPARE(r.doc.currentIndex(), 2);
        r.playback.pause();
        QVERIFY(!r.playback.isPlaying());
        r.at(900);
        QCOMPARE(r.doc.currentIndex(), 2);
        QCOMPARE(playing.count(), 2);
        r.playback.pause(); // idempotente
        QCOMPARE(playing.count(), 2);
    }

    void toggleAndRewind()
    {
        Rig r;
        r.doc.setCurrentIndex(3);
        r.playback.rewind(); // parado: só volta ao início
        QCOMPARE(r.doc.currentIndex(), 0);
        QVERIFY(!r.playback.isPlaying());

        r.playback.toggle();
        QVERIFY(r.playback.isPlaying());
        r.at(250);
        QCOMPARE(r.doc.currentIndex(), 2);
        r.playback.rewind(); // tocando: recomeça do início e continua
        QVERIFY(r.playback.isPlaying());
        QCOMPARE(r.doc.currentIndex(), 0);
        r.at(349);
        QCOMPARE(r.doc.currentIndex(), 0);
        r.at(350);
        QCOMPARE(r.doc.currentIndex(), 1);
        r.playback.toggle();
        QVERIFY(!r.playback.isPlaying());
    }

    void changingFpsWhilePlayingKeepsThePositionAndChangesTheSpeed()
    {
        Rig r; // 10 fps
        r.playback.play();
        r.at(250);
        QCOMPARE(r.doc.currentIndex(), 2);
        r.doc.setFramesPerSecond(20); // 50 ms por quadro a partir de agora
        QCOMPARE(r.doc.currentIndex(), 2);
        r.at(299);
        QCOMPARE(r.doc.currentIndex(), 2);
        r.at(300);
        QCOMPARE(r.doc.currentIndex(), 3);
        r.at(350);
        QCOMPARE(r.doc.currentIndex(), 0);
        r.playback.pause();
    }

    void withoutLoopItStopsOnTheLastFrame()
    {
        Rig r;
        r.playback.setLoop(false);
        QSignalSpy playing(&r.playback, &PlaybackController::playingChanged);
        r.playback.play();
        r.at(300);
        QCOMPARE(r.doc.currentIndex(), 3);
        QVERIFY(r.playback.isPlaying());
        r.at(400);
        QCOMPARE(r.doc.currentIndex(), 3);
        QVERIFY(!r.playback.isPlaying());
        QCOMPARE(playing.count(), 2);
    }

    void withoutLoopPlayingFromTheEndRestarts()
    {
        Rig r;
        r.playback.setLoop(false);
        r.doc.setCurrentIndex(3);
        r.playback.play();
        QCOMPARE(r.doc.currentIndex(), 0);
        r.playback.pause();
    }

    void frameDurationsAreRespected()
    {
        Rig r(10, 3); // A B C
        AnimationFrame slow(r.doc.allocateFrameId());
        slow.setHoldCount(3);
        r.doc.insertFrame(1, slow); // A S(3 ticks) B C => total 6 ticks
        QCOMPARE(r.doc.totalHoldCount(), 6);
        r.doc.setCurrentIndex(0);
        r.playback.play();
        r.at(50);
        QCOMPARE(r.doc.currentIndex(), 0);
        r.at(100);
        QCOMPARE(r.doc.currentIndex(), 1);
        r.at(399);
        QCOMPARE(r.doc.currentIndex(), 1); // fica 3 ticks
        r.at(400);
        QCOMPARE(r.doc.currentIndex(), 2);
        r.at(500);
        QCOMPARE(r.doc.currentIndex(), 3);
        r.at(600);
        QCOMPARE(r.doc.currentIndex(), 0); // fechou o ciclo de 6 ticks
        r.playback.pause();
    }

    void structuralChangesPausePlayback()
    {
        Rig r;
        r.playback.play();
        r.doc.insertFrame(0, AnimationFrame(r.doc.allocateFrameId()));
        QVERIFY(!r.playback.isPlaying());
    }

    void singleFrameDocumentPlaysWithoutProblems()
    {
        Rig r(10, 1);
        r.playback.play();
        r.at(5000);
        QCOMPARE(r.doc.currentIndex(), 0);
        QVERIFY(r.playback.isPlaying());
        r.playback.pause();
    }

    // Relógio real: confere que o ritmo geral fica correto mesmo com o laço de eventos
    // do Qt (timer preciso). Os limites são generosos para não depender da máquina.
    void realClockKeepsTheRhythm()
    {
        AnimationDocument doc(settings(24), 4);
        PlaybackController playback(&doc);
        QSignalSpy changes(&doc, &AnimationDocument::currentFrameChanged);
        playback.play();
        QTest::qWait(1000);
        playback.pause();
        qInfo() << "mudanças de quadro em 1 s a 24 fps:" << changes.count() << "| quadros pulados:" << playback.skippedTicks();
        QVERIFY2(changes.count() >= 20 && changes.count() <= 28, qPrintable(QString::number(changes.count())));
        QVERIFY(playback.skippedTicks() <= 3);
    }
};

QTEST_MAIN(TstPlayback)
#include "tst_playback.moc"
