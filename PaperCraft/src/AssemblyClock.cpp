#include "AssemblyClock.h"

#include <QEvent>
#include <QLoggingCategory>

#include <algorithm>
#include <cmath>

namespace flippad::papercraft {

Q_LOGGING_CATEGORY(lcAssembly, "flippad.montagem", QtInfoMsg)

AssemblyClock::AssemblyClock(QObject* parent) : QObject(parent)
{
    clock_.setEasingCurve(QEasingCurve::Linear);
    connect(&clock_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        if (running_)
            setElapsed(v.toReal());
    });
    connect(&clock_, &QVariantAnimation::finished, this, &AssemblyClock::finish);
    patience_.setSingleShot(true);
    patience_.setInterval(1500);
    connect(&patience_, &QTimer::timeout, this, [this] {
        if (pending_)
            start();
    });
}

qreal AssemblyClock::part(double from, double to) const
{
    const double x = std::clamp((elapsed_ - from) / (to - from), 0.0, 1.0);
    return 1 - std::pow(1 - x, 3); // OutCubic
}

void AssemblyClock::setWindow(QQuickWindow* window)
{
    if (window == window_)
        return;
    if (window_) {
        window_->removeEventFilter(this);
        window_->disconnect(this);
    }
    window_ = window;
    if (window_) {
        window_->installEventFilter(this);
        // (na thread do desenho: o aviso chega pela fila)
        connect(window_, &QQuickWindow::frameSwapped, this, [this] {
            if (sinceStart_.isValid()) {
                ++frames_;
                longestGap_ = std::max(longestGap_, sinceFrame_.restart());
            }
            if (!pending_)
                return;
            if (--framesToWait_ <= 0)
                start();
            else if (window_)
                window_->update();
        }, Qt::QueuedConnection);
    }
    emit windowChanged();
}

bool AssemblyClock::eventFilter(QObject* watched, QEvent* event)
{
    if (isActive()) {
        switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
        case QEvent::TouchBegin:
        case QEvent::TabletPress:
        case QEvent::Wheel:
        case QEvent::KeyPress:
        case QEvent::NativeGesture:
            finish();
            break;
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event); // o evento segue o seu caminho
}

void AssemblyClock::setElapsed(qreal ms)
{
    ms = std::clamp<qreal>(ms, 0, kTotalMs);
    if (ms == elapsed_)
        return;
    elapsed_ = ms;
    emit elapsedChanged();
}

void AssemblyClock::prepare()
{
    clock_.stop();
    running_ = false;
    pending_ = true;
    framesToWait_ = 2;
    setElapsed(0);
    emit runningChanged();
    patience_.start();
    if (window_)
        window_->update();
}

void AssemblyClock::start()
{
    if (running_)
        return;
    clock_.stop();
    patience_.stop();
    pending_ = false;
    running_ = true;
    setElapsed(0);
    clock_.setStartValue(0.0);
    clock_.setEndValue(double(kTotalMs));
    clock_.setDuration(kTotalMs);
    emit runningChanged();
    frames_ = 0;
    longestGap_ = 0;
    sinceStart_.start();
    sinceFrame_.start();
    clock_.start();
}

void AssemblyClock::pose(qreal ms)
{
    clock_.stop();
    patience_.stop();
    const bool was = isActive();
    pending_ = false;
    running_ = true;
    if (!was)
        emit runningChanged();
    setElapsed(ms);
}

void AssemblyClock::finish()
{
    const bool was = isActive();
    running_ = pending_ = false; // antes do stop(): o último valor do relógio não volta a mexer nas peças
    patience_.stop();
    clock_.stop();
    setElapsed(kTotalMs);
    if (sinceStart_.isValid()) {
        qCInfo(lcAssembly, "[montagem] %d quadros em %d ms, maior intervalo %d ms", frames_, int(sinceStart_.elapsed()), int(longestGap_));
        sinceStart_.invalidate();
    }
    if (was) {
        emit runningChanged();
        emit finished();
    }
}

} // namespace flippad::papercraft
