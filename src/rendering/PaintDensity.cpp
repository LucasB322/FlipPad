#include "rendering/PaintDensity.h"

#include <algorithm>
#include <cmath>

namespace flippad {

PaintDensity* PaintDensity::instance()
{
    static PaintDensity density;
    return &density;
}

void PaintDensity::setScale(double scale)
{
    scale = std::clamp(scale, 0.5, 4.0);
    if (qFuzzyCompare(scale, scale_))
        return;
    scale_ = scale;
    emit changed();
}

DensePaintedItem::DensePaintedItem(QQuickItem* parent) : QQuickPaintedItem(parent)
{
    connect(PaintDensity::instance(), &PaintDensity::changed, this, &DensePaintedItem::fit);
}

void DensePaintedItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry)
{
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size() && PaintDensity::scale() != 1.0)
        fit();
}

void DensePaintedItem::fit()
{
    const double k = PaintDensity::scale();
    // (vazio = o tamanho do item, que é o padrão do Qt; a densidade da tela entra por conta dele nos dois casos)
    setTextureSize(k == 1.0 ? QSize() : QSize(std::max(1, int(std::ceil(width() * k))), std::max(1, int(std::ceil(height() * k)))));
    update();
}

} // namespace flippad
