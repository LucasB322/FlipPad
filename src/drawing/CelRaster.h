#pragma once
#include <QImage>
#include <QPoint>
#include <QRect>

namespace flippad {

// Raster ESPARSO de uma célula: só a área que os traços tocam (e não o canvas inteiro), com a
// posição dessa área no canvas. Células vazias não têm raster (isNull()).
struct CelRaster {
    QImage image;
    QPoint origin; // canto superior esquerdo, em pixels do canvas

    bool isNull() const { return image.isNull(); }
    QRect rect() const { return QRect(origin, image.size()); }
};

} // namespace flippad
