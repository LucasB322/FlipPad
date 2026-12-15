#include "app/ColorWheelItem.h"

#include <QConicalGradient>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

namespace flippad {

ColorWheelItem::ColorWheelItem(QQuickItem* parent)
    : QQuickPaintedItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton);
    setAntialiasing(true);
}

void ColorWheelItem::setHue(double hue)
{
    if (qFuzzyCompare(hue + 1, hue_ + 1))
        return;
    hue_ = qBound(0.0, hue, 1.0);
    emit colorChanged();
    update();
}

void ColorWheelItem::setSaturation(double saturation)
{
    if (qFuzzyCompare(saturation + 1, saturation_ + 1))
        return;
    saturation_ = qBound(0.0, saturation, 1.0);
    emit colorChanged();
    update();
}

void ColorWheelItem::setValue(double value)
{
    if (qFuzzyCompare(value + 1, value_ + 1))
        return;
    value_ = qBound(0.0, value, 1.0);
    emit colorChanged();
    update();
}

void ColorWheelItem::paint(QPainter* p)
{
    const colorwheel::Geometry g = geometry();
    p->setRenderHint(QPainter::Antialiasing, true);
    // anel: gradiente cônico de matiz (0 no topo, sentido horário)
    QConicalGradient ring(g.center, 90);
    for (int i = 0; i <= 12; ++i)
        ring.setColorAt(i / 12.0, QColor::fromHsvF(float(1.0 - i / 12.0 >= 1.0 ? 0.0 : 1.0 - i / 12.0), 1, 1));
    QPainterPath band;
    band.addEllipse(g.center, g.outer, g.outer);
    band.addEllipse(g.center, g.inner, g.inner);
    p->fillPath(band, ring);
    // quadrado: branco -> cor pura (saturação) e transparente -> preto (brilho)
    QLinearGradient sat(g.square.topLeft(), g.square.topRight());
    sat.setColorAt(0, Qt::white);
    sat.setColorAt(1, QColor::fromHsvF(float(hue_), 1, 1));
    p->fillRect(g.square, sat);
    QLinearGradient val(g.square.topLeft(), g.square.bottomLeft());
    val.setColorAt(0, QColor(0, 0, 0, 0));
    val.setColorAt(1, QColor(0, 0, 0, 255));
    p->fillRect(g.square, val);
    // marcadores
    const auto handle = [p](QPointF c, const QColor& fill) {
        p->setBrush(fill);
        p->setPen(QPen(Qt::white, 3));
        p->drawEllipse(c, 9, 9);
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(QColor(30, 40, 60), 1));
        p->drawEllipse(c, 10.5, 10.5);
    };
    handle(colorwheel::hueHandle(g, hue_), QColor::fromHsvF(float(hue_), 1, 1));
    handle(colorwheel::saturationValueHandle(g, saturation_, value_), QColor::fromHsvF(float(hue_), float(saturation_), float(value_)));
}

void ColorWheelItem::pick(QPointF pos)
{
    const colorwheel::Geometry g = geometry();
    if (dragging_ == colorwheel::Hit::Ring) {
        hue_ = colorwheel::hueAt(g, pos);
    } else if (dragging_ == colorwheel::Hit::Square) {
        const QPointF sv = colorwheel::saturationValueAt(g, pos);
        saturation_ = sv.x();
        value_ = sv.y();
    } else {
        return;
    }
    update();
    emit colorChanged();
    emit edited(hue_, saturation_, value_);
}

void ColorWheelItem::mousePressEvent(QMouseEvent* event)
{
    dragging_ = colorwheel::hitTest(geometry(), event->position());
    if (dragging_ == colorwheel::Hit::None) {
        event->ignore();
        return;
    }
    event->accept();
    setKeepMouseGrab(true); // arrastar no disco não rola o painel
    pick(event->position());
}

void ColorWheelItem::mouseMoveEvent(QMouseEvent* event)
{
    pick(event->position());
}

void ColorWheelItem::mouseReleaseEvent(QMouseEvent* event)
{
    pick(event->position());
    dragging_ = colorwheel::Hit::None;
    setKeepMouseGrab(false);
}

} // namespace flippad
