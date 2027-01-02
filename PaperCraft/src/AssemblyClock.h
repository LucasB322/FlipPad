#pragma once
#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QQuickWindow>
#include <QTimer>
#include <QVariantAnimation>

namespace flippad::papercraft {

// A MONTAGEM DO ATELIÊ (uma vez, ao entrar no editor pela primeira vez): um relógio só, de 0 a `kTotalMs`, e em cada
// instante a posição de cada peça é uma conta — a base de papelão, a moldura do Stage, as ferramentas, as camadas, o
// caderno da timeline e, por último, os acessórios. Como tudo sai do mesmo relógio, as peças nunca disputam nem
// dessincronizam; pular para o fim (`finish`) deixa tudo montado na hora.
//
// A montagem nunca atrasa quem quer trabalhar: qualquer toque, clique, tecla ou roda na janela a termina ANTES de o
// evento chegar à interface, então ele já encontra cada botão no seu lugar.
class AssemblyClock : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)   // montando
    Q_PROPERTY(bool pending READ isPending NOTIFY runningChanged)   // preparada (peças fora da mesa), esperando o 1º quadro
    Q_PROPERTY(bool active READ isActive NOTIFY runningChanged)     // preparada ou montando
    Q_PROPERTY(qreal elapsed READ elapsed WRITE setElapsed NOTIFY elapsedChanged) // ms (gravação quadro a quadro)
    Q_PROPERTY(int total READ total CONSTANT)
    Q_PROPERTY(QQuickWindow* window READ window WRITE setWindow NOTIFY windowChanged) // de onde vêm os toques
    Q_PROPERTY(qreal base READ base NOTIFY elapsedChanged)               // 0..1 de cada peça, já com a curva
    Q_PROPERTY(qreal frame READ frame NOTIFY elapsedChanged)             // a moldura do Stage
    Q_PROPERTY(qreal tools READ tools NOTIFY elapsedChanged)
    Q_PROPERTY(qreal layers READ layers NOTIFY elapsedChanged)
    Q_PROPERTY(qreal notebook READ notebook NOTIFY elapsedChanged)
    Q_PROPERTY(qreal accessories READ accessories NOTIFY elapsedChanged) // botões, etiquetas, régua do Stage
public:
    static constexpr int kTotalMs = 1080; // dentro do pedido (700 a 1200 ms)

    explicit AssemblyClock(QObject* parent = nullptr);

    bool isRunning() const { return running_; }
    bool isPending() const { return pending_; }
    bool isActive() const { return running_ || pending_; }
    qreal elapsed() const { return elapsed_; }
    void setElapsed(qreal ms); // põe o relógio num instante (sem tocar a animação)
    int total() const { return kTotalMs; }
    QQuickWindow* window() const { return window_; }
    void setWindow(QQuickWindow* window);
    bool eventFilter(QObject* watched, QEvent* event) override;
    qreal base() const { return part(0, 260); }
    qreal frame() const { return part(170, 470); }
    qreal tools() const { return part(330, 610); }
    qreal layers() const { return part(430, 710); }
    qreal notebook() const { return part(550, 870); }
    qreal accessories() const { return part(800, kTotalMs); }

    // as peças saem da mesa e esperam: a montagem começa sozinha depois que o primeiro quadro (com as peças já pintadas,
    // ainda invisíveis) saiu na tela, para o tempo de pintar não comer o começo do movimento
    Q_INVOKABLE void prepare();
    Q_INVOKABLE void start();   // monta
    Q_INVOKABLE void finish();  // tudo no lugar, já (um toque durante a montagem, "Reduzir animações")
    Q_INVOKABLE void pose(qreal ms); // para num instante da montagem (gravação quadro a quadro e testes)

signals:
    void runningChanged();
    void elapsedChanged();
    void windowChanged();
    void finished();

private:
    qreal part(double from, double to) const; // desliza e encaixa: rápido no começo, sem passar do ponto
    bool running_ = false, pending_ = false;
    qreal elapsed_ = kTotalMs; // começa montado: só a primeira entrada desmonta
    QPointer<QQuickWindow> window_;
    int framesToWait_ = 0;
    // medição da montagem de verdade (vai para o registro: `flippad.montagem`): quantos quadros saíram e o maior intervalo
    QElapsedTimer sinceStart_, sinceFrame_;
    int frames_ = 0;
    qint64 longestGap_ = 0;
    QTimer patience_; // janela escondida não desenha quadros: não espera para sempre
    QVariantAnimation clock_;
};

} // namespace flippad::papercraft
