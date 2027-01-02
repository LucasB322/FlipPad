#pragma once
#include <QAbstractAnimation>
#include <QElapsedTimer>
#include <QQuickItem>
#include <QRectF>
#include <QString>
#include <QTimer>

#include <atomic>
#include <memory>
#include <vector>

#include "Diorama.h"
#include "DioramaStudio.h"

namespace flippad::papercraft {

// A ABERTURA 3D na tela (QML: Diorama). A cena, a câmera, a luz e a coreografia são de Diorama.h; aqui ficam o relógio e a
// cena gráfica.
//
// O relógio anda com os quadros, com duas gentilezas: espera a peça que ainda está sendo pintada (nada aparece pela
// metade) e, se a linha principal engasgar enquanto monta a interface, a maquete continua de onde estava em vez de
// saltar. As duas esperas somadas têm um limite: a abertura nunca segura o aplicativo.
//
// Com placa de vídeo, cada peça é uma textura criada uma vez, e a cada quadro só mudam as matrizes. Sem placa de vídeo
// (desenho por software: testes, máquinas virtuais), o quadro é pintado com QPainter, menor e menos vezes por segundo.
class DioramaItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning WRITE setRunning NOTIFY runningChanged) // o relógio anda sozinho
    Q_PROPERTY(bool ready READ isReady WRITE setReady NOTIFY readyChanged)         // o aplicativo está pronto: pode terminar
    Q_PROPERTY(qreal time READ time WRITE setTime NOTIFY timeChanged)              // segundos de cena
    Q_PROPERTY(qreal finale READ finale WRITE setFinale NOTIFY timeChanged)        // 0..1
    Q_PROPERTY(qreal progress READ progress WRITE setProgress NOTIFY progressChanged) // < 0 = sem medida
    Q_PROPERTY(QRectF logo READ logo WRITE setLogo NOTIFY landingChanged)           // a logo da próxima tela: a maquete pousa nela
    Q_PROPERTY(bool logoNamed READ logoNamed WRITE setLogoNamed NOTIFY landingChanged) // é a deitada, com o nome ao lado
    Q_PROPERTY(bool assembled READ isAssembled NOTIFY timeChanged)                 // a montagem terminou
    Q_PROPERTY(bool leaving READ isLeaving NOTIFY leavingChanged)                  // está indo embora: a próxima tela aparece
    Q_PROPERTY(qreal assembledAt READ assembledAt CONSTANT)                        // em segundos de cena
    Q_PROPERTY(qreal duration READ duration CONSTANT)                              // o mínimo, em segundos de relógio
    Q_PROPERTY(QString caption READ caption NOTIFY captionChanged)
    Q_PROPERTY(qreal captionOpacity READ captionOpacity NOTIFY timeChanged)
    Q_PROPERTY(QRectF stageRect READ stageRect NOTIFY layoutChanged)
    Q_PROPERTY(QRectF captionRect READ captionRect NOTIFY layoutChanged)
public:
    explicit DioramaItem(QQuickItem* parent = nullptr);
    ~DioramaItem() override;

    bool isRunning() const { return running_; }
    void setRunning(bool on);
    bool isReady() const { return ready_; }
    void setReady(bool on);
    qreal time() const { return time_; }
    void setTime(qreal t);
    qreal finale() const { return finale_; }
    void setFinale(qreal f);
    qreal progress() const { return progress_; }
    void setProgress(qreal p);
    QRectF logo() const { return logo_; }
    void setLogo(const QRectF& r);
    bool logoNamed() const { return logoNamed_; }
    void setLogoNamed(bool on);
    bool isAssembled() const { return time_ >= diorama::kIntro; }
    bool isLeaving() const { return finale_ >= diorama::kLeaveAt; }
    qreal assembledAt() const { return diorama::kIntro; }
    qreal duration() const { return diorama::kIntro / diorama::kPace + diorama::kFinale; }
    QString caption() const;
    qreal captionOpacity() const;
    QRectF stageRect() const { return layout_.stage; }
    QRectF captionRect() const { return layout_.caption; }

    Q_INVOKABLE void restart(); // do começo
    void advance(int ms); // o relógio das animações do Qt (ms desde a partida): anda com os quadros

    // testes e medidas
    int elementCount() const { return elements_; }
    int texturesMade() const { return textures_; }
    int missingPieces() const { return missing_; } // no último quadro
    int texturesHeld() const { return held_; }     // guardadas para os próximos quadros (nenhuma, depois da abertura)
    bool holdsPieces() const { return studio_ || !retired_.empty(); }
    bool everythingPainted() const { return studio_ && studio_->paintedUpTo() > 1e8; }
    static constexpr double kPatience = 1.2; // segundos que as esperas podem somar

signals:
    void runningChanged();
    void readyChanged();
    void timeChanged();
    void progressChanged();
    void landingChanged();
    void captionChanged();
    void leavingChanged();
    void layoutChanged();
    void finished(); // o final acabou

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    class Ticker : public QAbstractAnimation {
    public:
        explicit Ticker(DioramaItem* owner) : owner_(owner) {}
        int duration() const override { return -1; }

    protected:
        void updateCurrentTime(int ms) override { owner_->advance(ms); }

    private:
        DioramaItem* owner_;
    };
    void refreshTicker();
    void prepareStudio();
    void retireStudio();
    void put(qreal time, qreal finale);
    void land();

    bool running_ = false, ready_ = false, done_ = false;
    qreal time_ = 0, finale_ = 0, progress_ = -1;
    QRectF logo_;
    bool logoNamed_ = false;
    diorama::Landing landing_;
    diorama::Layout layout_;
    Ticker ticker_;
    int lastTick_ = -1; // ms
    double waited_ = 0; // quanto as esperas já somaram
    // medição da abertura de verdade (vai para o registro: `flippad.abertura`)
    QElapsedTimer sinceStart_, sinceFrame_;
    qint64 longestGap_ = 0;
    std::atomic<int> frames_{0};
    std::unique_ptr<diorama::Studio> studio_;
    std::vector<std::unique_ptr<diorama::Studio>> retired_; // de uma tela com outra densidade: terminam a peça e saem
    QTimer watch_; // com o relógio parado, mostra as peças que vão ficando prontas; e solta os estúdios que já acabaram
    std::atomic<int> elements_{0}, textures_{0}, missing_{0}, held_{0}; // escritos na linha de desenho
};

} // namespace flippad::papercraft
