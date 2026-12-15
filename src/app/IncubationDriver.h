#pragma once
#include <QObject>
#include <QQmlIncubationController>

namespace flippad {

// Quem MONTA os componentes assíncronos (o Loader da interface no Main.qml, por trás da abertura).
//
// A causa do carregamento infinito no Android (dez/2026): o controlador padrão do Qt Quick
// (QQuickWindowIncubationController, Qt 6.5.3) só monta enquanto há animação na tela por ~1/3 de um intervalo de vsync
// POR QUADRO DESENHADO (qsgthreadedrenderloop.cpp: um incubateFor(m_incubation_time) depois de cada sincronização;
// m_incubation_time = (1000 / taxa da tela) / 3: 2 ms num celular de 120 Hz). Como a abertura antiga redesenhava a tela
// inteira com QPainter a cada quadro (no celular: dezenas de ms por quadro, com a linha principal parada durante a
// sincronização), a interface ganhava poucas dezenas de milissegundos de montagem por segundo e "Montando o ateliê…"
// parecia não acabar nunca.
//
// Aqui a montagem anda em fatias de tempo em TODA volta do laço de eventos, intercaladas com os quadros (a cada volta o
// Qt entrega antes os eventos pendentes, inclusive o pedido do próximo quadro): o ritmo não depende de quantos quadros a
// tela consegue desenhar. Durante a abertura as fatias são maiores (a interface fica pronta antes); depois, menores (a
// rolagem e os gestos continuam lisos enquanto miniaturas e painéis terminam de montar).
class IncubationDriver : public QObject, public QQmlIncubationController {
public:
    explicit IncubationDriver(int sliceMs = kStartupSliceMs, QObject* parent = nullptr);

    static constexpr int kStartupSliceMs = 10; // abertura: a animação continua acima de ~50 qps e a interface monta rápido
    static constexpr int kIdleSliceMs = 4;     // depois: como o padrão do Qt num quadro de 60 Hz, sem depender de quadros

    void setSliceMs(int ms);
    int sliceMs() const { return slice_; }
    qint64 busyMs() const { return busyNs_ / 1000000; } // tempo total montando (para o registro da abertura)
    int slices() const { return slices_; }

protected:
    void incubatingObjectCountChanged(int count) override;
    void timerEvent(QTimerEvent* event) override;

private:
    int slice_;
    int timer_ = 0;
    qint64 busyNs_ = 0;
    int slices_ = 0;
};

} // namespace flippad
