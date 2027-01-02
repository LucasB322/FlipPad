#include "FocusGuide.h"

#include <QKeyEvent>
#include <QLineF>
#include <QPointerEvent>
#include <QQuickItem>
#include <QQuickWindow>

#include <algorithm>
#include <cmath>
#include <functional>

namespace flippad::papercraft {

namespace {

bool hasMark(const QQuickItem* item, const char* name)
{
    const QVariant v = item->property(name);
    return v.isValid() && (v.metaType().id() == QMetaType::QString ? !v.toString().isEmpty() : v.toBool());
}

// Um item à vista de verdade: visível, não transparente, com tamanho.
bool shown(const QQuickItem* item) { return item->isVisible() && item->opacity() > 0.05; }

// O mesmo, contando com o que está em volta: uma janela que se apaga leva junto o que há nela, antes de deixar de existir.
bool seen(const QQuickItem* item)
{
    for (const QQuickItem* i = item; i; i = i->parentItem())
        if (!shown(i))
            return false;
    return item != nullptr;
}

bool isStop(QQuickItem* item)
{
    if (!item->isEnabled() || item->width() < 2 || item->height() < 2)
        return false;
    QAccessibleInterface* a = QAccessible::queryAccessibleInterface(item);
    if (!a || !a->isValid())
        return false;
    switch (a->role()) {
    case QAccessible::Button:
    case QAccessible::ButtonMenu:
    case QAccessible::CheckBox:
    case QAccessible::RadioButton:
    case QAccessible::Slider:
    case QAccessible::SpinBox:
    case QAccessible::ComboBox:
    case QAccessible::EditableText:
    case QAccessible::ListItem:
    case QAccessible::PageTab:
    case QAccessible::MenuItem:
    case QAccessible::Link:
    case QAccessible::Grip:
    case QAccessible::Canvas:
        return true;
    default:
        return false;
    }
}

bool isList(const QQuickItem* item)
{
    return item && (item->inherits("QQuickListView") || item->inherits("QQuickGridView"));
}

// As linhas de cima para baixo e, em cada uma, da esquerda para a direita.
void sortByPlace(QList<QQuickItem*>& items)
{
    std::stable_sort(items.begin(), items.end(), [](const QQuickItem* a, const QQuickItem* b) {
        if (std::abs(a->y() - b->y()) > std::min(a->height(), b->height()) / 2)
            return a->y() < b->y();
        return a->x() < b->x();
    });
}

void collect(QQuickItem* item, QList<QQuickItem*>& out)
{
    if (!shown(item))
        return;
    if (isStop(item))
        out << item;
    QList<QQuickItem*> children = item->childItems();
    if (isList(item->parentItem())) // as listas criam as linhas conforme rolam: a ordem delas é a do lugar
        sortByPlace(children);
    for (QQuickItem* c : std::as_const(children))
        collect(c, out);
}

void collectRegions(QQuickItem* item, QList<QQuickItem*>& out)
{
    if (!shown(item))
        return;
    if (hasMark(item, "keyboardRegion"))
        out << item;
    for (QQuickItem* c : item->childItems())
        collectRegions(c, out);
}

// Uma lista rolada até o item aparecer inteiro (com uma folga).
void reveal(QQuickItem* item)
{
    for (QQuickItem* p = item->parentItem(); p; p = p->parentItem()) {
        if (!p->inherits("QQuickFlickable"))
            continue;
        auto* content = p->property("contentItem").value<QQuickItem*>();
        if (!content)
            continue;
        const QRectF r = item->mapRectToItem(content, QRectF(0, 0, item->width(), item->height()));
        const auto fit = [&](const char* pos, const char* origin, double size, double contentSize, double from, double to) {
            if (contentSize <= size + 0.5)
                return; // já cabe tudo
            const double start = p->property(origin).toDouble(); // (a lista de camadas cresce de baixo para cima: o conteúdo dela não começa no 0)
            double at = p->property(pos).toDouble();
            const double room = 14;
            if (to + room > at + size)
                at = to + room - size;
            if (from - room < at)
                at = from - room;
            at = std::clamp(at, start, start + contentSize - size);
            if (std::abs(at - p->property(pos).toDouble()) > 0.5)
                p->setProperty(pos, at);
        };
        fit("contentY", "originY", p->height(), p->property("contentHeight").toDouble(), r.top(), r.bottom());
        fit("contentX", "originX", p->width(), p->property("contentWidth").toDouble(), r.left(), r.right());
    }
}

} // namespace

FocusGuide::FocusGuide(QObject* parent) : QObject(parent)
{
    settleTimer_.setInterval(120);
    connect(&settleTimer_, &QTimer::timeout, this, &FocusGuide::settle);
    QAccessible::installActivationObserver(this);
}

FocusGuide::~FocusGuide() { QAccessible::removeActivationObserver(this); }

void FocusGuide::accessibilityActiveChanged(bool) { attend(); }

void FocusGuide::attend()
{
    const bool needed = window_ && (navigating_ || QAccessible::isActive());
    if (needed == settleTimer_.isActive())
        return;
    if (needed) {
        scope_ = scopeOf(window_);
        trail_.clear();
        settleTimer_.start();
    } else {
        settleTimer_.stop();
    }
}

void FocusGuide::watch(QQuickItem* anyItem)
{
    QQuickWindow* window = anyItem ? anyItem->window() : nullptr;
    if (!window || window == window_)
        return;
    if (window_) {
        window_->removeEventFilter(this);
        window_->disconnect(this);
    }
    window_ = window;
    window_->installEventFilter(this);
    connect(window_, &QQuickWindow::afterAnimating, this, &FocusGuide::follow);
    const auto listen = [this] { // a pergunta "alguém quer esta tecla?" (ShortcutOverride) vai direto ao item em foco
        if (focused_)
            focused_->removeEventFilter(this);
        focused_ = current();
        if (focused_)
            focused_->installEventFilter(this);
    };
    listen();
    attend();
    connect(window_, &QQuickWindow::activeFocusItemChanged, this, [this, listen] {
        listen();
        if (QQuickItem* item = current(); item && isStop(item)) {
            last_ = item;
            lastPlace_ = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
        }
        if (navigating_)
            follow();
        emit changed();
    });
}

QQuickItem* FocusGuide::scopeOf(QQuickWindow* window)
{
    QQuickItem* top = window->contentItem();
    const std::function<void(QQuickItem*)> look = [&](QQuickItem* item) {
        QList<QQuickItem*> children = item->childItems();
        std::stable_sort(children.begin(), children.end(), [](const QQuickItem* a, const QQuickItem* b) { return a->z() < b->z(); });
        for (QQuickItem* c : std::as_const(children)) {
            if (!shown(c))
                continue;
            if (hasMark(c, "keyboardScope"))
                top = c; // o último na ordem de pintura é o da frente
            look(c);
        }
    };
    look(window->contentItem());
    return top;
}

QList<QQuickItem*> FocusGuide::stops(QQuickItem* root)
{
    QList<QQuickItem*> out;
    collect(root, out);
    return out;
}

QQuickItem* FocusGuide::current() const { return window_ ? window_->activeFocusItem() : nullptr; }

QString FocusGuide::focusName() const
{
    QQuickItem* item = current();
    QAccessibleInterface* a = item ? QAccessible::queryAccessibleInterface(item) : nullptr;
    return a ? a->text(QAccessible::Name) : QString();
}

QString FocusGuide::focusRegion() const
{
    for (const QQuickItem* i = navigating_ ? current() : nullptr; i; i = i->parentItem())
        if (hasMark(i, "keyboardRegion"))
            return i->property("keyboardRegion").toString();
    return {};
}

bool FocusGuide::typing() const
{
    const QQuickItem* item = current();
    return item && (item->inherits("QQuickTextInput") || item->inherits("QQuickTextEdit"));
}

bool FocusGuide::move(int step)
{
    if (!window_)
        return false;
    const QList<QQuickItem*> all = stops(scopeOf(window_));
    if (all.isEmpty())
        return false;
    // de onde está: o próprio item ou, num campo de texto, a peça em volta dele
    qsizetype at = -1;
    for (QQuickItem* i = current(); i && at < 0; i = i->parentItem())
        at = all.indexOf(i);
    const qsizetype next = at < 0 ? (step > 0 ? 0 : all.size() - 1) : (at + step + all.size()) % all.size();
    show(all[next]);
    return true;
}

bool FocusGuide::moveRegion(int step)
{
    if (!window_)
        return false;
    QList<QQuickItem*> regions;
    collectRegions(scopeOf(window_), regions);
    regions.erase(std::remove_if(regions.begin(), regions.end(), [](QQuickItem* r) { return stops(r).isEmpty(); }), regions.end());
    if (regions.isEmpty())
        return false;
    qsizetype at = -1;
    for (QQuickItem* i = current(); i && at < 0; i = i->parentItem())
        at = regions.indexOf(i);
    const qsizetype next = at < 0 ? (step > 0 ? 0 : regions.size() - 1) : (at + step + regions.size()) % regions.size();
    const QList<QQuickItem*> there = stops(regions[next]);
    const auto first = std::find_if(there.cbegin(), there.cend(), [](const QQuickItem* i) { return !hasMark(i, "keyboardAside"); });
    show(first == there.cend() ? there.constFirst() : *first);
    return true;
}

void FocusGuide::show(QQuickItem* item)
{
    if (!item)
        return;
    reveal(item);
    item->forceActiveFocus(Qt::TabFocusReason);
    navigating_ = true;
    attend();
    follow();
    emit changed();
}

void FocusGuide::enter(QQuickItem* panel)
{
    if (!window_ || !panel || !(navigating_ || QAccessible::isActive()))
        return;
    if (rooms_.isEmpty() || rooms_.constLast().outer != panel) // (outra folha da mesma janela não muda por onde se volta)
        rooms_.append({panel, last_});
    waiting_ = panel; // ela ainda está se abrindo: settle() espera ter onde pôr o foco
    waitingTicks_ = 0;
}

void FocusGuide::settle()
{
    if (!window_)
        return;
    QQuickItem* scope = scopeOf(window_);
    QQuickItem* now = current();
    const auto alive = [](QQuickItem* item) { return item && item->isVisible() && isStop(item); }; // (um item escondido continua com o foco do Qt)
    const auto inside = [](const QQuickItem* item, const QQuickItem* root) { return item && root && (item == root || root->isAncestorOf(item)); };
    const auto place = [this](QQuickItem* target) {
        reveal(target);
        target->forceActiveFocus(Qt::OtherFocusReason);
        if (navigating_)
            follow();
        emit changed();
    };
    const auto start = [](const QList<QQuickItem*>& all) -> QQuickItem* {
        for (QQuickItem* i : all)
            for (const QQuickItem* p = i; p; p = p->parentItem())
                if (hasMark(p, "keyboardStart"))
                    return i;
        for (QQuickItem* i : all)
            if (!hasMark(i, "keyboardAside"))
                return i;
        return all.isEmpty() ? nullptr : all.constFirst();
    };
    if (waiting_) {
        const QList<QQuickItem*> all = shown(waiting_) ? stops(waiting_) : QList<QQuickItem*>();
        if (all.isEmpty() && ++waitingTicks_ < 10)
            return;
        QQuickItem* first = start(all);
        const bool already = (alive(now) || typing()) && inside(now, waiting_);
        waiting_ = nullptr;
        if (first && !already && inside(first, scope)) {
            place(first);
            return;
        }
    }
    if (scope != scope_) {
        // fechou: volta para quem abriu o diálogo
        for (qsizetype i = trail_.size() - 1; i >= 0; --i)
            if (trail_[i].outer == scope) {
                const QPointer<QQuickItem> from = trail_[i].from;
                trail_.resize(i);
                scope_ = scope;
                if (alive(from) && from->window() == window_ && !(alive(now) && inside(now, scope)))
                    place(from);
                return;
            }
        // abriu: o foco vai junto (se a tela já não o pôs num campo de lá)
        const QList<QQuickItem*> all = stops(scope);
        if (all.isEmpty())
            return; // ainda está chegando à mesa
        trail_.append({scope_, last_});
        scope_ = scope;
        if (!(alive(now) && inside(now, scope)))
            if (QQuickItem* first = start(all))
                place(first);
        return;
    }
    // o que estava em foco sumiu ou se desligou (outro passo do diálogo, um botão que já não se aplica)
    if (!last_ && lastPlace_.isNull())
        return;
    if ((now && now != window_->contentItem() && alive(now)) || (typing() && now->isVisible()))
        return;
    const bool gone = !last_ || !last_->isVisible();
    const bool lost = !seen(last_) || !last_->isEnabled();
    for (qsizetype i = rooms_.size() - 1; i >= 0; --i) { // a janela em que se estava fechou: de volta ao botão dela
        const Visit room = rooms_[i];
        if (room.outer && shown(room.outer) && !stops(room.outer).isEmpty()) // (ao se fechar, ela ainda aparece por um instante)
            continue;
        rooms_.removeAt(i);
        if (lost && alive(room.from) && inside(room.from, scope)) {
            place(room.from);
            return;
        }
    }
    if (!lost)
        return; // continua lá: foi a própria tela que tirou o foco
    const QList<QQuickItem*> all = stops(scope);
    if (all.isEmpty())
        return;
    QQuickItem* target = nullptr;
    // saiu de cena uma folha ou uma tela inteira (outro passo do diálogo, do Teatro para o editor): começa por onde a nova diz
    if (last_ && gone && last_->parentItem() && !last_->parentItem()->isVisible())
        for (QQuickItem* i : all)
            for (const QQuickItem* p = i; p && !target && p != scope; p = p->parentItem())
                if (hasMark(p, "keyboardStart"))
                    target = i;
    if (!target) {
        const QPointF was = lastPlace_.center();
        const auto far = [&was](const QQuickItem* i) { return QLineF(i->mapRectToScene(QRectF(0, 0, i->width(), i->height())).center(), was).length(); };
        target = *std::min_element(all.cbegin(), all.cend(), [&far](const QQuickItem* a, const QQuickItem* b) { return far(a) < far(b); });
    }
    place(target);
}

void FocusGuide::focusOn(QQuickItem* item)
{
    if (!item)
        return;
    if (!window_)
        watch(item);
    if (navigating_)
        show(item);
    else if (QAccessible::isActive())
        item->forceActiveFocus(Qt::OtherFocusReason); // o leitor de tela acompanha o foco
}

void FocusGuide::leave()
{
    if (!navigating_)
        return;
    navigating_ = false;
    attend();
    if (window_ && !typing() && current())
        current()->setFocus(false, Qt::OtherFocusReason); // Espaço, Enter e as setas voltam a ser do editor
    follow();
    emit changed();
}

QRectF FocusGuide::whereIs(const QString& objectName, bool bring) const
{
    if (!window_ || objectName.isEmpty())
        return {};
    const std::function<QQuickItem*(QQuickItem*)> find = [&](QQuickItem* item) -> QQuickItem* {
        if (!shown(item))
            return nullptr;
        if (item->objectName() == objectName && item->width() >= 2 && item->height() >= 2)
            return item;
        for (QQuickItem* c : item->childItems())
            if (QQuickItem* found = find(c))
                return found;
        return nullptr;
    };
    QQuickItem* item = find(window_->contentItem());
    if (!item)
        return {};
    if (bring)
        reveal(item);
    return item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
}

bool FocusGuide::press()
{
    QQuickItem* item = current();
    QAccessibleInterface* a = item ? QAccessible::queryAccessibleInterface(item) : nullptr;
    QAccessibleActionInterface* actions = a ? a->actionInterface() : nullptr;
    if (!actions || !item->isEnabled())
        return false;
    const QStringList names = actions->actionNames();
    for (const QString& name : {QAccessibleActionInterface::pressAction(), QAccessibleActionInterface::toggleAction()})
        if (names.contains(name)) {
            actions->doAction(name);
            return true;
        }
    return false;
}

bool FocusGuide::adjust(int step)
{
    QQuickItem* item = current();
    QAccessibleInterface* a = item ? QAccessible::queryAccessibleInterface(item) : nullptr;
    if (!a || (a->role() != QAccessible::Slider && a->role() != QAccessible::SpinBox) || !a->actionInterface())
        return false;
    a->actionInterface()->doAction(step > 0 ? QAccessibleActionInterface::increaseAction() : QAccessibleActionInterface::decreaseAction());
    return true;
}

void FocusGuide::follow()
{
    QRectF now;
    QQuickItem* item = navigating_ ? current() : nullptr;
    if (item && item != window_->contentItem() && item->width() >= 2)
        now = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    if (now == ring_)
        return;
    ring_ = now;
    emit ringMoved();
}

bool FocusGuide::key(QKeyEvent* event, bool act)
{
    const Qt::KeyboardModifiers mods = event->modifiers() & ~Qt::KeypadModifier;
    const bool shift = mods == Qt::ShiftModifier;
    switch (event->key()) {
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        if (mods != Qt::NoModifier && !shift)
            return false; // Ctrl+Tab e Alt+Tab são do sistema
        return !act || move(shift || event->key() == Qt::Key_Backtab ? -1 : 1);
    case Qt::Key_F6:
        return !act || moveRegion(shift ? -1 : 1);
    default:
        break;
    }
    if (!navigating_ || typing() || mods != Qt::NoModifier)
        return false;
    QQuickItem* item = current();
    QAccessibleInterface* a = item ? QAccessible::queryAccessibleInterface(item) : nullptr;
    const bool slider = a && (a->role() == QAccessible::Slider || a->role() == QAccessible::SpinBox);
    switch (event->key()) {
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (!item || !isStop(item) || a->role() == QAccessible::Canvas)
            return false;
        if (act && !event->isAutoRepeat())
            press();
        return true;
    case Qt::Key_Left:
    case Qt::Key_Down:
        return slider && (!act || adjust(-1));
    case Qt::Key_Right:
    case Qt::Key_Up:
        return slider && (!act || adjust(1));
    default:
        return false;
    }
}

bool FocusGuide::eventFilter(QObject* watched, QEvent* event)
{
    // Só estes tipos interessam: nos outros a janela pode até estar sendo desfeita (ela se esconde ao sair), e nem se olha para ela.
    const auto ours = [&] { return watched == window_; }; // (fora a pergunta das teclas, tudo chega antes pela janela)
    switch (event->type()) {
    case QEvent::ShortcutOverride:
        // o Qt pergunta antes se alguém quer a tecla: sem isto, Espaço tocaria a animação em vez de apertar o botão em foco
        if (key(static_cast<QKeyEvent*>(event), false)) {
            event->accept();
            return true;
        }
        break;
    case QEvent::KeyPress:
        if (ours() && key(static_cast<QKeyEvent*>(event), true)) {
            event->accept();
            return true;
        }
        break;
    case QEvent::MouseButtonPress:
    case QEvent::TouchBegin:
    case QEvent::TabletPress: {
        if (!ours())
            break;
        leave();
        last_ = nullptr; // quem usa o ponteiro não precisa que o foco vá atrás
        lastPlace_ = {};
        const QEventPoint& p = static_cast<QPointerEvent*>(event)->points().constFirst();
        emit pointerPressed(p.scenePosition().x(), p.scenePosition().y());
        break;
    }
    default:
        break;
    }
    return false;
}

} // namespace flippad::papercraft
