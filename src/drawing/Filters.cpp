#include "drawing/Filters.h"

#include "domain/Effects.h"
#include "drawing/LineBoil.h"
#include <QIODevice>
#include <QDataStream>

#include <algorithm>
#include <cmath>
#include <vector>

#include <QPainter>

namespace flippad::filters {

namespace {

// Imagem em 4 planos de float (R, G, B, A pré-multiplicados), para os desfoques não acumularem arredondamento.
struct Planes {
    int w = 0, h = 0;
    std::vector<float> c[4];
};

Planes toPlanes(const QImage& image)
{
    Planes p;
    p.w = image.width();
    p.h = image.height();
    for (auto& ch : p.c)
        ch.resize(size_t(p.w) * size_t(p.h));
    for (int y = 0; y < p.h; ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = 0; x < p.w; ++x) {
            const size_t i = size_t(y) * p.w + x;
            p.c[0][i] = float(qRed(row[x]));
            p.c[1][i] = float(qGreen(row[x]));
            p.c[2][i] = float(qBlue(row[x]));
            p.c[3][i] = float(qAlpha(row[x]));
        }
    }
    return p;
}

int clampByte(float v)
{
    return std::clamp(int(std::lround(v)), 0, 255);
}

QImage fromPlanes(const Planes& p)
{
    QImage out(p.w, p.h, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < p.h; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < p.w; ++x) {
            const size_t i = size_t(y) * p.w + x;
            const int a = clampByte(p.c[3][i]);
            // pré-multiplicado válido: nenhuma cor passa do alfa
            row[x] = qRgba(std::min(a, clampByte(p.c[0][i])), std::min(a, clampByte(p.c[1][i])), std::min(a, clampByte(p.c[2][i])), a);
        }
    }
    return out;
}

// Desfoque de caixa de raio r, numa direção, com zero fora da imagem.
void boxPass(std::vector<float>& data, int w, int h, int r, bool horizontal)
{
    if (r <= 0)
        return;
    const int n = horizontal ? w : h;      // comprimento de cada linha/coluna
    const int lines = horizontal ? h : w;
    const size_t step = horizontal ? 1 : size_t(w);
    const float inv = 1.f / float(2 * r + 1);
    std::vector<float> line(static_cast<size_t>(n));
    for (int l = 0; l < lines; ++l) {
        const size_t base = horizontal ? size_t(l) * w : size_t(l);
        for (int k = 0; k < n; ++k)
            line[size_t(k)] = data[base + size_t(k) * step];
        double sum = 0;
        for (int k = 0; k <= std::min(r, n - 1); ++k)
            sum += line[size_t(k)];
        for (int k = 0; k < n; ++k) {
            data[base + size_t(k) * step] = float(sum) * inv;
            const int add = k + r + 1, sub = k - r;
            if (add < n)
                sum += line[size_t(add)];
            if (sub >= 0)
                sum -= line[size_t(sub)];
        }
    }
}

// Tamanhos das 3 caixas que aproximam uma gaussiana de desvio sigma.
std::vector<int> boxRadii(float sigma)
{
    const int n = 3;
    const double ideal = std::sqrt(12.0 * sigma * sigma / n + 1.0);
    int wl = int(std::floor(ideal));
    if (wl % 2 == 0)
        --wl;
    const int wu = wl + 2;
    const double mIdeal = (12.0 * sigma * sigma - n * wl * wl - 4.0 * n * wl - 3.0 * n) / (-4.0 * wl - 4.0);
    const int m = int(std::lround(mIdeal));
    std::vector<int> radii;
    for (int i = 0; i < n; ++i)
        radii.push_back(((i < m ? wl : wu) - 1) / 2);
    return radii;
}

// Raios pequenos: o núcleo gaussiano exato (até 25 amostras) é barato e as três caixas ficam grosseiras demais
// (medido: diferença de até 29/255 para σ = 1). Raios maiores: três caixas, custo constante por pixel.
constexpr float kExactGaussianUpTo = 4.f;

void gaussPass(std::vector<float>& ch, int w, int h, const std::vector<float>& k, bool horizontal)
{
    const int R = int(k.size() / 2);
    const int n = horizontal ? w : h, lines = horizontal ? h : w;
    const size_t step = horizontal ? 1 : size_t(w);
    std::vector<float> line(static_cast<size_t>(n));
    for (int l = 0; l < lines; ++l) {
        const size_t base = horizontal ? size_t(l) * w : size_t(l);
        for (int i = 0; i < n; ++i)
            line[size_t(i)] = ch[base + size_t(i) * step];
        for (int i = 0; i < n; ++i) {
            float s = 0.f;
            const int a = std::max(-R, -i), b = std::min(R, n - 1 - i); // fora da imagem = transparente
            for (int j = a; j <= b; ++j)
                s += k[size_t(j + R)] * line[size_t(i + j)];
            ch[base + size_t(i) * step] = s;
        }
    }
}

