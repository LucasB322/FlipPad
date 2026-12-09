#include "drawing/BrushDabs.h"
#include <functional>

#include <algorithm>
#include <climits>
#include <cmath>

namespace flippad {

namespace {
constexpr double kPi = 3.14159265358979323846;

float smoothstep01(float t)
{
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

quint32 hash2(int x, int y)
{
    quint32 h = quint32(x) * 0x8da6b343u ^ quint32(y) * 0xd8163841u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

float latticeValue(int x, int y)
{
    return float(hash2(x, y) & 0xffff) / 65535.f;
}
} // namespace

// ------------------------------------------------------------------------------------------------- caminhada
DabWalker::DabWalker(const BrushSettings& brush)
    : brush_(brush)
{
}

Dab DabWalker::makeDab(double x, double y, float pressure, float tiltX, float tiltY) const
{
    Dab d;
    d.x = x;
    d.y = y;
    d.radius = std::max(0.25f, brush_.width * 0.5f * brush_.sizeFactor(pressure, tiltX, tiltY));
    d.alpha = brush_.pressureSensitive ? 1.f - std::clamp(brush_.pressureOpacity, 0.f, 1.f) * (1.f - std::clamp(pressure, 0.f, 1.f)) : 1.f;
    const float tilt = std::sqrt(tiltX * tiltX + tiltY * tiltY);
    if (brush_.tiltAngle && tilt > 5.f)
        d.angle = float(std::atan2(double(tiltY), double(tiltX))); // a ponta segue a direção em que a caneta está deitada
    else
        d.angle = float(double(brush_.angle) * kPi / 180.0);
    return d;
}

void DabWalker::add(const StrokePoint& p, const std::function<void(const Dab&)>& out)
{
    const auto step = [this](float radius) { return std::max(0.5, double(std::max(0.01f, brush_.spacing)) * 2.0 * radius); };
    if (!hasLast_) {
        const Dab d = makeDab(p.x, p.y, p.pressure, p.tiltX, p.tiltY);
        out(d);
        toNext_ = step(d.radius);
        last_ = p;
        hasLast_ = true;
        return;
    }
    const double dx = double(p.x) - last_.x, dy = double(p.y) - last_.y;
    const double len = std::sqrt(dx * dx + dy * dy);
    if (len <= 0)
        return;
    double pos = toNext_;
    while (pos <= len) {
        const double t = pos / len;
        const float tf = float(t);
        const Dab d = makeDab(last_.x + dx * t, last_.y + dy * t, last_.pressure + (p.pressure - last_.pressure) * tf,
                              last_.tiltX + (p.tiltX - last_.tiltX) * tf, last_.tiltY + (p.tiltY - last_.tiltY) * tf);
        out(d);
        pos += step(d.radius);
    }
    toNext_ = pos - len;
    last_ = p;
}

// ------------------------------------------------------------------------------------------------- carimbo
namespace dabs {

float paperNoise(int x, int y)
{
    // ruído de valor em grade de 3 px, interpolado (suave), com uma segunda oitava fina
    const auto octave = [](int x, int y, int cell) {
        const int gx = (x >= 0 ? x : x - cell + 1) / cell, gy = (y >= 0 ? y : y - cell + 1) / cell;
        const float fx = float(x - gx * cell) / cell, fy = float(y - gy * cell) / cell;
        const float a = latticeValue(gx, gy), b = latticeValue(gx + 1, gy);
        const float c = latticeValue(gx, gy + 1), d = latticeValue(gx + 1, gy + 1);
        const float top = a + (b - a) * fx, bottom = c + (d - c) * fx;
        return top + (bottom - top) * fy;
    };
    return 0.65f * octave(x, y, 3) + 0.35f * latticeValue(x * 7 + 3, y * 13 + 5);
}

QRect dabRect(const Dab& d, const BrushSettings& b)
{
    float r = d.radius;
    if (b.shape == BrushShape::Square)
        r *= 1.4143f;
    r += 1.f;
    return QRect(QPoint(int(std::floor(d.x - r)), int(std::floor(d.y - r))), QPoint(int(std::ceil(d.x + r)), int(std::ceil(d.y + r))));
}

namespace {
// Valores do carimbo que não mudam de pixel para pixel.
struct DabGeometry {
    double cosA, sinA, invRoundness;
    float radius, inner, hardness, grain, alpha;
    bool square, textured;
    DabGeometry(const BrushSettings& b, const Dab& d)
        : cosA(std::cos(double(d.angle)))
        , sinA(std::sin(double(d.angle)))
        , invRoundness(1.0 / std::clamp(double(b.roundness), double(BrushSettings::kMinRoundness), 1.0))
        , radius(d.radius)
        , inner(d.radius * std::clamp(b.hardness, 0.f, 1.f))
        , hardness(std::clamp(b.hardness, 0.f, 1.f))
        , grain(std::clamp(b.grain > 0.f ? b.grain : 0.5f, 0.f, 1.f))
        , alpha(d.alpha)
        , square(b.shape == BrushShape::Square)
        , textured(b.shape == BrushShape::Grain || b.grain > 0.f)
    {
    }
    float at(const Dab& d, int px, int py) const
    {
        const double ox = px + 0.5 - d.x, oy = py + 0.5 - d.y;
        const double u = ox * cosA + oy * sinA;
        const double v = (-ox * sinA + oy * cosA) * invRoundness;
        const double dist = square ? std::max(std::abs(u), std::abs(v)) : std::sqrt(u * u + v * v);
        float cov = std::clamp(float(radius - dist + 0.5), 0.f, 1.f); // borda suavizada (1 px)
        if (cov <= 0.f)
            return 0.f;
        if (hardness < 0.999f && dist > inner)
            cov *= 1.f - smoothstep01(float((dist - inner) / std::max(0.001f, radius - inner)));
        if (textured)
            cov *= 1.f - grain * paperNoise(px, py);
        return cov * alpha;
    }
};

struct Extent { // retângulo tocado, sem custo de QRect por pixel
    int x0 = INT_MAX, y0 = INT_MAX, x1 = INT_MIN, y1 = INT_MIN;
    void add(int x, int y) { x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x); y1 = std::max(y1, y); }
    QRect rect() const { return x0 > x1 ? QRect() : QRect(QPoint(x0, y0), QPoint(x1, y1)); }
};
} // namespace

float coverage(const BrushSettings& b, const Dab& d, int px, int py)
{
    return DabGeometry(b, d).at(d, px, py);
}

QRect stamp(QImage& mask, QPoint maskOrigin, const BrushSettings& b, const Dab& d)
{
    const QRect area = dabRect(d, b).intersected(QRect(maskOrigin, mask.size()));
    if (area.isEmpty())
        return {};
    const DabGeometry g(b, d);
    Extent touched;
    for (int y = area.top(); y <= area.bottom(); ++y) {
        uchar* row = mask.scanLine(y - maskOrigin.y());
        for (int x = area.left(); x <= area.right(); ++x) {
            const float cov = g.at(d, x, y);
            if (cov <= 0.f)
                continue;
            const uchar v = uchar(std::lround(std::min(1.f, cov) * 255.f));
            uchar& m = row[x - maskOrigin.x()];
            if (v > m)
                m = v;
            touched.add(x, y);
        }
    }
    return touched.rect();
}

QRect stampStroke(QImage& mask, QPoint maskOrigin, const Stroke& stroke)
{
    QRect touched;
    DabWalker walker(stroke.brush);
    for (const StrokePoint& p : stroke.points)
        walker.add(p, [&](const Dab& d) { touched |= stamp(mask, maskOrigin, stroke.brush, d); });
    return touched;
}

void composite(QImage& dst, QPoint dstOrigin, const QImage& base, QPoint baseOrigin, const QImage& mask, QPoint maskOrigin,
               const QRect& region, const BrushSettings& b)
{
    const QRect area = region.intersected(QRect(dstOrigin, dst.size())).intersected(QRect(maskOrigin, mask.size()));
    if (area.isEmpty())
        return;
    const QRect baseRect(baseOrigin, base.size());
    const float opacity = std::clamp(b.opacity, 0.f, 1.f);
    const bool erase = b.tool == ToolType::Eraser;
    const QRgb src = qPremultiply(b.color.rgba());
    const float sr = qRed(src), sg = qGreen(src), sb = qBlue(src), sa = qAlpha(src);
    for (int y = area.top(); y <= area.bottom(); ++y) {
        QRgb* out = reinterpret_cast<QRgb*>(dst.scanLine(y - dstOrigin.y()));
        const uchar* m = mask.constScanLine(y - maskOrigin.y());
        const bool baseRow = y >= baseRect.top() && y <= baseRect.bottom();
        const QRgb* in = baseRow ? reinterpret_cast<const QRgb*>(base.constScanLine(y - baseOrigin.y())) : nullptr;
        for (int x = area.left(); x <= area.right(); ++x) {
            const QRgb under = (in && x >= baseRect.left() && x <= baseRect.right()) ? in[x - baseOrigin.x()] : 0u;
            const float a = float(m[x - maskOrigin.x()]) / 255.f * opacity;
            QRgb result;
            if (a <= 0.f) {
                result = under;
            } else if (erase) {
                const float k = 1.f - a;
                result = qRgba(int(std::lround(qRed(under) * k)), int(std::lround(qGreen(under) * k)),
                               int(std::lround(qBlue(under) * k)), int(std::lround(qAlpha(under) * k)));
            } else {
                const float k = 1.f - sa / 255.f * a;
                result = qRgba(int(std::lround(sr * a + qRed(under) * k)), int(std::lround(sg * a + qGreen(under) * k)),
                               int(std::lround(sb * a + qBlue(under) * k)), int(std::lround(sa * a + qAlpha(under) * k)));
            }
            out[x - dstOrigin.x()] = result;
        }
    }
}

} // namespace dabs

// ------------------------------------------------------------------------------------------------- mistura
Smudger::Smudger(const BrushSettings& brush)
    : brush_(brush)
    , reach_(int(std::ceil(brush.maxRadius())) + 1)
    , carry_(size_t(2 * reach_ + 1) * size_t(2 * reach_ + 1) * 5, 0.f)
{
}

QRect Smudger::apply(QImage& image, QPoint origin, const QRect& clip, const Dab& d)
{
    // Para cada pixel sob o carimbo:
    //   depositar: pixel = pixel + (tinta carregada - pixel) * cobertura * opacidade
    //   recolher:  tinta = tinta + (pixel ORIGINAL - tinta) * (1 - intensidade) * cobertura
    // Intensidade 1 arrasta a cor longe (quase não recolhe); intensidade baixa logo vira a cor do lugar.
    // Fora de `clip` (área de trabalho) não há pixels: nada é depositado nem recolhido de lá (a tinta daquela posição
    // fica "sem dado" até passar por um pixel de verdade).
    const int cx = int(std::floor(d.x)), cy = int(std::floor(d.y));
    const QRect readable = clip.intersected(QRect(origin, image.size()));
    const int side = 2 * reach_ + 1;
    const float pickup = 1.f - std::clamp(brush_.strength, 0.f, 1.f);
    const float opacity = std::clamp(brush_.opacity, 0.f, 1.f);
    const dabs::DabGeometry geometry(brush_, d);
    dabs::Extent touched;
    for (int oy = -reach_; oy <= reach_; ++oy) {
        const int y = cy + oy;
        for (int ox = -reach_; ox <= reach_; ++ox) {
            const int x = cx + ox;
            float* c = &carry_[(size_t(oy + reach_) * side + size_t(ox + reach_)) * 5];
            if (!readable.contains(x, y))
                continue;
            QRgb* pixel = reinterpret_cast<QRgb*>(image.scanLine(y - origin.y())) + (x - origin.x());
            const QRgb under = *pixel;
            const float px[4] = {float(qRed(under)), float(qGreen(under)), float(qBlue(under)), float(qAlpha(under))};
            if (!loaded_ || c[4] == 0.f) { // primeiro contato desta posição com pixels de verdade: só recolhe
                for (int k = 0; k < 4; ++k)
                    c[k] = px[k];
                c[4] = 1.f;
                continue;
            }
            const float cov = geometry.at(d, x, y);
            if (cov <= 0.f)
                continue;
            const float w = cov * opacity;
            if (w > 0.f) {
                float next[4];
                for (int k = 0; k < 4; ++k)
                    next[k] = px[k] + (c[k] - px[k]) * w;
                // pré-multiplicado: nenhum canal de cor passa do alfa
                const int a = std::clamp(int(std::lround(next[3])), 0, 255);
                const int r = std::clamp(int(std::lround(next[0])), 0, a), g = std::clamp(int(std::lround(next[1])), 0, a),
                          b = std::clamp(int(std::lround(next[2])), 0, a);
                const QRgb out = qRgba(r, g, b, a);
                if (out != under) {
                    *pixel = out;
                    touched.add(x, y);
                }
            }
            const float k = pickup * std::min(1.f, cov);
            for (int ch = 0; ch < 4; ++ch)
                c[ch] += (px[ch] - c[ch]) * k;
        }
    }
    loaded_ = true;
    return touched.rect();
}

} // namespace flippad
