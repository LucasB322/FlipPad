#include "editing/SelectionMask.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <vector>

#include <QPainter>

namespace flippad {

SelectionMask::SelectionMask(const QRect& area)
    : area_(area)
    , mask_(area.size().isEmpty() ? QSize(1, 1) : area.size(), QImage::Format_Alpha8)
{
    mask_.fill(0);
}

void SelectionMask::touch()
{
    boundsValid_ = false;
}

bool SelectionMask::isEmpty() const
{
    return bounds().isEmpty();
}

QRect SelectionMask::bounds() const
{
    if (boundsValid_)
        return bounds_;
    int x0 = mask_.width(), y0 = mask_.height(), x1 = -1, y1 = -1;
    if (!area_.isEmpty())
        for (int y = 0; y < mask_.height(); ++y) {
            const uchar* row = mask_.constScanLine(y);
            for (int x = 0; x < mask_.width(); ++x)
                if (row[x]) {
                    x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
                }
        }
    bounds_ = x1 < 0 ? QRect() : QRect(x0, y0, x1 - x0 + 1, y1 - y0 + 1).translated(area_.topLeft());
    boundsValid_ = true;
    return bounds_;
}

int SelectionMask::coverageAt(QPoint p) const
{
    if (!area_.contains(p))
        return 0;
    return mask_.constScanLine(p.y() - area_.top())[p.x() - area_.left()];
}

qint64 SelectionMask::selectedPixels() const
{
    qint64 n = 0;
    for (int y = 0; y < mask_.height() && !area_.isEmpty(); ++y) {
        const uchar* row = mask_.constScanLine(y);
        for (int x = 0; x < mask_.width(); ++x)
            n += row[x] >= 128;
    }
    return n;
}

void SelectionMask::apply(const QImage& shape, Op op)
{
    for (int y = 0; y < mask_.height(); ++y) {
        uchar* dst = mask_.scanLine(y);
        const uchar* src = shape.constScanLine(y);
        for (int x = 0; x < mask_.width(); ++x) {
            switch (op) {
            case Op::Replace: dst[x] = src[x]; break;
            case Op::Add: dst[x] = std::max(dst[x], src[x]); break;
            case Op::Subtract: dst[x] = uchar((dst[x] * (255 - src[x]) + 127) / 255); break;
            }
        }
    }
    touch();
}

void SelectionMask::combine(const QPainterPath& shape, Op op, bool antialias)
{
    if (area_.isEmpty())
        return;
    QImage img(mask_.size(), QImage::Format_Alpha8);
    img.fill(0);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, antialias);
        p.translate(-area_.topLeft());
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 255));
        p.drawPath(shape);
    }
    apply(img, op);
}

void SelectionMask::combineRect(const QRectF& rect, Op op)
{
    QPainterPath path;
    path.addRect(rect.normalized());
    combine(path, op, false); // retângulo em pixels inteiros: borda dura
}

void SelectionMask::combineEllipse(const QRectF& rect, Op op)
{
    QPainterPath path;
    path.addEllipse(rect.normalized());
    combine(path, op, true);
}

void SelectionMask::combineMask(const QImage& alpha8, Op op)
{
    if (alpha8.size() != mask_.size() || alpha8.format() != QImage::Format_Alpha8)
        return;
    apply(alpha8, op);
}

void SelectionMask::combineSimilar(const CelRaster& layer, QPoint seed, int tolerance, bool contiguous, Op op)
{
    if (area_.isEmpty() || !area_.contains(seed))
        return;
    const int w = area_.width(), h = area_.height();
    // pixels da camada na área (transparente onde ela não tem desenho)
    QImage work(area_.size(), QImage::Format_ARGB32_Premultiplied);
    work.fill(Qt::transparent);
    if (!layer.isNull()) {
        QPainter p(&work);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(layer.origin - area_.topLeft(), layer.image);
    }
    const auto at = [&](int x, int y) { return reinterpret_cast<const QRgb*>(work.constScanLine(y))[x]; };
    const QRgb target = at(seed.x() - area_.left(), seed.y() - area_.top());
    const int tol = std::clamp(tolerance, 0, 255);
    const auto similar = [&](QRgb c) {
        return std::abs(qRed(c) - qRed(target)) <= tol && std::abs(qGreen(c) - qGreen(target)) <= tol &&
               std::abs(qBlue(c) - qBlue(target)) <= tol && std::abs(qAlpha(c) - qAlpha(target)) <= tol;
    };
    QImage shape(mask_.size(), QImage::Format_Alpha8);
    shape.fill(0);
    if (!contiguous) {
        for (int y = 0; y < h; ++y) {
            uchar* row = shape.scanLine(y);
            for (int x = 0; x < w; ++x)
                row[x] = similar(at(x, y)) ? 255 : 0;
        }
    } else {
        std::vector<int> stack{(seed.y() - area_.top()) * w + (seed.x() - area_.left())};
        shape.scanLine(stack.back() / w)[stack.back() % w] = 255;
        while (!stack.empty()) {
            const int i = stack.back();
            stack.pop_back();
            const int x = i % w, y = i / w;
            const int nx[4] = {x - 1, x + 1, x, x};
            const int ny[4] = {y, y, y - 1, y + 1};
            for (int k = 0; k < 4; ++k) {
                if (nx[k] < 0 || ny[k] < 0 || nx[k] >= w || ny[k] >= h)
                    continue;
                uchar& cell = shape.scanLine(ny[k])[nx[k]];
                if (cell || !similar(at(nx[k], ny[k])))
                    continue;
                cell = 255;
                stack.push_back(ny[k] * w + nx[k]);
            }
        }
    }
    apply(shape, op);
}

