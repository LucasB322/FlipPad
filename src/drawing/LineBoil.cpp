#include "drawing/LineBoil.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace flippad::boil {

namespace {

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

quint32 bits(float f)
{
    quint32 u;
    std::memcpy(&u, &f, sizeof u);
    return u;
}

double rand01(quint32 seed, quint32 k)
{
    return double(hash3(seed, k, 0x3c6ef372u) & 0xffffffu) / double(0x1000000);
}

double fade(double t)
{
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); // quíntica: sem quinas na passagem entre células
}

double lattice(quint32 seed, int x, int y)
{
    return double(hash3(seed, quint32(x), quint32(y)) & 0xffffu) / 65535.0;
}

// ruído de valor 2D, 0..1, suave
double noise2(quint32 seed, double x, double y)
{
    const double fx = std::floor(x), fy = std::floor(y);
    const int ix = int(fx), iy = int(fy);
    const double tx = fade(x - fx), ty = fade(y - fy);
    const double a = lattice(seed, ix, iy), b = lattice(seed, ix + 1, iy);
    const double c = lattice(seed, ix, iy + 1), d = lattice(seed, ix + 1, iy + 1);
    const double top = a + (b - a) * tx, bottom = c + (d - c) * tx;
    return top + (bottom - top) * ty;
}

// ruído de valor 1D, -1..1
double noise1(quint32 seed, double x)
{
    const double fx = std::floor(x);
    const int ix = int(fx);
    const double t = fade(x - fx);
    const double a = lattice(seed, ix, 0x2b), b = lattice(seed, ix + 1, 0x2b);
    return (a + (b - a) * t) * 2.0 - 1.0;
}

double smoothstep(double t)
{
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

float clamp01(float v)
{
    return std::clamp(v, 0.f, 1.f);
}

float positionAmplitude(const StrokeAnimation& a, float width)
{
    const float w = std::max(0.5f, width);
    return std::min(24.f, clamp01(a.amount) * clamp01(a.position) * (2.f + 0.35f * w)) * (1.f - 0.6f * clamp01(a.stability));
}

float edgeAmplitude(const StrokeAnimation& a, float width)
{
    const float w = std::max(0.5f, width);
    return std::min(8.f, clamp01(a.amount) * clamp01(a.edge) * (0.8f + 0.15f * w));
}

quint64 mix(quint64 h, quint64 v)
{
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    return h;
}

quint64 paramsHash(const StrokeAnimation& a)
{
    quint64 h = quint64(a.mode) + 1;
    for (float f : {a.amount, a.line, a.position, a.edge, a.randomness, a.stability, a.speed})
        h = mix(h, bits(f));
    h = mix(h, quint64(a.every));
    return mix(h, a.seed);
}

} // namespace

Phase phaseAt(const StrokeAnimation& a, int frameIndex)
{
    return a.phaseAt(frameIndex);
}

quint64 variantKey(const StrokeAnimation& a, int frameIndex)
{
    if (a.isStatic())
        return 0;
    const Phase p = phaseAt(a, frameIndex);
    quint64 h = paramsHash(a);
    h = mix(h, p.variant);
    h = mix(h, p.next);
    return mix(h, quint64(std::lround(p.blend * 4096.f)));
}

quint64 variantKey(const QList<StrokeAnimation>& animations, int frameIndex)
{
    quint64 h = 0x51ed2701u;
    for (const StrokeAnimation& a : animations)
        h = mix(h, variantKey(a, frameIndex));
    return h;
}

bool animates(const Stroke& s)
{
    return s.isAnimated();
}

QPointF fieldAt(const StrokeAnimation& a, const Phase& phase, double x, double y, float width)
{
    const double amp = positionAmplitude(a, width);
    if (amp <= 0.0)
        return {};
    const auto one = [&](quint32 variant) {
        const quint32 s = hash3(a.seed, variant, 0x51ed27u);
        const double fx = x / 56.0, fy = y / 56.0; // curvas de ~1 dedo no quadro: o desenho "respira" sem se desmanchar
        const double dx = noise2(s, fx, fy) * 2.0 - 1.0;
        const double dy = noise2(s ^ 0x68e31da4u, fx + 17.3, fy - 9.1) * 2.0 - 1.0;
        const double shift = 0.35 * (1.0 - clamp01(a.stability)); // o desenho inteiro desloca um pouco (redesenho)
        double vx = dx * 0.85 + (rand01(s, 1) * 2.0 - 1.0) * shift;
        double vy = dy * 0.85 + (rand01(s, 2) * 2.0 - 1.0) * shift;
        const double len = std::hypot(vx, vy);
        if (len > 1.0) {
            vx /= len;
            vy /= len;
        }
        return QPointF(vx * amp, vy * amp);
    };
    const QPointF d = one(phase.variant);
    if (phase.blend <= 0.f)
        return d;
    return d + (one(phase.next) - d) * double(phase.blend);
}

