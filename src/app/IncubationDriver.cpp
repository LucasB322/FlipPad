#include "app/IncubationDriver.h"

#include <QElapsedTimer>
#include <QTimerEvent>

#include <algorithm>

namespace flippad {

IncubationDriver::IncubationDriver(int sliceMs, QObject* parent) : QObject(parent), slice_(std::max(1, sliceMs)) {}

void IncubationDriver::setSliceMs(int ms) { slice_ = std::max(1, ms); }

void IncubationDriver::incubatingObjectCountChanged(int count)
{
    if (count > 0 && timer_ == 0)
        timer_ = startTimer(0); // toda volta do laço de eventos, depois dos eventos pendentes
}

void IncubationDriver::timerEvent(QTimerEvent* event)
{
    if (event->timerId() != timer_) {
        QObject::timerEvent(event);
        return;
    }
    if (incubatingObjectCount() > 0) {
        QElapsedTimer t;
        t.start();
        incubateFor(slice_);
        busyNs_ += t.nsecsElapsed();
        ++slices_;
    }
    if (incubatingObjectCount() == 0 && timer_ != 0) {
        killTimer(timer_);
        timer_ = 0;
    }
}

} // namespace flippad