void blurPlanes(Planes& p, float sigma)
{
    if (sigma < 0.3f)
        return;
    if (sigma <= kExactGaussianUpTo) {
        const int R = int(std::ceil(3.f * sigma));
        std::vector<float> k(static_cast<size_t>(2 * R + 1));
        float sum = 0.f;
        for (int i = -R; i <= R; ++i)
            sum += k[size_t(i + R)] = std::exp(-float(i * i) / (2.f * sigma * sigma));
        for (float& v : k)
            v /= sum;
        for (auto& ch : p.c) {
            gaussPass(ch, p.w, p.h, k, true);
            gaussPass(ch, p.w, p.h, k, false);
        }
        return;
    }
    for (int r : boxRadii(sigma))
        for (auto& ch : p.c) {
            boxPass(ch, p.w, p.h, r, true);
            boxPass(ch, p.w, p.h, r, false);
        }
}

quint32 hash3(qint32 x, qint32 y, quint32 seed)
{
    quint32 h = quint32(x) * 0x8da6b343u ^ quint32(y) * 0xd8163841u ^ seed * 0xcb1ab31fu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

void rgbToHsv(float r, float g, float b, float& h, float& s, float& v)
{
    const float mx = std::max({r, g, b}), mn = std::min({r, g, b});
    v = mx;
    const float d = mx - mn;
    s = mx > 0.f ? d / mx : 0.f;
    if (d <= 0.f) {
        h = 0.f;
        return;
    }
    if (mx == r)
        h = std::fmod((g - b) / d, 6.f);
    else if (mx == g)
        h = (b - r) / d + 2.f;
    else
        h = (r - g) / d + 4.f;
    h *= 60.f;
    if (h < 0.f)
        h += 360.f;
}

void hsvToRgb(float h, float s, float v, float& r, float& g, float& b)
{
    const float c = v * s;
    const float hp = std::fmod(h, 360.f) / 60.f;
    const float x = c * (1.f - std::fabs(std::fmod(hp, 2.f) - 1.f));
    float r1 = 0, g1 = 0, b1 = 0;
    if (hp < 1) r1 = c, g1 = x;
    else if (hp < 2) r1 = x, g1 = c;
    else if (hp < 3) g1 = c, b1 = x;
    else if (hp < 4) g1 = x, b1 = c;
    else if (hp < 5) r1 = x, b1 = c;
    else r1 = c, b1 = x;
    const float m = v - c;
    r = r1 + m, g = g1 + m, b = b1 + m;
}

} // namespace

void hueSaturationBrightness(QImage& image, float hueDegrees, float saturation, float brightness)
{
    if (hueDegrees == 0.f && saturation == 0.f && brightness == 0.f)
        return;
    saturation = std::clamp(saturation, -1.f, 1.f);
    brightness = std::clamp(brightness, -1.f, 1.f);
    for (int y = 0; y < image.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const int a = qAlpha(row[x]);
            if (a == 0)
                continue;
            const float inv = 1.f / float(a);
            float h, s, v;
            rgbToHsv(qRed(row[x]) * inv, qGreen(row[x]) * inv, qBlue(row[x]) * inv, h, s, v);
            h = std::fmod(h + hueDegrees + 360.f, 360.f);
            s = std::clamp(saturation >= 0.f ? s + (1.f - s) * saturation * (s > 0.f ? 1.f : 0.f) : s * (1.f + saturation), 0.f, 1.f);
            v = std::clamp(brightness >= 0.f ? v + (1.f - v) * brightness : v * (1.f + brightness), 0.f, 1.f);
            float r, g, b;
            hsvToRgb(h, s, v, r, g, b);
            const float af = float(a);
            row[x] = qRgba(std::min(a, clampByte(r * af)), std::min(a, clampByte(g * af)), std::min(a, clampByte(b * af)), a);
        }
    }
}

QImage gaussianBlur(const QImage& image, float radius)
{
    Planes p = toPlanes(image);
    blurPlanes(p, radius);
    return fromPlanes(p);
}

