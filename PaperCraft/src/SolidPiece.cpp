#include "SolidPiece.h"

#include <QCoreApplication>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QSet>
#include <QTabletEvent>
#include <QTouchEvent>

#include <algorithm>
#include <optional>

namespace flippad::papercraft {
namespace {

// Vigia uma janela do aplicativo: um filtro só, para todas as peças abertas nela.
class Guard : public QObject {
public:
    static Guard* of(QQuickWindow* window)
    {
        for (QObject* o : window->children())
            if (auto* g = dynamic_cast<Guard*>(o))
                return g;
        return new Guard(window);
    }
    QList<QPointer<SolidPiece>> pieces;

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (delivering_)
            return false;
        const std::optional<QPointF> at = pressed(event);
        if (!at)
            return false;
        QSet<const QQuickItem*> open; // as peças abertas sob o ponto
        QList<QPointer<QQuickItem>> leaving; // e as que estão saindo: durante esta entrega é como se não estivessem lá
        for (const QPointer<SolidPiece>& p : std::as_const(pieces)) {
            if (!p || !p->covers(*at))
                continue;
            if (p->isLeaving())
                leaving.append(p->item());
            else
                open.insert(p->item());
        }
        if (open.isEmpty() && leaving.isEmpty())
            return false;
        for (const QPointer<QQuickItem>& i : std::as_const(leaving))
            i->setEnabled(false);
        QList<QPointer<QObject>> handlers;
        qsizetype under = 0;
        if (!open.isEmpty())
            walk(static_cast<QQuickWindow*>(watched)->contentItem(), *at, open, &handlers, &under);
        handlers.resize(under); // só os que estão embaixo da peça da frente
        for (const QPointer<QObject>& h : std::as_const(handlers))
            h->setProperty("enabled", false);
        delivering_ = true;
        QCoreApplication::sendEvent(watched, event); // a entrega normal, só que sem eles
        delivering_ = false;
        for (const QPointer<QObject>& h : std::as_const(handlers))
            if (h)
                h->setProperty("enabled", true);
        for (const QPointer<QQuickItem>& i : std::as_const(leaving))
            if (i)
                i->setEnabled(true);
        return true;
    }

private:
    explicit Guard(QQuickWindow* window) : QObject(window) { window->installEventFilter(this); }

    static std::optional<QPointF> pressed(QEvent* event)
    {
        switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
            return static_cast<QMouseEvent*>(event)->scenePosition();
        case QEvent::TabletPress:
            return static_cast<QTabletEvent*>(event)->position();
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate: // um segundo dedo
            for (const QEventPoint& p : static_cast<QTouchEvent*>(event)->points())
                if (p.state() == QEventPoint::State::Pressed)
                    return p.position();
            return std::nullopt;
        default:
            return std::nullopt;
        }
    }

    // Os manipuladores sob o ponto, na ordem em que a tela é pintada (de baixo para cima). `under`: quantos deles vêm antes
    // da última peça aberta encontrada, a da frente. Quem já segura um dedo fica de fora: não é interrompido.
    static void walk(QQuickItem* item, QPointF scene, const QSet<const QQuickItem*>& open, QList<QPointer<QObject>>* handlers, qsizetype* under)
    {
        if (!item->isVisible() || !item->isEnabled())
            return;
        const QPointF p = item->mapFromScene(scene);
        if (item->clip() && !item->contains(p))
            return;
        if (open.contains(item))
            *under = handlers->size();
        QList<QQuickItem*> children = item->childItems();
        std::stable_sort(children.begin(), children.end(), [](const QQuickItem* a, const QQuickItem* b) { return a->z() < b->z(); });
        qsizetype i = 0;
        for (; i < children.size() && children.at(i)->z() < 0; ++i) // atrás do próprio item
            walk(children.at(i), scene, open, handlers, under);
        constexpr double margin = 24; // um manipulador pode valer um pouco além do item dele
        if (QRectF(0, 0, item->width(), item->height()).adjusted(-margin, -margin, margin, margin).contains(p)) {
            for (QObject* o : item->children()) {
                if (o->inherits("QQuickPointerDeviceHandler") && !o->inherits("QQuickHoverHandler") && !o->inherits("QQuickWheelHandler")
                    && o->property("enabled").toBool() && !o->property("active").toBool())
                    handlers->append(o);
            }
        }
        for (; i < children.size(); ++i)
            walk(children.at(i), scene, open, handlers, under);
    }
    bool delivering_ = false;
};

} // namespace

SolidPiece::SolidPiece(QObject* parent) : QObject(parent) {}

SolidPiece::~SolidPiece() = default; // o vigia guarda ponteiros que se anulam sozinhos

void SolidPiece::setItem(QQuickItem* item)
{
    if (item == item_)
        return;
    if (item_)
        item_->disconnect(this);
    item_ = item;
    if (item_)
        connect(item_, &QQuickItem::windowChanged, this, &SolidPiece::enlist);
    enlist();
    emit changed();
}

void SolidPiece::setActive(bool on)
{
    if (on == active_)
        return;
    active_ = on;
    enlist();
    emit changed();
}

// Começou a sair: o teclado volta já para o editor (um campo de texto não segura as teclas de quem fechou a janela).
void SolidPiece::setLeaving(bool on)
{
    if (on == leaving_)
        return;
    leaving_ = on;
    if (leaving_ && item_ && item_->window()) {
        for (int i = 0; i < 8; ++i) { // o campo e, se houver, os escopos de foco em volta dele
            QQuickItem* focused = item_->window()->activeFocusItem();
            if (!focused || (focused != item_ && !item_->isAncestorOf(focused)))
                break;
            focused->setFocus(false);
        }
    }
    emit changed();
}

void SolidPiece::enlist()
{
    if (!active_ || !item_ || !item_->window())
        return;
    QList<QPointer<SolidPiece>>& pieces = Guard::of(item_->window())->pieces;
    pieces.removeAll(QPointer<SolidPiece>()); // as que já foram destruídas
    if (!pieces.contains(this))
        pieces.append(this);
}

bool SolidPiece::covers(QPointF scenePos) const
{
    const auto under = [&](const QQuickItem* i) { return i && i->isVisible() && i->contains(i->mapFromScene(scenePos)); };
    return active_ && item_ && item_->isEnabled() && (under(item_) || (item_->isVisible() && under(extra_)));
}

} // namespace flippad::papercraft