Stroke animate(const Stroke& stroke, int frameIndex)
{
    if (!animates(stroke))
        return stroke;
    const StrokeAnimation& a = stroke.brush.animation;
    const Phase phase = phaseAt(a, frameIndex);
    const float width = stroke.brush.width;
    // pontos mais densos (a cada ~2,5 px): o tremor fino das bordas precisa de pontos para aparecer
    QList<StrokePoint> pts;
    pts.reserve(stroke.points.size() * 2);
    for (qsizetype i = 0; i < stroke.points.size(); ++i) {
        const StrokePoint& p = stroke.points[i];
        if (i > 0) {
            const StrokePoint& q = stroke.points[i - 1];
            const double d = std::hypot(double(p.x) - q.x, double(p.y) - q.y);
            const int pieces = std::min(64, int(std::ceil(d / 2.5)));
            for (int k = 1; k < pieces; ++k) {
                const float t = float(k) / float(pieces);
                pts.append(StrokePoint{q.x + (p.x - q.x) * t, q.y + (p.y - q.y) * t, q.pressure + (p.pressure - q.pressure) * t,
                                       q.tiltX + (p.tiltX - q.tiltX) * t, q.tiltY + (p.tiltY - q.tiltY) * t});
            }
        }
        pts.append(p);
    }
    const qsizetype n = pts.size();
    std::vector<double> arc(size_t(n), 0.0);
    for (qsizetype i = 1; i < n; ++i)
        arc[size_t(i)] = arc[size_t(i - 1)] + std::hypot(double(pts[i].x) - pts[i - 1].x, double(pts[i].y) - pts[i - 1].y);
    const double total = arc.back();
    const StrokePoint& first = stroke.points.first();
    const quint32 strokeSeed = hash3(bits(first.x), bits(first.y), a.seed);
    const double edgeAmp = edgeAmplitude(a, width);
    const double lineAmp = 0.35 * clamp01(a.amount) * clamp01(a.line);
    const double endLen = std::min(30.0, total * 0.5);
    const double stability = clamp01(a.stability);
    const auto blended = [&](auto&& f) {
        const double v = f(phase.variant);
        return phase.blend > 0.f ? v + (f(phase.next) - v) * double(phase.blend) : v;
    };
    for (qsizetype i = 0; i < n; ++i) {
        StrokePoint& p = pts[i];
        const double s = arc[size_t(i)];
        const QPointF base = fieldAt(a, phase, p.x, p.y, width);
        const StrokePoint& prev = pts[std::max<qsizetype>(0, i - 1)];
        const StrokePoint& next = pts[std::min<qsizetype>(n - 1, i + 1)];
        double tx = double(next.x) - prev.x, ty = double(next.y) - prev.y;
        const double tl = std::hypot(tx, ty);
        if (tl > 1e-6) {
            tx /= tl;
            ty /= tl;
        } else {
            tx = 1.0;
            ty = 0.0;
        }
        const double edge = edgeAmp * blended([&](quint32 v) { return noise1(hash3(strokeSeed, v, 7), s / 7.0); });
        double env = 1.0;
        if (stability > 0.0 && endLen > 1e-6) // pontas presas: o traço "respira" no meio
            env = 1.0 - stability * (1.0 - smoothstep(std::min(s, total - s) / endLen));
        p.x += float((base.x() - ty * edge) * env);
        p.y += float((base.y() + tx * edge) * env);
        if (lineAmp > 0.0) {
            const double wobble = blended([&](quint32 v) { return noise1(hash3(strokeSeed, v, 13), s / 24.0); });
            p.pressure = std::clamp(float(p.pressure * (1.0 + lineAmp * 0.8 * wobble)), 0.02f, 1.f);
        }
    }
    Stroke out = stroke;
    out.points = std::move(pts);
    if (lineAmp > 0.0) {
        const double m = blended([&](quint32 v) { return rand01(hash3(strokeSeed, v, 11), 3) * 2.0 - 1.0; });
        out.brush.width = std::max(BrushSettings::kMinWidth, float(width * (1.0 + lineAmp * m)));
    }
    return out;
}

QList<Stroke> animate(const QList<Stroke>& strokes, int frameIndex)
{
    QList<Stroke> out;
    out.reserve(strokes.size());
    for (const Stroke& s : strokes)
        out.append(animate(s, frameIndex));
    return out;
}

int warpReach(const StrokeAnimation& a)
{
    return a.isStatic() ? 0 : int(std::ceil(a.maxDisplacement(4.f))) + 1;
}

