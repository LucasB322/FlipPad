#pragma once
#include <QObject>
#include <QPointer>
#include <QQuickItem>

namespace flippad::papercraft {

// O QUE ESTÁ POR CIMA É SÓLIDO: uma janela, um menu ou um aviso aberto não deixa o toque passar para o que está embaixo.
//
// No Qt Quick um toque aceito por um manipulador (TapHandler, DragHandler) continua sendo oferecido aos manipuladores de
// tudo o que está embaixo do dedo. Tocar numa cor da janela de cores escolhia também o quadro da timeline atrás dela, e
// puxar a alça de uma janela arrastava a seleção de baixo (e a janela saltava de tamanho).
//
// Cada peça aberta se registra aqui (`item`, e `extra` para a parte que sai para fora dela, como a aba). Quando um dedo, a
// caneta ou o mouse aperta sobre ela, os manipuladores que estão EMBAIXO daquele ponto descansam só durante a entrega desse
// evento: não pegam o toque, e por isso também não recebem o arraste nem o soltar. Nada muda de aparência.
//
// A peça que está SAINDO (`leaving`) é o contrário: o toque já vale para o que está embaixo dela, e o teclado volta para o
// editor. Ela não fica desligada enquanto sai, porque os botões mudariam para a cor apagada à vista de quem fechou.
class SolidPiece : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQuickItem* item MEMBER item_ WRITE setItem NOTIFY changed)
    Q_PROPERTY(QQuickItem* extra MEMBER extra_ NOTIFY changed)
    Q_PROPERTY(bool active MEMBER active_ WRITE setActive NOTIFY changed)
    Q_PROPERTY(bool leaving MEMBER leaving_ WRITE setLeaving NOTIFY changed)
public:
    explicit SolidPiece(QObject* parent = nullptr);
    ~SolidPiece() override;
    QQuickItem* item() const { return item_; }
    void setItem(QQuickItem* item);
    void setActive(bool on);
    void setLeaving(bool on);
    bool isLeaving() const { return leaving_; }
    bool covers(QPointF scenePos) const; // à vista e embaixo do ponto

signals:
    void changed();

private:
    void enlist();
    QPointer<QQuickItem> item_, extra_;
    bool active_ = false, leaving_ = false;
};

} // namespace flippad::papercraft
