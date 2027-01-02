#pragma once
#include <QAccessible>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QString>
#include <QTimer>

class QEvent;
class QKeyEvent;
class QQuickItem;
class QQuickWindow;

namespace flippad::papercraft {

// O TECLADO por todas as telas, sem cada botão precisar saber disso. O caminho é o mesmo do leitor de tela: tudo o que tem um
// papel acessível (botão, controle deslizante, campo, item de lista...) é uma parada do Tab, na ordem em que aparece.
//
//   Tab / Shift+Tab   a próxima parada e a anterior, só dentro do diálogo que estiver na frente (keyboardScope)
//   F6 / Shift+F6     a próxima região: barra de cima, ferramentas, pincel, Stage, camadas, timeline (keyboardRegion)
//   Espaço, Enter     aperta o que está em foco
//   setas             mudam o valor de um controle deslizante em foco; nos outros continuam sendo atalhos do editor
//
// O foco nunca se perde: quando um diálogo abre, ele vai para o primeiro controle de lá (ou para o que tiver keyboardStart);
// quando fecha, volta para quem o abriu; e, se o que estava em foco some ou se desliga, passa para o vizinho. É também o que faz
// o leitor de tela dizer que algo abriu: ele fala o que recebe o foco.
//
// O anel em volta do foco só aparece para quem está usando o teclado: um toque ou clique o esconde e devolve as teclas ao
// editor (Espaço volta a tocar a animação). Também serve a teclados adaptados, acionadores e controles que se apresentam ao
// sistema como teclado.
class FocusGuide : public QObject, private QAccessible::ActivationObserver {
    Q_OBJECT
    Q_PROPERTY(bool navigating READ navigating NOTIFY changed) // o anel está à mostra
    Q_PROPERTY(QRectF ring READ ring NOTIFY ringMoved)          // em volta de quê, em coordenadas da janela
    Q_PROPERTY(QString focusName READ focusName NOTIFY changed) // o nome do que está em foco
    Q_PROPERTY(QString focusRegion READ focusRegion NOTIFY changed) // a região dele (keyboardRegion), "" = nenhuma
public:
    explicit FocusGuide(QObject* parent = nullptr);
    ~FocusGuide() override;
    bool navigating() const { return navigating_; }
    QRectF ring() const { return ring_; }
    QString focusName() const;
    QString focusRegion() const;

    Q_INVOKABLE void watch(QQuickItem* anyItem);     // a janela deste item passa a ser atendida
    Q_INVOKABLE bool move(int step);                 // +1 / -1; falso = não há para onde ir
    Q_INVOKABLE bool moveRegion(int step);
    Q_INVOKABLE bool press();                        // aperta o que está em foco
    Q_INVOKABLE bool adjust(int step);               // controle deslizante em foco
    Q_INVOKABLE void focusOn(QQuickItem* item);      // leva o foco (e o anel, se já estava à mostra) até ele
    // Uma janela solta (pincéis, cores, efeitos...) abriu: quem usa o teclado ou um leitor de tela entra nela e, quando ela
    // fecha, volta para o botão que a abriu. (Os diálogos, com keyboardScope, fazem isso sozinhos.)
    Q_INVOKABLE void enter(QQuickItem* panel);
    Q_INVOKABLE void leave();                        // esconde o anel e devolve as teclas ao editor
    // O tutorial aponta os controles: onde está, na janela, o que tem este objectName (vazio = não está à vista). `bring` rola
    // a lista em volta dele, se houver uma.
    Q_INVOKABLE QRectF whereIs(const QString& objectName, bool bring = false) const;

    // As paradas do Tab neste instante, na ordem (usado também pelos testes e pela barra de apoio).
    static QList<QQuickItem*> stops(QQuickItem* root);
    static QQuickItem* scopeOf(QQuickWindow* window); // o diálogo da frente, ou a raiz

signals:
    void changed();
    void ringMoved();
    // Um dedo, a caneta ou o botão do mouse desceu em algum lugar da janela. Só um aviso: o toque segue o caminho dele (um
    // TapHandler por cima da tela o seguraria, e o primeiro traço com a ajuda aberta se perderia).
    void pointerPressed(qreal x, qreal y);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    bool key(QKeyEvent* event, bool act);
    QQuickItem* current() const;
    bool typing() const; // a pessoa está escrevendo num campo de texto
    void show(QQuickItem* item);
    void follow();
    void accessibilityActiveChanged(bool active) override;
    void attend(); // vigia os diálogos só enquanto alguém usa o teclado ou um leitor de tela
    void settle();
    QPointer<QQuickWindow> window_;
    QPointer<QQuickItem> focused_;
    QRectF ring_;
    bool navigating_ = false;
    QTimer settleTimer_;
    struct Visit { // um diálogo por cima do outro: de onde se veio
        QPointer<QQuickItem> outer, from;
    };
    QList<Visit> trail_;
    QList<Visit> rooms_;                // as janelas soltas em que se entrou: outer = a janela
    QPointer<QQuickItem> waiting_;      // a que está abrindo
    int waitingTicks_ = 0;
    QPointer<QQuickItem> scope_, last_; // o diálogo (ou a tela) de agora, e a última parada em foco
    QRectF lastPlace_;
};

} // namespace flippad::papercraft