QImage warp(const QImage& image, QPoint origin, const StrokeAnimation& a, int frameIndex, double scale)
{
    if (a.isStatic() || image.isNull())
        return image;
    const Phase phase = phaseAt(a, frameIndex);
    const QImage src = image.format() == QImage::Format_ARGB32_Premultiplied ? image
                                                                              : image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int w = src.width(), h = src.height();
    const double sc = std::max(1e-3, scale);
    const double edgeAmp = edgeAmplitude(a, 4.f);
    const quint32 edgeSeed = hash3(a.seed, 0xed6e, 1);
    // o campo numa grade de 4 px, interpolado: barato e suave
    constexpr int kStep = 4;
    const int gw = w / kStep + 2, gh = h / kStep + 2;
    std::vector<float> gx(size_t(gw) * gh), gy(size_t(gw) * gh);
    for (int j = 0; j < gh; ++j)
        for (int i = 0; i < gw; ++i) {
            const double fx = (origin.x() + i * kStep + 0.5) / sc, fy = (origin.y() + j * kStep + 0.5) / sc; // no quadro
            QPointF d = fieldAt(a, phase, fx, fy, 4.f);
            if (edgeAmp > 0.0) { // tremor fino: um campo de alta frequência
                const auto fine = [&](quint32 v) {
                    const quint32 s = hash3(edgeSeed, v, 2);
                    return QPointF(noise2(s, fx / 7.0, fy / 7.0) * 2.0 - 1.0, noise2(s ^ 0x9e37u, fx / 7.0 + 3.1, fy / 7.0) * 2.0 - 1.0);
                };
                QPointF e = fine(phase.variant);
                if (phase.blend > 0.f)
                    e += (fine(phase.next) - e) * double(phase.blend);
                d += e * edgeAmp;
            }
            gx[size_t(j) * gw + i] = float(d.x() * sc);
            gy[size_t(j) * gw + i] = float(d.y() * sc);
        }
    // espessura: a borda suavizada engorda ou afina um pouco (curva no alfa)
    const double lineAmp = 0.35 * clamp01(a.amount) * clamp01(a.line);
    const auto lineFor = [&](quint32 v) { return rand01(hash3(a.seed, v, 11), 3) * 2.0 - 1.0; };
    double m = lineFor(phase.variant);
    if (phase.blend > 0.f)
        m += (lineFor(phase.next) - m) * double(phase.blend);
    const double gamma = 1.0 - lineAmp * m; // < 1 engorda, > 1 afina
    uchar lut[256];
    for (int v = 0; v < 256; ++v)
        lut[v] = uchar(std::clamp(int(std::lround(std::pow(v / 255.0, gamma) * 255.0)), 0, 255));
    QImage out(w, h, QImage::Format_ARGB32_Premultiplied);
    const auto sample = [&](double sx, double sy) -> QRgb {
        const int x0 = int(std::floor(sx)), y0 = int(std::floor(sy));
        const double fx = sx - x0, fy = sy - y0;
        const auto px = [&](int x, int y) -> QRgb {
            return (x < 0 || y < 0 || x >= w || y >= h) ? 0u : reinterpret_cast<const QRgb*>(src.constScanLine(y))[x];
        };
        const QRgb c00 = px(x0, y0), c10 = px(x0 + 1, y0), c01 = px(x0, y0 + 1), c11 = px(x0 + 1, y0 + 1);
        const auto ch = [&](int shift) {
            const double a0 = ((c00 >> shift) & 0xff) + (((c10 >> shift) & 0xff) - double((c00 >> shift) & 0xff)) * fx;
            const double a1 = ((c01 >> shift) & 0xff) + (((c11 >> shift) & 0xff) - double((c01 >> shift) & 0xff)) * fx;
            return int(std::lround(a0 + (a1 - a0) * fy));
        };
        return qRgba(ch(16), ch(8), ch(0), ch(24));
    };
    for (int y = 0; y < h; ++y) {
        QRgb* dst = reinterpret_cast<QRgb*>(out.scanLine(y));
        const int j = y / kStep;
        const float fy = float(y % kStep) / kStep;
        for (int x = 0; x < w; ++x) {
            const int i = x / kStep;
            const float fx = float(x % kStep) / kStep;
            const size_t k = size_t(j) * gw + i;
            const float dx = (gx[k] + (gx[k + 1] - gx[k]) * fx) * (1 - fy) + (gx[k + gw] + (gx[k + gw + 1] - gx[k + gw]) * fx) * fy;
            const float dy = (gy[k] + (gy[k + 1] - gy[k]) * fx) * (1 - fy) + (gy[k + gw] + (gy[k + gw + 1] - gy[k + gw]) * fx) * fy;
            QRgb c = sample(x - dx, y - dy);
            const int alpha = qAlpha(c);
            if (alpha > 0 && alpha < 255 && lineAmp > 0.0) { // só a borda muda (o miolo opaco continua opaco)
                const int na = lut[alpha];
                const double k2 = double(na) / alpha;
                c = qRgba(std::min(na, int(qRed(c) * k2 + 0.5)), std::min(na, int(qGreen(c) * k2 + 0.5)),
                          std::min(na, int(qBlue(c) * k2 + 0.5)), na);
            }
            dst[x] = c;
        }
    }
    return out;
}

} // namespace flippad::boil
