#pragma once
#include <memory>

#include <QObject>
#include <QTimer>

#include "animation/IClock.h"
#include "domain/AnimationDocument.h"

namespace flippad {

// Reprodução controlada pelo TEMPO, não pela contagem de disparos de um timer.
//
// Ao iniciar, guardamos uma "âncora" (instante + tick). O tick atual é
//     tick = âncora.tick + floor((agora - âncora.instante) * fps / 1s)
// e o quadro exibido é o que contém esse tick (cada quadro dura `holdCount`
// ticks). Se a interface atrasar, o próximo disparo simplesmente PULA quadros em
// vez de acumular atraso, e o ritmo geral não deriva.
// O timer é "single shot" agendado para a próxima fronteira de tick.
//
// Modos (do documento, AnimationDocument::playbackMode): One Shot para no último quadro; Loop recomeça do primeiro;
// Ping Pong vai até o fim e volta (0,1,…,n-1,n-2,…,1, 0, …), sem repetir as pontas. Em todos, cada quadro fica na tela
// pela exposição dele (holdCount ticks).
class PlaybackController : public QObject {
    Q_OBJECT
public:
    explicit PlaybackController(AnimationDocument* document,
                                std::shared_ptr<IClock> clock = std::make_shared<SteadyClock>(),
                                QObject* parent = nullptr);

    bool isPlaying() const { return playing_; }
    // Compatibilidade: loop() = o modo não é One Shot; setLoop(true/false) = Loop / One Shot.
    bool loop() const { return doc_->playbackMode() != PlaybackMode::OneShot; }
    void setLoop(bool loop);
    PlaybackMode mode() const { return doc_->playbackMode(); }
    void setMode(PlaybackMode mode) { doc_->setPlaybackMode(mode); }
    // Quadro mostrado num tick da reprodução, conforme o modo (usado também pelos testes e pela exportação de prévia).
    int frameIndexAtTick(qint64 tick) const;
    // Ticks até a reprodução parar (One Shot) ou de um ciclo (Loop/Ping Pong).
    qint64 cycleTicks() const;
    // Diagnóstico: quadros pulados porque o disparo chegou atrasado.
    quint64 skippedTicks() const { return skippedTicks_; }

public slots:
    void play();
    void pause();      // mantém o quadro que está na tela
    void toggle();
    void rewind();     // volta ao primeiro quadro (continua tocando se estava tocando)
    void advanceTo(qint64 nowNs); // usado pelo timer e pelos testes

signals:
    void playingChanged(bool playing);
    void loopChanged(bool loop);

private:
    qint64 tickAt(qint64 nowNs) const;
    qint64 tickOfFrame(int index) const;
    int frameIndexForTick(qint64 tick) const;
    void anchorAt(qint64 tick, qint64 nowNs);
    void scheduleNext();

    AnimationDocument* doc_;
    std::shared_ptr<IClock> clock_;
    QTimer timer_;
    bool playing_ = false;

    qint64 anchorTick_ = 0;
    qint64 anchorNs_ = 0;
    int anchorFps_ = 12;
    qint64 lastTick_ = 0;
    quint64 skippedTicks_ = 0;
};

} // namespace flippad
