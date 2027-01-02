#include "PanelMotion.h"

#include <QSignalBlocker>

#include <algorithm>
#include <cmath>

namespace flippad::papercraft {

PanelMotion::PanelMotion(QObject* parent) : QObject(parent)
{
    connect(&motion_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) { setProgress(v.toReal()); });
    connect(&motion_, &QVariantAnimation::finished, this, [this] {
        setProgress(open_ ? 1 : 0); // o fim é exato, sem sobra de arredondamento
        emit settled();
    });
    connect(&hand_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) { setLift(v.toReal()); });
    connect(&hand_, &QVariantAnimation::finished, this, [this] { setLift(held_ ? 1 : 0); });
}

void PanelMotion::run(QVariantAnimation& anim, qreal from, qreal to, int ms, QEasingCurve::Type curve)
{
    {
        // trocar os extremos faz o Qt recalcular (e avisar) um valor com o tempo da corrida ANTERIOR: sem este bloqueio, a
        // peça passava por uma posição que não é dela antes de seguir de onde estava
        const QSignalBlocker quiet(&anim);
        anim.stop();
        anim.setStartValue(from);
        anim.setEndValue(to);
        anim.setDuration(std::max(1, int(std::lround(ms * std::clamp(std::abs(to - from), 0.25, 1.0))))); // só o que falta
        anim.setEasingCurve(curve);
    }
    anim.start();
}

void PanelMotion::setOpen(bool open)
{
    if (open == open_)
        return;
    open_ = open;
    emit openChanged();
    const qreal target = open_ ? 1 : 0;
    if (!animated_ || (open_ ? openMs_ : closeMs_) <= 0) {
        motion_.stop();
        setProgress(target);
        emit settled();
    } else {
        // sem passar do ponto: desacelera ao encaixar; ao guardar, sai de leve e termina rente
        run(motion_, progress_, target, open_ ? openMs_ : closeMs_, open_ ? QEasingCurve::OutCubic : QEasingCurve::InOutQuad);
    }
    refresh();
}

void PanelMotion::setHeld(bool held)
{
    if (held == held_)
        return;
    held_ = held;
    emit heldChanged();
    if (animated_)
        run(hand_, lift_, held_ ? 1 : 0, kLiftMs, QEasingCurve::OutCubic);
    else {
        hand_.stop();
        setLift(held_ ? 1 : 0);
    }
    refresh();
}

void PanelMotion::setAnimated(bool animated)
{
    if (animated == animated_)
        return;
    animated_ = animated;
    if (!animated_) { // desligou no meio: tudo vai para o lugar na hora
        motion_.stop();
        hand_.stop();
        setProgress(open_ ? 1 : 0);
        setLift(held_ ? 1 : 0);
    }
    emit animatedChanged();
}

void PanelMotion::setOpenMs(int ms)
{
    if (ms == openMs_)
        return;
    openMs_ = ms;
    emit durationsChanged();
}

void PanelMotion::setCloseMs(int ms)
{
    if (ms == closeMs_)
        return;
    closeMs_ = ms;
    emit durationsChanged();
}

void PanelMotion::setProgress(qreal p)
{
    p = std::clamp<qreal>(p, 0, 1);
    if (p != progress_) {
        progress_ = p;
        emit progressChanged();
    }
    refresh();
}

void PanelMotion::setLift(qreal v)
{
    v = std::clamp<qreal>(v, 0, 1);
    if (v == lift_)
        return;
    lift_ = v;
    emit liftChanged();
}

void PanelMotion::refresh()
{
    const State next = open_ ? (progress_ < 1 ? Opening : (held_ ? Moving : Open)) : (progress_ > 0 ? Closing : Closed);
    if (next != state_) {
        state_ = next;
        emit stateChanged();
    }
    if (isShown() != shown_) {
        shown_ = isShown();
        emit shownChanged();
    }
}

} // namespace flippad::papercraft