void noise(QImage& image, QPoint origin, float amount, bool monochrome, quint32 seed)
{
    amount = std::clamp(amount, 0.f, 1.f);
    if (amount <= 0.f)
        return;
    for (int y = 0; y < image.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const int a = qAlpha(row[x]);
            if (a == 0)
                continue;
            const qint32 px = origin.x() + x, py = origin.y() + y;
            const auto delta = [&](quint32 channelSeed) {
                const float n = float(hash3(px, py, seed ^ channelSeed) & 0xFFFF) / 65535.f * 2.f - 1.f; // -1..1
                return n * amount * 128.f * float(a) / 255.f;
            };
            const float dr = delta(monochrome ? 0x51u : 0x52u);
            const float dg = monochrome ? dr : delta(0x47u);
            const float db = monochrome ? dr : delta(0x42u);
            row[x] = qRgba(std::clamp(int(std::lround(qRed(row[x]) + dr)), 0, a), std::clamp(int(std::lround(qGreen(row[x]) + dg)), 0, a),
                           std::clamp(int(std::lround(qBlue(row[x]) + db)), 0, a), a);
        }
    }
}

QImage sharpen(const QImage& image, float amount, float radius)
{
    Planes orig = toPlanes(image);
    Planes blurred = orig;
    blurPlanes(blurred, radius);
    for (int k = 0; k < 4; ++k)
        for (size_t i = 0; i < orig.c[k].size(); ++i)
            orig.c[k][i] = orig.c[k][i] + amount * (orig.c[k][i] - blurred.c[k][i]);
    return fromPlanes(orig);
}

QImage lensBlur(const QImage& image, float radius)
{
    const int w = image.width(), h = image.height();
    const int R = std::max(1, int(std::floor(radius)));
    // somas acumuladas por linha (inteiras: exatas)
    std::vector<qint32> pre[4];
    for (auto& v : pre)
        v.assign(size_t(w + 1) * size_t(h), 0);
    for (int y = 0; y < h; ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        const size_t b = size_t(y) * (w + 1);
        for (int x = 0; x < w; ++x) {
            pre[0][b + x + 1] = pre[0][b + x] + qRed(row[x]);
            pre[1][b + x + 1] = pre[1][b + x] + qGreen(row[x]);
            pre[2][b + x + 1] = pre[2][b + x] + qBlue(row[x]);
            pre[3][b + x + 1] = pre[3][b + x] + qAlpha(row[x]);
        }
    }
    std::vector<int> half(static_cast<size_t>(2 * R + 1));
    int count = 0;
    for (int dy = -R; dy <= R; ++dy) {
        half[size_t(dy + R)] = int(std::floor(std::sqrt(double(radius) * radius - double(dy) * dy)));
        count += 2 * half[size_t(dy + R)] + 1;
    }
    QImage out(w, h, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < h; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            qint64 s[4] = {0, 0, 0, 0};
            for (int dy = -R; dy <= R; ++dy) {
                const int yy = y + dy;
                if (yy < 0 || yy >= h)
                    continue;
                const int hw = half[size_t(dy + R)];
                const int x0 = std::max(0, x - hw), x1 = std::min(w - 1, x + hw);
                if (x0 > x1)
                    continue;
                const size_t b = size_t(yy) * (w + 1);
                for (int k = 0; k < 4; ++k)
                    s[k] += pre[k][b + x1 + 1] - pre[k][b + x0];
            }
            const auto avg = [&](int k) { return int((s[k] + count / 2) / count); };
            const int a = std::min(255, avg(3));
            row[x] = qRgba(std::min(a, avg(0)), std::min(a, avg(1)), std::min(a, avg(2)), a);
        }
    }
    return out;
}

int spread(const LayerEffect& e)
{
    const float r = std::max(0.f, e.radius);
    switch (e.type) {
    case EffectType::GaussianBlur:
    case EffectType::SoftGlow:
    case EffectType::Pulse:
        return int(std::ceil(3.0 * r));
    case EffectType::LensBlur:
        return int(std::ceil(std::max(1.f, e.radius)));
    case EffectType::Watercolor:
    case EffectType::InkBleed:
        return int(std::ceil(2.0 * r)) + 1;
    case EffectType::CartoonOutline:
    case EffectType::Halftone:
    case EffectType::ColorOffset:
    case EffectType::Shake:
        return int(std::ceil(r)) + 2;
    case EffectType::Sketch:
        return int(std::ceil(r * 0.5)) + 1;
    case EffectType::LineBoil:
        return boil::warpReach(e.boil);
    default:
        return 0; // cor, ruído, nitidez, texturas e opacidade não saem de onde já há tinta
    }
}

