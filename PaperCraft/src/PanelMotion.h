#pragma once
#include <QObject>
#include <QVariantAnimation>

namespace flippad::papercraft {

// O MOVIMENTO DE UMA JANELA, PAINEL OU MENU (versão PaperCraft, dez/2026).
//
// Um número só (`progress`: 0 = guardada, 1 = aberta) com UM só dono: esta animação. Posição, sombra e opacidade são
// contas em cima dele (no QML), então nunca há duas animações disputando a mesma propriedade. Abrir e fechar no meio do
// caminho continua de onde está, na duração proporcional ao que falta; nada "pula" nem fica preso.
//
// Estados: fechada -> abrindo -> aberta -> (movendo) -> fechando -> fechada. `lift` (0..1) é outro número, só da mão:
// a peça erguida enquanto é arrastada ou redimensionada.
class PanelMotion : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen WRITE setOpen NOTIFY openChanged)
    Q_PROPERTY(bool held READ isHeld WRITE setHeld NOTIFY heldChanged)
    Q_PROPERTY(bool animated READ isAnimated WRITE setAnimated NOTIFY animatedChanged) // "Reduzir animações" desliga
    Q_PROPERTY(int openMs READ openMs WRITE setOpenMs NOTIFY durationsChanged)
    Q_PROPERTY(int closeMs READ closeMs WRITE setCloseMs NOTIFY durationsChanged)
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(qreal lift READ lift NOTIFY liftChanged)
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool shown READ isShown NOTIFY shownChanged)     // visível: aberta ou a caminho
    Q_PROPERTY(bool closing READ isClosing NOTIFY stateChanged) // fechando: os toques já passam para o que está embaixo
public:
    enum State { Closed, Opening, Open, Moving, Closing };
    Q_ENUM(State)
    static constexpr int kOpenMs = 210, kCloseMs = 180, kLiftMs = 150;

    explicit PanelMotion(QObject* parent = nullptr);

    bool isOpen() const { return open_; }
    void setOpen(bool open);
    bool isHeld() const { return held_; }
    void setHeld(bool held);
    bool isAnimated() const { return animated_; }
    void setAnimated(bool animated);
    int openMs() const { return openMs_; }
    void setOpenMs(int ms);
    int closeMs() const { return closeMs_; }
    void setCloseMs(int ms);
    qreal progress() const { return progress_; }
    qreal lift() const { return lift_; }
    State state() const { return state_; }
    bool isShown() const { return open_ || progress_ > 0; }
    bool isClosing() const { return state_ == Closing; }

signals:
    void openChanged();
    void heldChanged();
    void animatedChanged();
    void durationsChanged();
    void progressChanged();
    void liftChanged();
    void stateChanged();
    void shownChanged();
    void settled(); // chegou ao fim (aberta ou fechada)

private:
    void run(QVariantAnimation& anim, qreal from, qreal to, int ms, QEasingCurve::Type curve);
    void setProgress(qreal p);
    void setLift(qreal v);
    void refresh();

    bool open_ = false, held_ = false, animated_ = true, shown_ = false;
    int openMs_ = kOpenMs, closeMs_ = kCloseMs;
    qreal progress_ = 0, lift_ = 0;
    State state_ = Closed;
    QVariantAnimation motion_, hand_;
};

} // namespace flippad::papercraft
