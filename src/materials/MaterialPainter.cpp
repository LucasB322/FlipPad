#include "materials/MaterialPainter.h"

#include <algorithm>
#include <cmath>

#include <QPainter>
#include <QPainterPath>

namespace flippad::materials {

namespace {

constexpr double kPi = 3.14159265358979323846;
// a mesma convenção das peças da interface: a luz vem do alto à esquerda; a lateral aparece embaixo e à direita
constexpr float kLightX = 0.55f, kLightY = 0.66f;
constexpr float kWallX = 0.30f, kWallY = 0.85f;
constexpr float kThrowX = 0.42f, kThrowY = 0.62f;
const Shade kShadowInk{46.f, 28.f, 12.f};

quint32 scramble(quint32 h)
{
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

float smooth01(float t)
{
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

inline int floorDiv(int v, int d) { return v >= 0 ? v / d : -((-v + d - 1) / d); }

quint64 tileKey(int tx, int ty) { return (quint64(quint32(tx)) << 32) | quint64(quint32(ty)); }

} // namespace

// ------------------------------------------------------------------------------------------------- superfície
Surface::Surface(const MaterialSettings& settings, const QColor& color)
    : s_(settings)
    , material_(find(settings.id))
{
    if (!material_)
        return;
    tile_ = tile(*material_);
    const quint32 h = scramble(s_.seed * 0x9e3779b1u + 0x51u), h2 = scramble(h + 0x7f4a7c15u);
    const float tone = s_.variation * 0.16f * (float(h2 & 0xffff) / 32767.5f - 1.f); // cada traço, uma folha um pouco diferente
    base_ = lit({float(color.red()), float(color.green()), float(color.blue())}, tone);
    ox_ = double(h & 511u);
    oy_ = double((h >> 9) & 511u);
    const double scale = std::clamp(s_.scale, MaterialSettings::kMinScale, MaterialSettings::kMaxScale);
    const double a = s_.angle * kPi / 180.0;
    inv_ = 1.0 / scale;
    cos_ = std::cos(a);
    sin_ = std::sin(a);
    straight_ = std::abs(scale - 1.0) < 1e-4 && std::abs(s_.angle) < 1e-3;
}

Shade Surface::lit(const Shade& c, float v)
{
    if (v >= 0) {
        const auto up = [v](float x) { return std::min(255.f, x + (255.f - x) * 0.36f * v + x * 0.24f * v); };
        return {up(c.r), up(c.g), up(c.b)};
    }
    const float k = std::max(0.f, 1.f + v);
    return {c.r * k, c.g * k, c.b * k};
}

Shade Surface::mix(const Shade& a, const Shade& b, float t)
{
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

inline Shade Surface::shaded(const Shade& color, float tone, float grain, float fiber, float sx, float sy, float cx, float cy) const
{
    constexpr float k = 1.f / 127.f;
    const float relief = (sx * kLightX + sy * kLightY) * k, crease = (cx * kLightX + cy * kLightY) * k;
    const float v = s_.texture * 0.34f * tone * k + s_.grain * 0.17f * grain * k + s_.relief * 0.52f * relief + s_.crease * 0.62f * crease;
    Shade c = lit(color, v);
    const float f = s_.fibers * fiber * k;
    if (f > 0.f)
        c = mix(c, {255.f, 252.f, 244.f}, f * 0.42f);
    else if (f < 0.f)
        c = lit(c, f * 0.55f);
    return c;
}

Shade Surface::pixel(int x, int y) const
{
    if (!straight_)
        return tint(base_, x, y);
    const Texel& t = tile_->at(x + int(ox_), y + int(oy_));
    return shaded(base_, t.tone, t.grain, t.fiber, t.slopeX, t.slopeY, t.creaseX, t.creaseY);
}

Shade Surface::tint(const Shade& color, double x, double y) const
{
    float tone, grain, fiber, sx, sy, cx, cy;
    if (straight_) {
        const Texel& t = tile_->at(int(std::floor(x + ox_)), int(std::floor(y + oy_)));
        tone = t.tone, grain = t.grain, fiber = t.fiber, sx = t.slopeX, sy = t.slopeY, cx = t.creaseX, cy = t.creaseY;
    } else { // girada e ampliada: média dos quatro vizinhos; a inclinação gira de volta para a luz não girar junto
        const double u = (x * cos_ + y * sin_) * inv_ + ox_, v = (-x * sin_ + y * cos_) * inv_ + oy_;
        const int iu = int(std::floor(u)), iv = int(std::floor(v));
        const float fu = float(u - iu), fv = float(v - iv);
        const Texel &a = tile_->at(iu, iv), &b = tile_->at(iu + 1, iv), &c = tile_->at(iu, iv + 1), &d = tile_->at(iu + 1, iv + 1);
        const auto blend = [&](qint8 pa, qint8 pb, qint8 pc, qint8 pd) {
            const float top = pa + (pb - pa) * fu, bottom = pc + (pd - pc) * fu;
            return top + (bottom - top) * fv;
        };
        tone = blend(a.tone, b.tone, c.tone, d.tone);
        grain = blend(a.grain, b.grain, c.grain, d.grain);
        fiber = blend(a.fiber, b.fiber, c.fiber, d.fiber);
        const float rx = blend(a.slopeX, b.slopeX, c.slopeX, d.slopeX), ry = blend(a.slopeY, b.slopeY, c.slopeY, d.slopeY);
        const float kx = blend(a.creaseX, b.creaseX, c.creaseX, d.creaseX), ky = blend(a.creaseY, b.creaseY, c.creaseY, d.creaseY);
        const float co = float(cos_), si = float(sin_);
        sx = rx * co - ry * si;
        sy = rx * si + ry * co;
        cx = kx * co - ky * si;
        cy = kx * si + ky * co;
    }
    return shaded(color, tone, grain, fiber, sx, sy, cx, cy);
}


QImage sheet(const MaterialSettings& settings, const QColor& color, QSize size, QPointF from)
{
    const Surface s(settings, color);
    if (!s.isValid() || size.isEmpty())
        return {};
    QImage img(size, QImage::Format_RGB32);
    for (int y = 0; y < size.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < size.width(); ++x) {
            const Shade c = s.at(x + from.x(), y + from.y());
            row[x] = qRgb(int(c.r + 0.5f), int(c.g + 0.5f), int(c.b + 0.5f));
        }
    }
    return img;
}

// ------------------------------------------------------------------------------------------------- campo
StrokeField::Part& StrokeField::writable(int tx, int ty)
{
    Part& p = tiles_[tileKey(tx, ty)];
    if (p.depth.empty()) {
        p.depth.assign(size_t(kTile) * kTile, kEmpty);
        if (trail_)
            p.trail.resize(size_t(kTile) * kTile);
    }
    return p;
}

QRect StrokeField::touched(int tx, int ty) const
{
    const auto it = tiles_.constFind(tileKey(tx, ty));
    if (it == tiles_.constEnd() || it->right < it->left)
        return {};
    return QRect(QPoint(tx * kTile + it->left, ty * kTile + it->top), QPoint(tx * kTile + it->right, ty * kTile + it->bottom));
}

StrokeField::Trail StrokeField::trailAt(int x, int y) const
{
    const int tx = floorDiv(x, kTile), ty = floorDiv(y, kTile);
    const auto it = tiles_.constFind(tileKey(tx, ty));
    return it == tiles_.constEnd() || it->trail.empty() ? Trail{} : it->trail[size_t(y - ty * kTile) * kTile + size_t(x - tx * kTile)];
}

void StrokeField::copyDepths(const QRect& area, std::vector<qint16>* out) const
{
    out->assign(size_t(area.width()) * size_t(area.height()), kEmpty);
    for (int ty = floorDiv(area.top(), kTile); ty <= floorDiv(area.bottom(), kTile); ++ty)
        for (int tx = floorDiv(area.left(), kTile); tx <= floorDiv(area.right(), kTile); ++tx) {
            const auto it = tiles_.constFind(tileKey(tx, ty));
            if (it == tiles_.constEnd())
                continue;
            const QRect part = QRect(tx * kTile, ty * kTile, kTile, kTile).intersected(area);
            for (int y = part.top(); y <= part.bottom(); ++y) {
                const qint16* src = it->depth.data() + size_t(y - ty * kTile) * kTile + size_t(part.left() - tx * kTile);
                std::copy(src, src + part.width(), out->data() + (size_t(y - area.top()) * size_t(area.width()) + size_t(part.left() - area.left())));
            }
        }
}

namespace {
// Uma linha de um carimbo, em contas simples e sem desvios: o compilador faz de 4 a 8 pontos por vez.
struct DiscRow {
    float radius, half;        // meia largura e meia altura (iguais no disco)
    float ca, sa;              // giro
};
inline qint16 packed(float depth)
{
    const float v = std::clamp(depth * (1.f / StrokeField::kDepthUnit), -32000.f, 32000.f);
    return qint16(int(v + 32768.5f) - 32768); // arredonda para o mais próximo
}
void roundRow(qint16* out, int n, float ox, float oy, const DiscRow& d)
{
    const float yy = oy * oy;
    for (int i = 0; i < n; ++i) {
        const float x = ox + float(i);
        out[i] = packed(d.radius - std::sqrt(x * x + yy));
    }
}
void squareRow(qint16* out, int n, float ox, float oy, const DiscRow& d)
{
    for (int i = 0; i < n; ++i) {
        const float x = ox + float(i);
        const float du = std::abs(x * d.ca + oy * d.sa) - d.radius, dv = std::abs(oy * d.ca - x * d.sa) - d.half;
        const float px = std::max(du, 0.f), py = std::max(dv, 0.f);
        out[i] = packed(-std::sqrt(px * px + py * py) - std::min(std::max(du, dv), 0.f));
    }
}
void flatRow(qint16* out, int n, float ox, float oy, const DiscRow& d)
{
    // Ponta achatada: uma tira de pontas redondas. (A distância até uma elipse não tem conta curta, e as aproximações
    // erram longe da borda, justamente onde está a sombra; até a tira ela é exata.)
    const float length = d.radius - d.half;
    for (int i = 0; i < n; ++i) {
        const float x = ox + float(i);
        const float u = std::max(std::abs(x * d.ca + oy * d.sa) - length, 0.f), v = oy * d.ca - x * d.sa;
        out[i] = packed(d.half - std::sqrt(u * u + v * v));
    }
}
} // namespace

QRect StrokeField::stamp(const Disc& d, float reach)
{
    const double round = std::clamp(double(d.roundness), 0.05, 1.0);
    const double corner = d.square ? 1.4143 : 1.0;
    const double r = d.radius * corner + reach + 1.0;
    const QRect area(QPoint(int(std::floor(d.x - r)), int(std::floor(d.y - r))), QPoint(int(std::ceil(d.x + r)), int(std::ceil(d.y + r))));
    const DiscRow shape{d.radius, float(d.radius * round), float(std::cos(double(d.angle))), float(std::sin(double(d.angle)))};
    const auto rowOf = d.square ? squareRow : round > 0.999 ? roundRow : flatRow;
    const double cd = std::cos(d.direction), sd = std::sin(d.direction);
    const quint16 radius = quint16(std::clamp(int(std::lround(d.radius / kDepthUnit)), 0, 65000));
    qint16 fresh[kTile];
    for (int ty = floorDiv(area.top(), kTile); ty <= floorDiv(area.bottom(), kTile); ++ty)
        for (int tx = floorDiv(area.left(), kTile); tx <= floorDiv(area.right(), kTile); ++tx) {
            const int left = tx * kTile, top = ty * kTile;
            Part* part = nullptr; // só existe se algum ponto dele for tocado
            for (int y = std::max(top, area.top()); y <= std::min(top + kTile - 1, area.bottom()); ++y) {
                const double oy = y + 0.5 - d.y;
                const double span = r * r - oy * oy; // nesta linha, só o que fica a menos de `r` do centro
                if (span <= 0)
                    continue;
                const double wide = std::sqrt(span);
                const int x0 = std::max(left, int(std::ceil(d.x - wide - 0.5))), x1 = std::min(left + kTile - 1, int(std::floor(d.x + wide - 0.5)));
                if (x1 < x0)
                    continue;
                if (!part)
                    part = &writable(tx, ty);
                part->touch(x0 - left, x1 - left, y - top);
                const int n = x1 - x0 + 1;
                rowOf(fresh, n, float(x0 + 0.5 - d.x), float(oy), shape);
                const size_t at = size_t(y - top) * kTile + size_t(x0 - left);
                qint16* depth = part->depth.data() + at;
                if (!trail_) {
                    for (int i = 0; i < n; ++i)
                        depth[i] = std::max(depth[i], fresh[i]);
                    continue;
                }
                Trail* trail = part->trail.data() + at;
                const double ox0 = x0 + 0.5 - d.x;
                for (int i = 0; i < n; ++i) {
                    if (fresh[i] <= depth[i])
                        continue;
                    depth[i] = fresh[i];
                    const double ox = ox0 + i;
                    const double s = (d.travelled + ox * cd + oy * sd) * (1.0 / double(kAlongUnit));
                    const int whole = int(s);
                    trail[i].along = quint16((whole - (s < whole)) & 0xffff); // (parte inteira, para baixo)
                    trail[i].across = packed(float(oy * cd - ox * sd));
                    trail[i].radius = radius;
                }
            }
        }
    return area;
}

namespace {
// Distância exata (ao quadrado) até o ponto mais próximo com valor 0, em uma dimensão (Felzenszwalb e Huttenlocher).
void squaredDistance1d(const std::vector<float>& f, int n, std::vector<float>& d, std::vector<int>& v, std::vector<float>& z)
{
    int k = 0;
    v[0] = 0;
    z[0] = -1e20f;
    z[1] = 1e20f;
    for (int q = 1; q < n; ++q) {
        float s;
        do {
            const int r = v[size_t(k)];
            s = ((f[size_t(q)] + float(q) * q) - (f[size_t(r)] + float(r) * r)) / float(2 * q - 2 * r);
        } while (s <= z[size_t(k)] && --k >= 0);
        ++k;
        v[size_t(k)] = q;
        z[size_t(k)] = s;
        z[size_t(k) + 1] = 1e20f;
    }
    k = 0;
    for (int q = 0; q < n; ++q) {
        while (z[size_t(k) + 1] < q)
            ++k;
        const int r = v[size_t(k)];
        d[size_t(q)] = float(q - r) * (q - r) + f[size_t(r)];
    }
}
} // namespace

QRect StrokeField::fillShape(const QPolygonF& outline, float radius, float reach)
{
    if (outline.size() < 3)
        return {};
    QPainterPath path;
    path.setFillRule(Qt::WindingFill); // laços dentro do contorno também enchem
    path.addPolygon(outline);
    path.closeSubpath();
    const QRect shape = path.boundingRect().toAlignedRect();
    if (shape.isEmpty())
        return {};
    // a borda da peça é a da UNIÃO do caminho com o miolo: junta os dois e mede a distância de dentro até fora
    const int rim = int(std::ceil(std::max(0.f, radius))) + 2; // sempre há "fora" em volta: é dele que se mede
    const QRect area = shape.adjusted(-rim, -rim, rim, rim);
    const int w = area.width(), h = area.height();
    QImage inside(area.size(), QImage::Format_ARGB32_Premultiplied);
    inside.fill(Qt::transparent);
    {
        QPainter p(&inside); // sem suavizar: o miolo encosta no caminho, que já dá a borda lisa
        p.translate(-area.topLeft());
        p.fillPath(path, Qt::black);
    }
    std::vector<qint16> now;
    copyDepths(area, &now);
    constexpr float kFar = 1e12f;
    std::vector<float> dist(size_t(w) * h);
    for (int y = 0; y < h; ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(inside.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const size_t i = size_t(y) * w + x;
            dist[i] = (qAlpha(row[x]) > 0 || now[i] > 0) ? kFar : 0.f;
        }
    }
    const int longest = std::max(w, h);
    std::vector<float> f(size_t(longest) + 1), d(size_t(longest) + 1), z(size_t(longest) + 2);
    std::vector<int> v(size_t(longest) + 1);
    for (int x = 0; x < w; ++x) {
        for (int y = 0; y < h; ++y)
            f[size_t(y)] = dist[size_t(y) * w + x];
        squaredDistance1d(f, h, d, v, z);
        for (int y = 0; y < h; ++y)
            dist[size_t(y) * w + x] = d[size_t(y)];
    }
    for (int y = 0; y < h; ++y) {
        std::copy(dist.begin() + size_t(y) * w, dist.begin() + size_t(y + 1) * w, f.begin());
        squaredDistance1d(f, w, d, v, z);
        for (int x = 0; x < w; ++x) {
            const QRgb* row = reinterpret_cast<const QRgb*>(inside.constScanLine(y));
            if (qAlpha(row[x]) == 0 || d[size_t(x)] <= 0)
                continue;
            const qint16 q = packed(std::sqrt(std::min(d[size_t(x)], 1e8f)) - 0.5f);
            const int px = area.left() + x, py = area.top() + y;
            const int tx = floorDiv(px, kTile), ty = floorDiv(py, kTile);
            Part& part = writable(tx, ty);
            part.touch(px - tx * kTile, px - tx * kTile, py - ty * kTile);
            qint16& depth = part.depth[size_t(py - ty * kTile) * kTile + size_t(px - tx * kTile)];
            depth = std::max(depth, q);
        }
    }
    const int m = int(std::ceil(reach)) + 1;
    return area.adjusted(-m, -m, m, m);
}

// ------------------------------------------------------------------------------------------------- a peça
Piece::Metrics Piece::measure(const Material& m, const MaterialSettings& s, float width)
{
    Metrics k;
    k.wide = m.solid ? 1.f : std::clamp(width / 26.f, 0.12f, 1.f); // traço fino: tudo proporcionalmente menor
    k.edge = float(m.edgeReach) * std::clamp(s.edge, 0.f, 1.f) * k.wide;
    k.thickness = float(m.thickness) * std::clamp(s.relief, 0.f, 1.f) * k.wide;
    k.shadow = std::clamp(s.shadow, 0.f, 1.f);
    k.lift = (2.2f + 6.5f * k.shadow) * k.wide;
    k.blur = (1.6f + 5.0f * k.shadow) * std::max(0.35f, k.wide);
    return k;
}

float Piece::reach(const MaterialSettings& s, float width)
{
    const Material* m = find(s.id);
    if (!m)
        return 0.f;
    const Metrics k = measure(*m, s, width);
    const float shadow = k.shadow > 0.f ? k.lift * 0.75f + k.blur : 0.f;
    return std::ceil(k.edge + k.thickness * 0.91f + shadow + 1.5f);
}

Piece::Piece(const MaterialSettings& settings, const QColor& color, float width, QPointF anchor, float opacity, bool erase)
    : surface_(settings, color)
    , noise_(edgeNoise())
    , width_(width)
    , opacity_(std::clamp(opacity, 0.f, 1.f))
    , anchor_(std::floor(anchor.x()), std::floor(anchor.y()))
    , erase_(erase)
{
    if (!surface_.isValid())
        return;
    m_ = measure(surface_.material(), settings, width);
    reach_ = reach(settings, width);
    const quint32 h = scramble(settings.seed + 0xa511u);
    noiseX_ = int(h & 511u) - int(anchor_.x());
    noiseY_ = int((h >> 9) & 511u) - int(anchor_.y());
}

Piece::Shift::Shift(float dx, float dy, int stride)
{
    const float wholeX = std::floor(dx), wholeY = std::floor(dy);
    step = int(wholeY) * stride + int(wholeX);
    fx = dx - wholeX;
    fy = dy - wholeY;
}

// A cor da face perto da borda: a quina iluminada, o rasgo, as camadas, a lateral à mostra.
Shade Piece::faceAt(const Look& look, const StrokeField& field, int x, int y, float e, const float* around, int stride) const
{
    const Material& mat = look.mat;
    const MaterialSettings& s = look.s;
    const Shade& core = look.core;
    const int layers = look.layers;
    const float layerStep = look.layerStep;
    Shade c = surface_.pixel(x - int(anchor_.x()), y - int(anchor_.y()));
    // para onde a borda está virada: a de cima e da esquerda pega luz
    const float gx = around[1] - around[-1], gy = around[stride] - around[-stride];
    const float len = std::sqrt(gx * gx + gy * gy);
    const float facing = len > 1e-3f && len < 100.f ? (gx * kLightX + gy * kLightY) / len : 0.f;
    const auto rim = [](float inside, float width) { return std::exp(-std::max(0.f, inside) / width); };
    switch (mat.edge) {
    case EdgeKind::Torn: { // o miolo claro aparece onde a face impressa ficou presa na outra parte
        const Texel& n = noise_->at(x + noiseY_ + 211, y + noiseX_ + 97);
        const float band = std::max(0.f, (2.6f + 3.4f * n.tone / 96.f + 1.5f * n.grain / 96.f)) * std::clamp(s.edge * 1.5f, 0.f, 1.f) * m_.wide * 1.35f;
        if (band > 0.2f) {
            const float bare = std::clamp(band - e + 0.5f, 0.f, 1.f);
            if (bare > 0.f) {
                const Texel& f = noise_->at(x * 2 + noiseX_, y * 2 + noiseY_);
                c = Surface::mix(c, Surface::lit(core, 0.10f * f.fiber / 96.f - 0.05f), bare * 0.94f);
            } else {
                c = Surface::lit(c, 0.20f * s.relief * facing * rim(e - band, 1.0f)); // a beirada da camada de cima
            }
        }
        return Surface::lit(c, 0.10f * s.relief * facing * rim(e, 1.2f));
    }
    case EdgeKind::Section: { // capa, onda, capa: a lateral do papelão seguindo o traço
        const Shade face = surface_.base();
        const StrokeField::Trail p = field.trailAt(x, y);
        const float across = p.across * StrokeField::kDepthUnit, half = std::max(1.f, p.radius * StrokeField::kDepthUnit);
        const float along = p.along * StrokeField::kAlongUnit;
        const float cap = std::max(1.1f, half * 0.17f), inner = std::max(0.5f, half - cap);
        if (std::abs(across) >= inner || half <= 2.6f)
            return Surface::lit(c, 0.12f + 0.12f * s.relief * facing);
        // a volta do contador do caminho (8192 px) cai num número inteiro de ondas: sem emenda
        const float waves = std::max(1.f, std::round(8192.f / std::max(5.f, half * 2.3f * s.scale)));
        const float period = 8192.f / waves, phase = along / period * float(2 * kPi);
        const float slope = inner * float(2 * kPi) / period * std::cos(phase);
        const float gap = std::abs(across - inner * 0.90f * std::sin(phase)) / std::sqrt(1.f + slope * slope);
        const float paper = std::clamp(std::max(0.85f, half * 0.105f) - gap + 0.5f, 0.f, 1.f);
        const Shade hole = Surface::lit(face, -0.60f - 0.10f * across / inner);
        return Surface::mix(hole, Surface::lit(c, 0.10f), paper);
    }
    case EdgeKind::Layered: { // cada camada é menor que a de baixo e faz sombra nela
        int level = 0; // 0 = a de baixo
        float inside = e;
        for (int k = 1; k < layers; ++k) {
            const Texel& n = noise_->at(x + noiseX_ + 61 * k, y + noiseY_ + 143 * k);
            const float line = layerStep * float(k) + m_.edge * 0.55f * n.tone / 96.f;
            if (e < line)
                break;
            level = k;
            inside = e - line;
        }
        const float down = float(layers - 1 - level);
        c = Surface::lit(c, -0.17f * down);
        if (level + 1 < layers) { // a sombra da camada de cima, jogada para baixo e para a direita
            const float above = look.dropShift.of(around, stride) - layerStep * float(level + 1);
            c = Surface::lit(c, -0.42f * s.relief * smooth01((above + look.drop * 0.7f) / (look.drop * 1.4f)));
        }
        return Surface::lit(c, 0.34f * s.relief * facing * rim(inside, 1.0f));
    }
    case EdgeKind::Corrugated:
    case EdgeKind::Cut:
        break;
    }
    const float k = rim(e, 1.15f);
    if (mat.wallShade > 0.80 && k > 0.02f) // cartolina tingida: o miolo mais claro na quina
        c = Surface::mix(c, core, 0.42f * k * s.relief);
    return Surface::lit(c, (facing > 0 ? 0.42f : 0.26f) * s.relief * facing * k);
}

void Piece::compose(QImage& dst, QPoint dstOrigin, const QImage& base, QPoint baseOrigin, const StrokeField& field, const QRect& region) const
{
    const QRect area = region.intersected(QRect(dstOrigin, dst.size()));
    if (area.isEmpty() || !isValid())
        return;
    Canvas c;
    c.inPlace = &dst == &base;
    c.out = dst.bits();
    c.outStride = dst.bytesPerLine();
    c.outOrigin = dstOrigin;
    c.in = c.inPlace ? c.out : base.constBits();
    c.inStride = base.bytesPerLine();
    c.inRect = QRect(baseOrigin, base.size());
    // ladrilho por ladrilho do campo: onde nenhum carimbo chegou perto não há o que pintar
    constexpr int kTile = StrokeField::kTile;
    for (int ty = floorDiv(area.top(), kTile); ty <= floorDiv(area.bottom(), kTile); ++ty)
        for (int tx = floorDiv(area.left(), kTile); tx <= floorDiv(area.right(), kTile); ++tx) {
            const QRect part = QRect(tx * kTile, ty * kTile, kTile, kTile).intersected(area);
            const QRect piece = field.touched(tx, ty).intersected(part);
            if (!c.inPlace) // ao vivo: onde o traço não está (ou deixou de estar), fica o que havia embaixo
                for (int y = part.top(); y <= part.bottom(); ++y) {
                    const Canvas::Row row = c.row(y);
                    const bool crossing = !piece.isEmpty() && y >= piece.top() && y <= piece.bottom();
                    for (int x = part.left(); x <= (crossing ? piece.left() - 1 : part.right()); ++x)
                        row.out[x] = row.under(x);
                    for (int x = crossing ? piece.right() + 1 : part.right() + 1; x <= part.right(); ++x)
                        row.out[x] = row.under(x);
                }
            if (!piece.isEmpty())
                composePart(c, field, piece);
        }
}

void Piece::composePart(const Canvas& canvas, const StrokeField& field, const QRect& area) const
{
    const Material& mat = surface_.material();
    const MaterialSettings& s = surface_.settings();
    const float t = erase_ ? 0.f : m_.thickness;
    const float shx = kWallX * t + kThrowX * m_.lift, shy = kWallY * t + kThrowY * m_.lift;
    const bool shadow = !erase_ && m_.shadow > 0.f;
    const bool torn = mat.edge == EdgeKind::Torn, layered = mat.edge == EdgeKind::Layered, section = mat.edge == EdgeKind::Section;
    const int layers = layered ? std::clamp(s.layers, 1, MaterialSettings::kMaxLayers) : 1;
    const float layerStep = layers > 1 ? std::clamp(width_ * 0.5f * 0.62f / float(layers - 1), 1.6f, 13.f) : 0.f;
    const float drop = std::max(0.8f, layerStep * 0.42f);
    // os vizinhos consultados ficam para cima e para a esquerda (de onde vêm a lateral e a sombra), mais 1 px em volta
    const float awayX = std::max({kWallX * t, shadow ? shx : 0.f, layers > 1 ? drop * 0.55f : 0.f});
    const float awayY = std::max({kWallY * t, shadow ? shy : 0.f, layers > 1 ? drop * 0.80f : 0.f});
    const int left = int(std::ceil(awayX)) + 3, up = int(std::ceil(awayY)) + 3;
    const QRect wide = area.adjusted(-left, -up, 3, 3);
    static thread_local std::vector<qint16> stored; // (a mesma linha pinta milhares de pedaços)
    static thread_local std::vector<float> depth;
    field.copyDepths(wide, &stored);
    const int ww = wide.width(), wh = wide.height();
    constexpr float kOutside = -1000.f;
    depth.resize(size_t(ww) * wh);
    const float low = torn ? 0.60f : 0.80f, high = torn ? 0.30f : 0.20f, thread = torn ? 0.10f : 0.f;
    // daqui para dentro nada depende da borda: só a superfície (a lateral à mostra vai até o meio)
    const float plain = section ? 1e9f : layered ? layerStep * float(layers - 1) + m_.edge + 8.f : torn ? 15.f : 9.f;
    const bool rough = m_.edge > 0.05f;
    for (int y = 0; y < wh; ++y) {
        const int ny = y + wide.top() + noiseY_;
        const qint16* from = &stored[size_t(y) * ww];
        float* to = &depth[size_t(y) * ww];
        for (int x = 0; x < ww; ++x)
            to[x] = from[x] == StrokeField::kEmpty ? kOutside : float(from[x]) * StrokeField::kDepthUnit;
        if (!rough)
            continue;
        const float near = plain + m_.edge + 2.f;
        for (int x = 0; x < ww; ++x) {
            if (to[x] >= near || to[x] == kOutside)
                continue; // a borda sai do lugar: recorte à mão (ondulação larga) ou rasgo (tremor fino)
            const Texel& n = noise_->at(x + wide.left() + noiseX_, ny);
            // (nunca mais que `edge`: é com esse limite que se sabe até onde uma mudança no campo chega)
            to[x] += m_.edge * std::clamp((low * n.tone + high * n.grain + thread * n.fiber) * (1.f / 96.f), -1.f, 1.f);
        }
    }
    const auto channel = [](float v) { return v <= 0.f ? 0 : v >= 255.f ? 255 : int(v + 0.5f); };
    constexpr int kMaxSteps = 12; // a lateral mais grossa (10 px) pede 8
    const int steps = std::clamp(int(std::ceil(t / 1.3f)), 1, kMaxSteps);
    Shift wallShift[kMaxSteps + 1];
    for (int k = 1; k <= steps; ++k)
        wallShift[k] = Shift(-kWallX * t * (float(k) / float(steps)), -kWallY * t * (float(k) / float(steps)), ww);
    const Shift shadowShift(-shx, -shy, ww);
    const Shade face = surface_.base();
    const Shade wall = Surface::lit(face, float(mat.wallShade) - 1.f);
    const Shade core = mat.thickCore ? Surface::mix(face, {232.f, 205.f, 160.f}, 0.62f) : Surface::mix(face, {255.f, 252.f, 246.f}, 0.80f);
    const Look look{mat, s, core, layers, layerStep, drop, Shift(-drop * 0.55f, -drop * 0.80f, ww)};
    const float body = 1.f - float(mat.translucent);
    const int anchorX = int(anchor_.x()), anchorY = int(anchor_.y());
    const float beyond = -reach_ - 1.f;

    for (int y = area.top(); y <= area.bottom(); ++y) {
        const float* depthRow = &depth[size_t(y - wide.top()) * ww] - wide.left(); // (com o x do quadro)
        const Canvas::Row row = canvas.row(y);
        for (int x = area.left(); x <= area.right(); ++x) {
            const float* here = depthRow + x;
            const float e = *here;
            QRgb& pixel = row.out[x];
            const QRgb under = row.under(x);
            if (e < beyond) { // nem a sombra chega
                pixel = under;
                continue;
            }
            const float cover = std::clamp(e + 0.5f, 0.f, 1.f);
            if (erase_) {
                const float k = 1.f - cover * opacity_;
                pixel = cover <= 0.f ? under
                                     : qRgba(channel(float(qRed(under)) * k), channel(float(qGreen(under)) * k), channel(float(qBlue(under)) * k),
                                             channel(float(qAlpha(under)) * k));
                continue;
            }
            // a peça montada de baixo para cima, em alfa pré-multiplicado: sombra, lateral e face
            float r = 0, g = 0, b = 0, a = 0;
            if (e >= plain) { // o miolo: quase todos os pontos de um traço grosso
                const Shade c = surface_.pixel(x - anchorX, y - anchorY);
                r = c.r * body, g = c.g * body, b = c.b * body, a = body;
            } else {
                const auto over = [&](const Shade& c, float alpha) {
                    const float k = 1.f - alpha;
                    r = c.r * alpha + r * k;
                    g = c.g * alpha + g * k;
                    b = c.b * alpha + b * k;
                    a = alpha + a * k;
                };
                if (shadow && cover < 1.f) {
                    const float k = smooth01((shadowShift.of(here, ww) + m_.blur) / (2.f * m_.blur));
                    const float contact = smooth01((wallShift[steps].of(here, ww) + 2.2f) / 3.f); // rente à peça
                    const float alpha = m_.shadow * std::max(0.46f * k, 0.30f * contact);
                    if (alpha > 0.003f)
                        over(kShadowInk, alpha);
                }
                if (t > 0.35f && cover < 1.f) { // a lateral: a sombra da face arrastada até a espessura
                    float best = 0.f, level = 1.f;
                    for (int k = 1; k <= steps; ++k) {
                        const float c = std::clamp(wallShift[k].of(here, ww) + 0.5f, 0.f, 1.f);
                        if (c > best) {
                            if (best < 0.5f)
                                level = float(k) / float(steps);
                            best = c;
                            if (c >= 1.f)
                                break;
                        }
                    }
                    if (best > 0.f) {
                        Shade side = Surface::lit(wall, 0.10f - 0.22f * level); // mais escura perto da mesa
                        if (mat.edge == EdgeKind::Corrugated && t > 2.2f) {     // capa, onda e capa
                            const float period = std::max(4.5f, 0.95f * float(mat.thickness));
                            const float u = (float(x - anchorX) * 0.92f + float(y - anchorY) * 0.40f) / period * float(2 * kPi); // anda com a peça
                            const float liner = 0.20f;
                            if (level > liner && level < 1.f - liner * 0.8f) {
                                const float mid = (level - liner) / (1.f - 1.8f * liner);
                                const float gap = std::abs(mid - (0.5f + 0.5f * std::sin(u)));
                                side = Surface::lit(side, gap < 0.30f ? 0.16f : -0.42f);
                            } else {
                                side = Surface::lit(side, 0.18f);
                            }
                        }
                        over(side, best);
                    }
                }
                if (cover > 0.f)
                    over(faceAt(look, field, x, y, e, here, ww), cover * body);
            }
            if (a <= 0.f) {
                pixel = under;
                continue;
            }
            const float k = 1.f - a * opacity_;
            const int alpha = channel(a * 255.f * opacity_ + float(qAlpha(under)) * k);
            pixel = qRgba(std::min(alpha, channel(r * opacity_ + float(qRed(under)) * k)), std::min(alpha, channel(g * opacity_ + float(qGreen(under)) * k)),
                          std::min(alpha, channel(b * opacity_ + float(qBlue(under)) * k)), alpha);
        }
    }
}

} // namespace flippad::materials
