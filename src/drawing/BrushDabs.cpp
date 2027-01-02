#include "drawing/BrushDabs.h"
#include <functional>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>

#include <QPainter>
#include <QPainterPath>

#include "drawing/BrushTips.h"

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

quint32 hash3(quint32 a, quint32 b, quint32 c)
{
    quint32 h = a * 0x9e3779b1u ^ (b + 0x7f4a7c15u) * 0x85ebca6bu ^ (c + 0x165667b1u) * 0xc2b2ae35u;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

// sorteio 0..1 do carimbo `index` do traço `seed`, canal `k` (cada parâmetro tem o seu)
float rand01(quint32 seed, quint32 index, quint32 k)
{
    return float(hash3(seed, index, k) & 0xffffffu) / float(0x1000000);
}

quint32 floatBits(float f)
{
    quint32 u;
    std::memcpy(&u, &f, sizeof u);
    return u;
}
} // namespace

// ------------------------------------------------------------------------------------------------- caminhada
DabWalker::DabWalker(const BrushSettings& brush, double totalLength)
    : brush_(brush)
    , simple_(brush.hasDefaultV3())
    , total_(totalLength)
{
}

double DabWalker::strokeLength(const QList<StrokePoint>& points)
{
    double len = 0;
    for (qsizetype i = 1; i < points.size(); ++i)
        len += std::hypot(double(points[i].x) - points[i - 1].x, double(points[i].y) - points[i - 1].y);
    return len;
}

Dab DabWalker::makeDab(double x, double y, float pressure, float tiltX, float tiltY) const
{
    Dab d;
    d.x = x;
    d.y = y;
    d.radius = std::max(0.25f, brush_.width * 0.5f * brush_.sizeFactor(pressure, tiltX, tiltY));
    const float p = brush_.curvedPressure(pressure);
    d.alpha = brush_.pressureSensitive ? 1.f - std::clamp(brush_.pressureOpacity, 0.f, 1.f) * (1.f - p) : 1.f;
    const float tilt = std::sqrt(tiltX * tiltX + tiltY * tiltY);
    if (brush_.tiltAngle && tilt > 5.f)
        d.angle = float(std::atan2(double(tiltY), double(tiltX))); // a ponta segue a direção em que a caneta está deitada
    else
        d.angle = float(double(brush_.angle) * kPi / 180.0);
    return d;
}

Dab DabWalker::dabAt(double x, double y, float pressure, float tiltX, float tiltY, double travelled, double direction)
{
    Dab d = makeDab(x, y, pressure, tiltX, tiltY);
    d.travelled = travelled;
    d.direction = direction;
    if (simple_)
        return d;
    const quint32 i = index_++;
    const float p = brush_.pressureSensitive ? brush_.curvedPressure(pressure) : 1.f;
    float size = 1.f;
    // velocidade: trechos longos entre amostras = traço rápido
    if (brush_.speedSize != 0.f && speed_ >= 0) {
        const float fast = std::clamp(float((speed_ - 6.0) / 18.0), -1.f, 1.f);
        size *= std::max(0.1f, 1.f + brush_.speedSize * fast * 0.5f);
    }
    // extremidades
    if (brush_.taperStart > 0.f)
        size *= 0.08f + 0.92f * smoothstep01(float(travelled / brush_.taperStart));
    if (brush_.taperEnd > 0.f && total_ >= 0)
        size *= 0.08f + 0.92f * smoothstep01(float((total_ - travelled) / brush_.taperEnd));
    if (brush_.sizeJitter > 0.f)
        size *= std::max(0.05f, 1.f + brush_.sizeJitter * (rand01(seed_, i, 1) * 2.f - 1.f));
    d.radius = std::max(0.25f, d.radius * size);
    if (brush_.opacityJitter > 0.f)
        d.alpha *= 1.f - brush_.opacityJitter * rand01(seed_, i, 2);
    if (brush_.followPath)
        d.angle += float(direction);
    if (brush_.angleJitter > 0.f)
        d.angle += float(kPi) * brush_.angleJitter * (rand01(seed_, i, 3) * 2.f - 1.f);
    const float scatter = std::clamp(brush_.scatter, 0.f, BrushSettings::kMaxScatter) * (1.f - brush_.pressureScatter * (1.f - p));
    if (scatter > 0.f) { // para os lados (até 2 diâmetros x dispersão) e um pouco ao longo do caminho
        const double across = double(scatter) * 2.0 * d.radius * (rand01(seed_, i, 4) * 2.0 - 1.0);
        const double along = double(scatter) * d.radius * (rand01(seed_, i, 5) * 2.0 - 1.0);
        const double c = std::cos(direction), s = std::sin(direction);
        d.x += c * along - s * across;
        d.y += s * along + c * across;
    }
    if (brush_.pressureRoundness > 0.f)
        d.roundness = std::clamp(brush_.roundness * (1.f - brush_.pressureRoundness * (1.f - p) * 0.75f), BrushSettings::kMinRoundness, 1.f);
    if (brush_.pressureGrain > 0.f)
        d.grain = std::clamp(brush_.grain * (1.f - brush_.pressureGrain * p), 0.f, 1.f);
    return d;
}