int reach(const LayerEffect& e)
{
    const float r = std::max(0.f, e.radius);
    switch (e.type) {
    case EffectType::GaussianBlur:
    case EffectType::Sharpen:
    case EffectType::SoftGlow:
    case EffectType::Pulse:
        return int(std::ceil(3.0 * r));
    case EffectType::Watercolor:
        return int(std::ceil(3.0 * 1.6 * r)) + 1;
    case EffectType::InkBleed:
        return int(std::ceil(3.0 * r)) + 1;
    case EffectType::LensBlur:
        return int(std::ceil(std::max(1.f, e.radius)));
    case EffectType::CartoonOutline:
        return int(std::ceil(3.0 * r / 1.65)) + 2;
    case EffectType::Halftone:
    case EffectType::ColorOffset:
    case EffectType::Shake:
        return int(std::ceil(r)) + 2;
    case EffectType::Sketch:
        return int(std::ceil(r * 0.5)) + 1;
    case EffectType::LineBoil:
        return boil::warpReach(e.boil) + 1;
    default:
        return 0;
    }
}

QByteArray keyOf(const LayerEffect& e)
{
    // Só o que muda a imagem: os campos que o tipo usa, a semente/cor quando o tipo usa, a fase avaliada (time) e a linha
    // viva. Assim dois efeitos que desenham igual (ex.: a mesma fase de um pulso) dividem a mesma entrada do cache.
    QByteArray key;
    QDataStream s(&key, QIODevice::WriteOnly);
    s << quint8(e.type) << qint32(e.time);
    for (const effects::Field& f : effects::fieldsOf(e.type))
        s << e.*f.member;
    if (e.type == EffectType::Noise)
        s << e.monochrome;
    if (effects::usesSeed(e.type))
        s << e.seed;
    if (effects::usesColor(e.type))
        s << quint32(e.color);
    if (e.type == EffectType::LineBoil)
        s << quint8(e.boil.mode) << e.boil.amount << qint32(e.boil.every) << e.boil.line << e.boil.position << e.boil.edge
          << e.boil.randomness << e.boil.stability << e.boil.speed << e.boil.seed;
    return key;
}

qint64 lensCost(QSize size, float radius)
{
    return qint64(size.width()) * size.height() * (2 * qint64(std::ceil(std::max(1.f, radius))) + 1);
}

void apply(QImage& image, QPoint origin, const LayerEffect& e, double scale)
{
    const float s = float(scale);
    switch (e.type) {
    case EffectType::HueSaturation:
        hueSaturationBrightness(image, e.hue, e.saturation, e.brightness);
        break;
    case EffectType::GaussianBlur:
        image = gaussianBlur(image, e.radius * s);
        break;
    case EffectType::Noise:
        noise(image, origin, e.amount, e.monochrome, e.seed);
        break;
    case EffectType::Sharpen:
        image = sharpen(image, e.amount, std::max(0.3f, e.radius * s));
        break;
    case EffectType::LensBlur:
        if (e.radius * s >= 1.f)
            image = lensBlur(image, e.radius * s);
        break;
    default: // Mega Update, Parte 2
        applyArtistic(image, origin, e, scale);
        break;
    }
}

bool hasEnabled(const QList<LayerEffect>& effects)
{
    return std::any_of(effects.cbegin(), effects.cend(), [](const LayerEffect& e) { return e.enabled; });
}

CelRaster applyChain(const CelRaster& in, const QList<LayerEffect>& effects, double scale, const QRect& limit)
{
    if (in.isNull() || !hasEnabled(effects))
        return in;
    int grow = 0;
    for (const LayerEffect& e : effects)
        if (e.enabled)
            grow += int(std::ceil(spread(e) * scale));
    QRect area = in.rect().adjusted(-grow, -grow, grow, grow);
    if (!limit.isEmpty())
        area = area.intersected(limit.united(in.rect()));
    QImage work(area.size(), QImage::Format_ARGB32_Premultiplied);
    work.fill(Qt::transparent);
    {
        QPainter p(&work);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(in.origin - area.topLeft(), in.image);
    }
    for (const LayerEffect& e : effects)
        if (e.enabled)
            apply(work, area.topLeft(), e, scale);
    return CelRaster{work, area.topLeft()};
}

} // namespace flippad::filters
