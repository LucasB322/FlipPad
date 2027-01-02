#pragma once
#include <QQuickPaintedItem>

#include "brushes/ColorLibrary.h"
#include "rendering/PaintDensity.h"

namespace flippad {

// Disco cromático: anel de MATIZ + quadrado de SATURAÇÃO (horizontal) e BRILHO (vertical). Mouse, toque e caneta (o
// Qt Quick converte toque e caneta em mouse para este item). A geometria é a de colorwheel:: (testada sem interface).
class ColorWheelItem : public DensePaintedItem {
    Q_OBJECT
    Q_PROPERTY(double hue READ hue WRITE setHue NOTIFY colorChanged)
    Q_PROPERTY(double saturation READ saturation WRITE setSaturation NOTIFY colorChanged)
    Q_PROPERTY(double value READ value WRITE setValue NOTIFY colorChanged)
public:
    explicit ColorWheelItem(QQuickItem* parent = nullptr);
    double hue() const { return hue_; }
    void setHue(double hue);
    double saturation() const { return saturation_; }
    void setSaturation(double saturation);
    double value() const { return value_; }
    void setValue(double value);
    void paint(QPainter* painter) override;

signals:
    void colorChanged();
    void edited(double hue, double saturation, double value); // mudança feita pelo usuário

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void pick(QPointF p);
    colorwheel::Geometry geometry() const { return colorwheel::geometry(qMin(width(), height())); }
    double hue_ = 0, saturation_ = 1, value_ = 1;
    colorwheel::Hit dragging_ = colorwheel::Hit::None;
};

} // namespace flippad