void DabWalker::add(const StrokePoint& p, const std::function<void(const Dab&)>& out)
{
    const auto step = [this](float radius) { return std::max(0.5, double(std::max(0.01f, brush_.spacing)) * 2.0 * radius); };
    if (!hasLast_) {
        // a semente do traço vem do primeiro ponto guardado: a mesma ao vivo, ao reabrir e na exportação
        seed_ = hash3(floatBits(p.x), floatBits(p.y), floatBits(p.pressure)) ^ 0x2545f491u;
        const Dab d = dabAt(p.x, p.y, p.pressure, p.tiltX, p.tiltY, 0.0, double(brush_.angle) * 0.0);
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
    speed_ = speed_ < 0 ? len : speed_ * 0.7 + len * 0.3;
    const double direction = std::atan2(dy, dx);
    double pos = toNext_;
    while (pos <= len) {
        const double t = pos / len;
        const float tf = float(t);
        const Dab d = dabAt(last_.x + dx * t, last_.y + dy * t, last_.pressure + (p.pressure - last_.pressure) * tf,
                            last_.tiltX + (p.tiltX - last_.tiltX) * tf, last_.tiltY + (p.tiltY - last_.tiltY) * tf,
                            travelled_ + pos, direction);
        out(d);
        pos += step(simple_ ? d.radius : std::max(0.25f, std::min(d.radius, brush_.width * 0.5f * 4.f)));
    }
    toNext_ = pos - len;
    travelled_ += len;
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

float paperNoiseScaled(int x, int y, float scale)
{
    if (scale == 1.f)
        return paperNoise(x, y); // o de sempre (traços antigos iguais)
    // mesma receita em coordenadas contínuas: grade de 3 px x escala e a oitava fina por célula de `scale` px
    const float inv = 1.f / std::clamp(scale, 0.25f, 4.f);
    const float fxp = (float(x) + 0.5f) * inv, fyp = (float(y) + 0.5f) * inv;
    const float cx = fxp / 3.f, cy = fyp / 3.f;
    const int gx = int(std::floor(cx)), gy = int(std::floor(cy));
    const float fx = cx - float(gx), fy = cy - float(gy);
    const float a = latticeValue(gx, gy), b = latticeValue(gx + 1, gy);
    const float c = latticeValue(gx, gy + 1), d = latticeValue(gx + 1, gy + 1);
    const float top = a + (b - a) * fx, bottom = c + (d - c) * fx;
    const int ix = int(std::floor(fxp)), iy = int(std::floor(fyp));
    return 0.65f * (top + (bottom - top) * fy) + 0.35f * latticeValue(ix * 7 + 3, iy * 13 + 5);
}

QRect dabRect(const Dab& d, const BrushSettings& b)
{
    float r = d.radius;
    if (b.shape == BrushShape::Square || !b.tip.isEmpty())
        r *= 1.4143f;
    r += 1.f;
    return QRect(QPoint(int(std::floor(d.x - r)), int(std::floor(d.y - r))), QPoint(int(std::ceil(d.x + r)), int(std::ceil(d.y + r))));
}

namespace {
// Valores do carimbo que não mudam de pixel para pixel.
struct DabGeometry {
    double cosA, sinA, invRoundness;
    float radius, inner, hardness, grain, alpha, grainScale;
    bool square, textured;
    QImage tip; // ponta de imagem (Alpha8); nula = forma geométrica
    DabGeometry(const BrushSettings& b, const Dab& d)
        : cosA(std::cos(double(d.angle)))
        , sinA(std::sin(double(d.angle)))
        , invRoundness(1.0 / std::clamp(double(d.roundness >= 0.f ? d.roundness : b.roundness), double(BrushSettings::kMinRoundness), 1.0))
        , radius(d.radius)
        , inner(d.radius * std::clamp(b.hardness, 0.f, 1.f))
        , hardness(std::clamp(b.hardness, 0.f, 1.f))
        , grain(std::clamp(d.grain >= 0.f ? (b.grain > 0.f ? d.grain : 0.5f) : (b.grain > 0.f ? b.grain : 0.5f), 0.f, 1.f))
        , alpha(d.alpha)
        , grainScale(b.grainScale)
        , square(b.shape == BrushShape::Square)
        , textured(b.shape == BrushShape::Grain || b.grain > 0.f)
        , tip(b.tip.isEmpty() ? QImage() : tips::mask(b.tip))
    {
    }
    float tipAt(double u, double v) const
    {
        // a imagem ocupa o diâmetro (o lado maior dela) centrada no carimbo; amostragem bilinear
        const double side = std::max(tip.width(), tip.height());
        const double tx = (u / (2.0 * radius) + 0.5) * side - (side - tip.width()) * 0.5 - 0.5;
        const double ty = (v / (2.0 * radius) + 0.5) * side - (side - tip.height()) * 0.5 - 0.5;
        const int x0 = int(std::floor(tx)), y0 = int(std::floor(ty));
        const float fx = float(tx - x0), fy = float(ty - y0);
        const auto at = [this](int x, int y) {
            return (x < 0 || y < 0 || x >= tip.width() || y >= tip.height()) ? 0.f : float(tip.constScanLine(y)[x]) / 255.f;
        };
        const float top = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * fx;
        const float bottom = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * fx;
        return top + (bottom - top) * fy;
    }
    float at(const Dab& d, int px, int py) const
    {
        const double ox = px + 0.5 - d.x, oy = py + 0.5 - d.y;
        const double u = ox * cosA + oy * sinA;
        const double v = (-ox * sinA + oy * cosA) * invRoundness;
        float cov;
        if (!tip.isNull()) {
            if (std::abs(u) > radius + 1.0 || std::abs(v) > radius + 1.0)
                return 0.f;
            cov = tipAt(u, v);
        } else {
            const double dist = square ? std::max(std::abs(u), std::abs(v)) : std::sqrt(u * u + v * v);
            cov = std::clamp(float(radius - dist + 0.5), 0.f, 1.f); // borda suavizada (1 px)
            if (cov <= 0.f)
                return 0.f;
            if (hardness < 0.999f && dist > inner)
                cov *= 1.f - smoothstep01(float((dist - inner) / std::max(0.001f, radius - inner)));
        }
        if (cov <= 0.f)
            return 0.f;
        if (textured)
            cov *= 1.f - grain * paperNoiseScaled(px, py, grainScale);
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
    // fluxo < 1: os carimbos do mesmo traço se somam (o pigmento acumula); 1 = o maior vale (sem acúmulo)
    const bool accumulate = b.flow < 0.999f;
    const float flow = std::clamp(b.flow, 0.01f, 1.f);
    Extent touched;
    for (int y = area.top(); y <= area.bottom(); ++y) {
        uchar* row = mask.scanLine(y - maskOrigin.y());
        for (int x = area.left(); x <= area.right(); ++x) {
            const float cov = g.at(d, x, y);
            if (cov <= 0.f)
                continue;
            uchar& m = row[x - maskOrigin.x()];
            if (accumulate) {
                const float next = float(m) + (255.f - float(m)) * std::min(1.f, cov) * flow;
                const uchar v = uchar(std::clamp(int(std::lround(next)), 0, 255));
                if (v == m)
                    continue;
                m = v;
            } else {
                const uchar v = uchar(std::lround(std::min(1.f, cov) * 255.f));
                if (v > m)
                    m = v;
            }
            touched.add(x, y);
        }
    }
    return touched.rect();
}

QRect fillBlob(QImage& mask, QPoint maskOrigin, const Stroke& stroke)
{
    if (stroke.points.size() < 3)
        return {};
    QPainterPath path;
    path.setFillRule(Qt::WindingFill); // laços dentro do traço também enchem
    path.moveTo(stroke.points.first().x, stroke.points.first().y);
    for (qsizetype i = 1; i < stroke.points.size(); ++i)
        path.lineTo(stroke.points[i].x, stroke.points[i].y);
    path.closeSubpath();
    const QRect area = path.boundingRect().toAlignedRect().adjusted(-1, -1, 1, 1).intersected(QRect(maskOrigin, mask.size()));
    if (area.isEmpty())
        return {};
    QImage fill(area.size(), QImage::Format_ARGB32_Premultiplied);
    fill.fill(Qt::transparent);
    {
        QPainter p(&fill);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(-area.topLeft());
        p.fillPath(path, Qt::black);
    }
    Extent touched; // a opacidade do traço entra na composição, como no corpo
    for (int y = area.top(); y <= area.bottom(); ++y) {
        const QRgb* src = reinterpret_cast<const QRgb*>(fill.constScanLine(y - area.top()));
        uchar* row = mask.scanLine(y - maskOrigin.y());
        for (int x = area.left(); x <= area.right(); ++x) {
            const uchar v = uchar(qAlpha(src[x - area.left()]));
            if (v == 0)
                continue;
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
    const double total = stroke.brush.taperEnd > 0.f ? DabWalker::strokeLength(stroke.points) : -1.0;
    DabWalker walker(stroke.brush, total);
    for (const StrokePoint& p : stroke.points)
        walker.add(p, [&](const Dab& d) { touched |= stamp(mask, maskOrigin, stroke.brush, d); });
    if (stroke.brush.blob)
        touched |= fillBlob(mask, maskOrigin, stroke);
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
