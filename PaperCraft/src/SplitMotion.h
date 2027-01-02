#pragma once
#include <QObject>
#include <QPointer>
#include <QQmlParserStatus>
#include <QVariantAnimation>

#include "app/StageController.h"

namespace flippad::papercraft {

// A DIVISA ENTRE O STAGE E O CADERNO DA TIMELINE: um número só (`value`, a altura do Stage) de onde saem a altura do
// Stage, a posição da divisa e a do caderno. O StageController continua decidindo tudo (limites, fração, recolher,
// memória); aqui só se escolhe COMO chegar lá:
//   - arrastando a divisa, ou mudando o tamanho da janela: na hora (segue o gesto, sem atraso);
//   - recolher, abrir, trocar de modo, voltar ao padrão: desliza de onde estiver até o lugar, uma vez, sem quique.
// O caderno não é espremido ao recolher: ele DESCE inteiro para fora da mesa, como uma gaveta, e volta do mesmo jeito.
// Na tela cheia a ordem importa: primeiro o Stage recebe a altura nova, depois os painéis ao lado somem (`fullscreen`). Ao
// contrário, a grade só se arrumaria no quadro seguinte, e o Stage ficaria um instante com o tamanho antigo.
class SplitMotion : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(flippad::StageController* stage READ stage WRITE setStage NOTIFY stageChanged)
    Q_PROPERTY(bool animated READ isAnimated WRITE setAnimated NOTIFY animatedChanged)
    Q_PROPERTY(int duration READ duration WRITE setDuration NOTIFY animatedChanged)
    Q_PROPERTY(qreal value READ value NOTIFY valueChanged)          // px: a altura do Stage agora
    Q_PROPERTY(qreal drawerHeight READ drawerHeight NOTIFY valueChanged) // px: a altura do caderno (não encolhe ao descer)
    Q_PROPERTY(bool drawerShown READ isDrawerShown NOTIFY valueChanged)  // alguma parte do caderno está à vista
    Q_PROPERTY(bool gliding READ isGliding NOTIFY glidingChanged)
    Q_PROPERTY(bool fullscreen READ isFullscreen NOTIFY fullscreenChanged) // a do StageController, já com as alturas prontas
public:
    static constexpr int kGlideMs = 230; // dentro do pedido para painéis (180 a 260 ms)

    explicit SplitMotion(QObject* parent = nullptr);
    void classBegin() override {}
    void componentComplete() override;

    StageController* stage() const { return stage_; }
    void setStage(StageController* stage);
    bool isAnimated() const { return animated_; }
    void setAnimated(bool animated);
    int duration() const { return duration_; }
    void setDuration(int ms);
    qreal value() const { return value_; }
    qreal drawerHeight() const { return qMax<qreal>(drawer_, usable_ - value_); }
    bool isDrawerShown() const { return usable_ - value_ > 0.5; }
    bool isGliding() const { return glide_.state() == QAbstractAnimation::Running; }
    bool isFullscreen() const { return fullscreen_; }

signals:
    void stageChanged();
    void animatedChanged();
    void valueChanged();
    void glidingChanged();
    void fullscreenChanged();

private:
    void follow();
    void followHeights();
    void setValue(qreal v);

    QPointer<StageController> stage_;
    QVariantAnimation glide_;
    bool animated_ = true, ready_ = false, fullscreen_ = false;
    int duration_ = kGlideMs;
    qreal value_ = 0, target_ = 0, usable_ = 0, drawer_ = 0;
};

} // namespace flippad::papercraft