void SelectionMask::invert()
{
    for (int y = 0; y < mask_.height() && !area_.isEmpty(); ++y) {
        uchar* row = mask_.scanLine(y);
        for (int x = 0; x < mask_.width(); ++x)
            row[x] = uchar(255 - row[x]);
    }
    touch();
}

void SelectionMask::clear()
{
    mask_.fill(0);
    touch();
}

void SelectionMask::selectAll()
{
    if (!area_.isEmpty())
        mask_.fill(255);
    touch();
}

void SelectionMask::setArea(const QRect& area)
{
    if (area == area_)
        return;
    SelectionMask next(area);
    const QRect common = area.intersected(area_);
    for (int y = common.top(); y <= common.bottom() && !common.isEmpty(); ++y)
        for (int x = common.left(); x <= common.right(); ++x)
            next.mask_.scanLine(y - area.top())[x - area.left()] = mask_.constScanLine(y - area_.top())[x - area_.left()];
    *this = next;
}

QPainterPath SelectionMask::outline() const
{
    // Bordas entre pixels dentro (cobertura >= 128) e fora, juntadas em trechos retos. Uma passada por linha (memória em
    // ordem): linhas iguais à anterior não têm borda horizontal nem mudam as verticais em aberto, e são puladas.
    QPainterPath path;
    const QRect b = bounds();
    if (b.isEmpty())
        return path;
    const int W = b.width();
    std::vector<uchar> prev(size_t(W) + 2, 0), cur(size_t(W) + 2, 0); // índice i <-> x = b.left() - 1 + i
    constexpr int kClosed = std::numeric_limits<int>::min(); // (y pode ser negativo: Backstage)
    std::vector<int> open(size_t(W) + 1, kClosed);            // borda vertical j (entre x-1 e x, x = b.left() + j)
    bool first = true;
    for (int y = b.top(); y <= b.bottom() + 1; ++y) {
        if (y <= b.bottom()) {
            const uchar* row = mask_.constScanLine(y - area_.top()) + (b.left() - area_.left());
            for (int i = 0; i < W; ++i)
                cur[size_t(i) + 1] = row[i] >= 128;
        } else {
            std::fill(cur.begin(), cur.end(), uchar(0));
        }
        const bool same = !first && std::equal(cur.begin(), cur.end(), prev.begin());
        if (!same) {
            // horizontais: entre a linha y-1 (prev) e a linha y (cur)
            int start = -1;
            for (int i = 1; i <= W + 1; ++i) {
                const bool edge = i <= W && prev[size_t(i)] != cur[size_t(i)];
                if (edge && start < 0)
                    start = i;
                if (!edge && start >= 0) {
                    path.moveTo(b.left() - 1 + start, y);
                    path.lineTo(b.left() - 1 + i, y);
                    start = -1;
                }
            }
            // verticais: abre onde passa a haver borda, fecha onde deixa de haver
            for (int j = 0; j <= W; ++j) {
                const bool edge = cur[size_t(j)] != cur[size_t(j) + 1];
                int& o = open[size_t(j)];
                if (edge && o == kClosed) {
                    o = y;
                } else if (!edge && o != kClosed) {
                    path.moveTo(b.left() + j, o);
                    path.lineTo(b.left() + j, y);
                    o = kClosed;
                }
            }
        }
        std::swap(prev, cur);
        first = false;
    }
    return path;
}

SelectionMask SelectionMask::transformed(const QTransform& m) const
{
    SelectionMask out(area_);
    if (isEmpty())
        return out;
    QPainter p(&out.mask_);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.setWorldTransform(QTransform::fromTranslate(area_.left(), area_.top()) * m * QTransform::fromTranslate(-area_.left(), -area_.top()));
    p.drawImage(QPoint(0, 0), mask_);
    p.end();
    out.touch();
    return out;
}

} // namespace flippad
