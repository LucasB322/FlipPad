#include "stage/WorkspaceLimits.h"

#include <algorithm>
#include <cmath>

namespace flippad {

QRect WorkspaceLimits::workspaceFor(QSize stage) const
{
    const QRect stageRect(QPoint(0, 0), stage);
    if (stage.isEmpty())
        return stageRect;
    const double e = std::isfinite(expansion) ? std::clamp(expansion, 0.0, kMaxExpansion) : 0.0;
    double mx = std::round(stage.width() * e);
    double my = std::round(stage.height() * e);
    // teto por lado
    mx = std::min(mx, std::max(0.0, (double(maxSide) - stage.width()) / 2.0));
    my = std::min(my, std::max(0.0, (double(maxSide) - stage.height()) / 2.0));
    // teto de área: reduz as duas margens na mesma proporção f (raiz positiva de (w+2*f*mx)*(h+2*f*my) = maxPixels)
    const double w = stage.width(), h = stage.height(), cap = double(maxPixels);
    if ((w + 2 * mx) * (h + 2 * my) > cap) {
        const double c = w * h - cap;
        if (c >= 0) {
            mx = my = 0; // nem o próprio Stage cabe no teto: sem Backstage
        } else {
            const double a = 4 * mx * my, b = 2 * (w * my + h * mx);
            const double f = a > 0 ? (-b + std::sqrt(b * b - 4 * a * c)) / (2 * a) : (b > 0 ? -c / b : 0);
            mx = std::floor(mx * std::clamp(f, 0.0, 1.0));
            my = std::floor(my * std::clamp(f, 0.0, 1.0));
        }
    }
    const int ix = int(std::floor(mx)), iy = int(std::floor(my));
    return QRect(-ix, -iy, stage.width() + 2 * ix, stage.height() + 2 * iy);
}

QPoint WorkspaceLimits::clampMove(const QRect& b, const QRect& ws, QPoint delta)
{
    if (b.isEmpty() || ws.isEmpty())
        return delta;
    const auto axis = [](int d, int bl, int br, int wl, int wr) {
        const int lo = std::min(wl - bl, 0); // não ir mais à esquerda/acima do que já está, nem além da área de trabalho
        const int hi = std::max(wr - br, 0);
        return std::clamp(d, lo, hi);
    };
    return QPoint(axis(delta.x(), b.left(), b.right(), ws.left(), ws.right()),
                  axis(delta.y(), b.top(), b.bottom(), ws.top(), ws.bottom()));
}

} // namespace flippad
