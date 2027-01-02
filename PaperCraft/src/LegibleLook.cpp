#include "LegibleLook.h"

namespace flippad::papercraft {

LegibleLook* LegibleLook::instance()
{
    static LegibleLook look;
    return &look;
}

void LegibleLook::set(bool plain, double outline, const QColor& color)
{
    if (plain == plain_ && qFuzzyCompare(outline + 1, outline_ + 1) && color == color_)
        return;
    plain_ = plain;
    outline_ = outline;
    color_ = color;
    emit changed();
}

} // namespace flippad::papercraft
