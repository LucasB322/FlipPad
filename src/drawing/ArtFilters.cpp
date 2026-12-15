// Mega Update, Parte 2 — efeitos de imagem, artísticos e animados (VFX). Mesmas regras dos filtros da V.3: ARGB32
// PRÉ-MULTIPLICADO, determinísticos (hashes da posição no quadro e da semente, nunca um sorteio), fora da imagem é
// transparente. `origin` = posição da imagem no quadro; `scale` = escala da imagem em relação ao quadro (miniaturas): a
// textura e os raios acompanham a escala, então a miniatura mostra o mesmo desenho, menor.
#include "drawing/Filters.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include <QPainter>

#include "drawing/LineBoil.h"

namespace flippad::filters {

namespace {
constexpr double kPi = 3.14159265358979323846;

quint32 hashU(quint32 a, quint32 b, quint32 c)
{
    quint32 h = a * 0x9e3779b1u ^ (b + 0x7f4a7c15u) * 0x85ebca6bu ^ (c + 0x165667b1u) * 0xc2b2ae35u;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

double rand01(quint32 seed, quint32 a, quint32 b)
{
    return double(hashU(seed, a, b) & 0xffffffu) / double(0x1000000);
}

// ruído de valor suave, 0..1, em coordenadas do quadro divididas pelo tamanho da célula
double vnoise(quint32 seed, double x, double y)
{
    const double fx = std::floor(x), fy = std::floor(y);
    const int ix = int(fx), iy = int(fy);
    double tx = x - fx, ty = y - fy;
    tx = tx * tx * (3 - 2 * tx);
    ty = ty * ty * (3 - 2 * ty);
    const auto v = [&](int a, int b) { return double(hashU(seed, quint32(a), quint32(b)) & 0xffffu) / 65535.0; };
    const double top = v(ix, iy) + (v(ix + 1, iy) - v(ix, iy)) * tx;
    const double bottom = v(ix, iy + 1) + (v(ix + 1, iy + 1) - v(ix, iy + 1)) * tx;
    return top + (bottom - top) * ty;
}

int clampByte(double v)
{
    return std::clamp(int(std::lround(v)), 0, 255);
}

// unpremultiplica (0..1), passa pela função e premultiplica de volta (o alfa fica igual)
template <typename F>
void mapColor(QImage& image, F&& f)
{
    for (int y = 0; y < image.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const int a = qAlpha(row[x]);
            if (a == 0)
                continue;
            double r = qRed(row[x]) / double(a), g = qGreen(row[x]) / double(a), b = qBlue(row[x]) / double(a);
            f(x, y, r, g, b);
            row[x] = qRgba(std::min(a, clampByte(std::clamp(r, 0.0, 1.0) * a)), std::min(a, clampByte(std::clamp(g, 0.0, 1.0) * a)),
                           std::min(a, clampByte(std::clamp(b, 0.0, 1.0) * a)), a);
        }
    }
}

void scaleAlpha(QRgb& p, double k)
{
    k = std::clamp(k, 0.0, 1.0);
    p = qRgba(clampByte(qRed(p) * k), clampByte(qGreen(p) * k), clampByte(qBlue(p) * k), clampByte(qAlpha(p) * k));
}

QRgb pixelAt(const QImage& img, int x, int y)
{
    return (x < 0 || y < 0 || x >= img.width() || y >= img.height()) ? 0u : reinterpret_cast<const QRgb*>(img.constScanLine(y))[x];
}

// fibras de papel (0..1) no ponto do quadro (fx, fy): grão miúdo + fibras compridas na horizontal
double paperAt(double fx, double fy, double scale)
{
    const double s = std::max(0.25, scale);
    return 0.55 * vnoise(0x9a9e, fx / (2.5 * s), fy / (2.5 * s)) + 0.45 * vnoise(0xf1b2e, fx / (14.0 * s), fy / (1.6 * s));
}
} // namespace

void grain(QImage& image, QPoint origin, float amount, float size, quint32 seed, double scale)
{
    amount = std::clamp(amount, 0.f, 1.f);
    if (amount <= 0.f)
        return;
    const double cell = std::max(0.5, double(size));
    for (int y = 0; y < image.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const int a = qAlpha(row[x]);
            if (a == 0)
                continue;
            const double fx = (origin.x() + x + 0.5) / scale, fy = (origin.y() + y + 0.5) / scale; // no quadro
            const double n = (0.7 * vnoise(seed, fx / cell, fy / cell) + 0.3 * rand01(seed, quint32(int(fx)), quint32(int(fy)))) * 2 - 1;
            const double d = n * amount * 110.0 * a / 255.0;
            row[x] = qRgba(std::clamp(int(std::lround(qRed(row[x]) + d)), 0, a), std::clamp(int(std::lround(qGreen(row[x]) + d)), 0, a),
                           std::clamp(int(std::lround(qBlue(row[x]) + d)), 0, a), a);
        }
    }
}

void contrast(QImage& image, float c)
{
    c = std::clamp(c, -1.f, 1.f);
    if (c == 0.f)
        return;
    const double k = c >= 0 ? 1.0 + c * 3.0 : 1.0 + c;
    mapColor(image, [&](int, int, double& r, double& g, double& b) {
        r = (r - 0.5) * k + 0.5;
        g = (g - 0.5) * k + 0.5;
        b = (b - 0.5) * k + 0.5;
    });
}

void colorBalance(QImage& image, float red, float green, float blue)
{
    if (red == 0.f && green == 0.f && blue == 0.f)
        return;
    mapColor(image, [&](int, int, double& r, double& g, double& b) {
        const double l = 0.299 * r + 0.587 * g + 0.114 * b;
        const double mid = 0.4 + 0.6 * (4.0 * l * (1.0 - l)); // age mais nos meios-tons
        r += red * 0.4 * mid;
        g += green * 0.4 * mid;
        b += blue * 0.4 * mid;
    });
}

void opacity(QImage& image, float o)
{
    o = std::clamp(o, 0.f, 1.f);
    if (o >= 1.f)
        return;
    for (int y = 0; y < image.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x)
            if (row[x])
                scaleAlpha(row[x], o);
    }
}

void paperTexture(QImage& image, QPoint origin, float amount, float textureScale, double scale)
{
    amount = std::clamp(amount, 0.f, 1.f);
    if (amount <= 0.f)
        return;
    for (int y = 0; y < image.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            if (!qAlpha(row[x]))
                continue;
            const double p = paperAt((origin.x() + x + 0.5) / scale, (origin.y() + y + 0.5) / scale, textureScale);
            const double dark = 1.0 - amount * 0.45 * p;    // a tinta escurece nos vales do papel...
            const double keep = 1.0 - amount * 0.22 * p;    // ...e falha um pouco nos picos
            const int a = qAlpha(row[x]);
            const int na = clampByte(a * keep);
            const double k = a ? double(na) / a : 0;
            row[x] = qRgba(std::min(na, clampByte(qRed(row[x]) * k * dark)), std::min(na, clampByte(qGreen(row[x]) * k * dark)),
                           std::min(na, clampByte(qBlue(row[x]) * k * dark)), na);
        }
    }
}

void pencilTexture(QImage& image, QPoint origin, float amount, float textureScale, double scale)
{
    amount = std::clamp(amount, 0.f, 1.f);
    if (amount <= 0.f)
        return;
    const double s = std::max(0.25, double(textureScale));
    for (int y = 0; y < image.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            if (!qAlpha(row[x]))
                continue;
            const double fx = (origin.x() + x + 0.5) / scale, fy = (origin.y() + y + 0.5) / scale;
            const double n = 0.6 * vnoise(0x9e11, fx / (1.4 * s), fy / (1.4 * s)) + 0.4 * rand01(0x9e12, quint32(int(fx / s)), quint32(int(fy / s)));
            scaleAlpha(row[x], 1.0 - amount * std::clamp((n - 0.3) * 1.6, 0.0, 1.0)); // o grão do papel interrompe o traço
        }
    }
}

QImage watercolor(const QImage& image, QPoint origin, float radius, float amount, quint32 seed, double scale)
{
    const float r = std::max(0.5f, radius);
    const QImage soft = gaussianBlur(image, r * 0.6f);
    const QImage wide = gaussianBlur(image, r * 1.6f);
    QImage out(image.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < image.height(); ++y) {
        const QRgb* s = reinterpret_cast<const QRgb*>(soft.constScanLine(y));
        const QRgb* w = reinterpret_cast<const QRgb*>(wide.constScanLine(y));
        QRgb* o = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const double a1 = qAlpha(s[x]) / 255.0, a2 = qAlpha(w[x]) / 255.0;
            const double shape = std::clamp((a1 - 0.08) / 0.42, 0.0, 1.0); // a mancha sangra um pouco e mantém a forma
            if (shape <= 0.0 || a1 <= 0.0) {
                o[x] = 0;
                continue;
            }
            const double edge = std::clamp((a1 - a2) * 3.0, 0.0, 1.0); // borda de dentro: o pigmento se acumula
            const double gran = vnoise(seed, (origin.x() + x) / (3.0 * scale), (origin.y() + y) / (3.0 * scale));
            const double dark = (1.0 - amount * 0.5 * edge) * (1.0 - amount * 0.12 * gran);
            const double alpha = shape * (1.0 - 0.25 * amount) * 255.0;
            const double inv = 1.0 / (a1 * 255.0);
            const double cr = std::clamp(qRed(s[x]) * inv * dark, 0.0, 1.0), cg = std::clamp(qGreen(s[x]) * inv * dark, 0.0, 1.0);
            const double cb = std::clamp(qBlue(s[x]) * inv * dark, 0.0, 1.0);
            const int ia = clampByte(alpha);
            o[x] = qRgba(std::min(ia, clampByte(cr * alpha)), std::min(ia, clampByte(cg * alpha)), std::min(ia, clampByte(cb * alpha)), ia);
        }
    }
    return out;
}

QImage inkBleed(const QImage& image, QPoint origin, float radius, float amount, quint32 seed, double scale)
{
    const QImage bled = gaussianBlur(image, std::max(0.5f, radius));
    QImage out(image.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < image.height(); ++y) {
        const QRgb* b = reinterpret_cast<const QRgb*>(bled.constScanLine(y));
        const QRgb* src = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        QRgb* o = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const double a = qAlpha(b[x]) / 255.0;
            QRgb spread = 0;
            if (a > 0.0) {
                // limiar que varia com um ruído: a tinta avança em fibras, não num círculo perfeito
                const double n = vnoise(seed, (origin.x() + x) / (2.5 * scale), (origin.y() + y) / (2.5 * scale));
                const double t = 0.42 - 0.3 * amount * n;
                const double k = std::clamp((a - (t - 0.12)) / 0.24, 0.0, 1.0);
                if (k > 0.0) {
                    const double inv = 1.0 / (a * 255.0), na = k * 255.0;
                    spread = qRgba(clampByte(qRed(b[x]) * inv * na), clampByte(qGreen(b[x]) * inv * na), clampByte(qBlue(b[x]) * inv * na), clampByte(na));
                }
            }
            // o traço original por cima da tinta que se espalhou
            const QRgb s = src[x];
            const double sa = qAlpha(s) / 255.0;
            o[x] = qRgba(clampByte(qRed(s) + qRed(spread) * (1 - sa)), clampByte(qGreen(s) + qGreen(spread) * (1 - sa)),
                         clampByte(qBlue(s) + qBlue(spread) * (1 - sa)), clampByte(qAlpha(s) + qAlpha(spread) * (1 - sa)));
        }
    }
    return out;
}

QImage cartoonOutline(const QImage& image, float width, QRgb color)
{
    const float w = std::max(0.5f, width);
    // alfa espalhado e cortado num limiar baixo = o desenho "engordado" ~w px, com a borda redonda e suave
    QImage alphaOnly(image.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < image.height(); ++y) {
        const QRgb* s = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        QRgb* d = reinterpret_cast<QRgb*>(alphaOnly.scanLine(y));
        for (int x = 0; x < image.width(); ++x)
            d[x] = qRgba(0, 0, 0, qAlpha(s[x]));
    }
    const QImage blur = gaussianBlur(alphaOnly, w / 1.65f);
    QImage out(image.size(), QImage::Format_ARGB32_Premultiplied);
    const int cr = qRed(color), cg = qGreen(color), cb = qBlue(color);
    for (int y = 0; y < image.height(); ++y) {
        const QRgb* s = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        const QRgb* b = reinterpret_cast<const QRgb*>(blur.constScanLine(y));
        QRgb* o = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const double line = std::clamp((qAlpha(b[x]) / 255.0 - 0.02) / 0.1, 0.0, 1.0); // contorno (0..1)
            const QRgb p = s[x];
            const double pa = qAlpha(p) / 255.0, under = line * (1.0 - pa); // o contorno vai POR BAIXO do desenho
            o[x] = qRgba(clampByte(qRed(p) + cr * under), clampByte(qGreen(p) + cg * under), clampByte(qBlue(p) + cb * under),
                         clampByte(qAlpha(p) + 255.0 * under));
        }
    }
    return out;
}

QImage softGlow(const QImage& image, float radius, float amount)
{
    const QImage glow = gaussianBlur(image, std::max(0.5f, radius));
    const double k = std::clamp(double(amount), 0.0, 2.0);
    QImage out(image.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < image.height(); ++y) {
        const QRgb* s = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        const QRgb* g = reinterpret_cast<const QRgb*>(glow.constScanLine(y));
        QRgb* o = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < image.width(); ++x) // soma (o brilho clareia): canal ≤ alfa continua valendo
            o[x] = qRgba(std::min(255, qRed(s[x]) + int(qRed(g[x]) * k)), std::min(255, qGreen(s[x]) + int(qGreen(g[x]) * k)),
                         std::min(255, qBlue(s[x]) + int(qBlue(g[x]) * k)), std::min(255, qAlpha(s[x]) + int(qAlpha(g[x]) * k)));
    }
    return out;
}

QImage sketch(const QImage& image, QPoint origin, float amount, float width, double scale)
{
    const int w = image.width(), h = image.height();
    const int step = std::max(1, int(std::lround(width * 0.5f)));
    // o desenho sobre papel branco, em cinza (0 = preto, 1 = branco)
    std::vector<float> v(size_t(w) * h);
    for (int y = 0; y < h; ++y) {
        const QRgb* s = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb p = s[x];
            const double lum = (qRed(p) * 0.299 + qGreen(p) * 0.587 + qBlue(p) * 0.114) / 255.0; // já pré-multiplicado
            v[size_t(y) * w + x] = float(1.0 - qAlpha(p) / 255.0 + lum);
        }
    }
    const auto at = [&](int x, int y) { return (x < 0 || y < 0 || x >= w || y >= h) ? 1.f : v[size_t(y) * w + x]; };
    const double mix = std::clamp(double(amount), 0.0, 1.0);
    QImage out(image.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < h; ++y) {
        QRgb* o = reinterpret_cast<QRgb*>(out.scanLine(y));
        const QRgb* s = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const double gx = at(x + step, y - step) + 2 * at(x + step, y) + at(x + step, y + step) - at(x - step, y - step) -
                              2 * at(x - step, y) - at(x - step, y + step);
            const double gy = at(x - step, y + step) + 2 * at(x, y + step) + at(x + step, y + step) - at(x - step, y - step) -
                              2 * at(x, y - step) - at(x + step, y - step);
            const double grainy = 0.75 + 0.25 * vnoise(0x5c7c, (origin.x() + x) / (1.5 * scale), (origin.y() + y) / (1.5 * scale));
            const double line = std::clamp(std::sqrt(gx * gx + gy * gy) * 0.9, 0.0, 1.0) * grainy;
            const int la = clampByte(line * 255.0);
            const QRgb pencil = qRgba(clampByte(0.16 * la), clampByte(0.16 * la), clampByte(0.19 * la), la);
            const QRgb p = s[x];
            o[x] = qRgba(clampByte(qRed(p) + (qRed(pencil) - qRed(p)) * mix), clampByte(qGreen(p) + (qGreen(pencil) - qGreen(p)) * mix),
                         clampByte(qBlue(p) + (qBlue(pencil) - qBlue(p)) * mix), clampByte(qAlpha(p) + (qAlpha(pencil) - qAlpha(p)) * mix));
        }
    }
    return out;
}

QImage halftone(const QImage& image, QPoint origin, float cell, float angleDegrees, double scale)
{
    const double c = std::max(2.0, double(cell));
    const double th = angleDegrees * kPi / 180.0, ct = std::cos(th), st = std::sin(th);
    QImage out(image.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < image.height(); ++y) {
        QRgb* o = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            // a grade gira em volta da origem do QUADRO (as células não andam com o raster)
            const double fx = (origin.x() + x + 0.5) / scale, fy = (origin.y() + y + 0.5) / scale;
            const double u = fx * ct + fy * st, v = -fx * st + fy * ct;
            const double cu = (std::floor(u / c) + 0.5) * c, cv = (std::floor(v / c) + 0.5) * c;
            const double cx = (cu * ct - cv * st) * scale - origin.x(), cy = (cu * st + cv * ct) * scale - origin.y();
            const QRgb src = pixelAt(image, int(std::floor(cx)), int(std::floor(cy)));
            const double coverage = qAlpha(src) / 255.0;
            if (coverage <= 0.0) {
                o[x] = 0;
                continue;
            }
            const double rr = c * 0.5 * std::sqrt(coverage) * 1.2;
            const double d = std::hypot(u - cu, v - cv);
            const double dot = std::clamp(rr - d + 0.5, 0.0, 1.0);
            const double inv = 1.0 / qAlpha(src), a = dot * 255.0;
            o[x] = qRgba(clampByte(qRed(src) * inv * a), clampByte(qGreen(src) * inv * a), clampByte(qBlue(src) * inv * a), clampByte(a));
        }
    }
    return out;
}

QImage colorOffset(const QImage& image, float distance, float angleDegrees)
{
    const double th = angleDegrees * kPi / 180.0;
    const int dx = int(std::lround(std::cos(th) * distance)), dy = int(std::lround(std::sin(th) * distance));
    QImage out(image.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < image.height(); ++y) {
        QRgb* o = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb r = pixelAt(image, x - dx, y - dy), g = pixelAt(image, x, y), b = pixelAt(image, x + dx, y + dy);
            const int a = std::max({qAlpha(r), qAlpha(g), qAlpha(b)});
            o[x] = qRgba(std::min(a, qRed(r)), std::min(a, qGreen(g)), std::min(a, qBlue(b)), a);
        }
    }
    return out;
}

QImage shake(const QImage& image, float amplitude, quint32 seed, int time)
{
    const int dx = int(std::lround((rand01(seed, quint32(time), 1) * 2.0 - 1.0) * amplitude));
    const int dy = int(std::lround((rand01(seed, quint32(time), 2) * 2.0 - 1.0) * amplitude));
    if (dx == 0 && dy == 0)
        return image;
    QImage out(image.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.drawImage(QPoint(dx, dy), image);
    return out;
}

void applyArtistic(QImage& image, QPoint origin, const LayerEffect& e, double scale)
{
    const float s = float(scale);
    const int time = std::max(0, e.time);
    switch (e.type) {
    case EffectType::Grain:
        grain(image, origin, e.amount, e.radius, e.seed, scale);
        break;
    case EffectType::Contrast:
        contrast(image, e.contrast);
        break;
    case EffectType::ColorBalance:
        colorBalance(image, e.red, e.green, e.blue);
        break;
    case EffectType::Opacity:
        opacity(image, e.opacity);
        break;
    case EffectType::PaperTexture:
        paperTexture(image, origin, e.amount, e.radius, scale);
        break;
    case EffectType::PencilTexture:
        pencilTexture(image, origin, e.amount, e.radius, scale);
        break;
    case EffectType::Watercolor:
        image = watercolor(image, origin, e.radius * s, e.amount, e.seed, scale);
        break;
    case EffectType::InkBleed:
        image = inkBleed(image, origin, e.radius * s, e.amount, e.seed, scale);
        break;
    case EffectType::CartoonOutline:
        image = cartoonOutline(image, e.radius * s, e.color);
        break;
    case EffectType::SoftGlow:
    case EffectType::Pulse:
        image = softGlow(image, e.radius * s, e.amount);
        break;
    case EffectType::Sketch:
        image = sketch(image, origin, e.amount, e.radius * s, scale);
        break;
    case EffectType::Halftone:
        image = halftone(image, origin, e.radius, e.angle, scale);
        break;
    case EffectType::FilmGrain: // um grão diferente a cada troca, com uma leve oscilação de brilho
        grain(image, origin, e.amount, e.radius, e.seed ^ (quint32(time) * 0x9e3779b9u), scale);
        hueSaturationBrightness(image, 0.f, 0.f, float((rand01(e.seed, quint32(time), 7) * 2.0 - 1.0) * 0.04 * e.amount));
        break;
    case EffectType::ColorOffset:
        image = colorOffset(image, e.radius * s, e.angle);
        break;
    case EffectType::ColorCycle:
        hueSaturationBrightness(image, e.hue, 0.f, 0.f);
        break;
    case EffectType::Shake:
        image = shake(image, e.radius * s, e.seed, time);
        break;
    case EffectType::Flicker:
        opacity(image, float(1.0 - std::clamp(double(e.amount), 0.0, 1.0) * rand01(e.seed, quint32(time), 3)));
        break;
    case EffectType::LineBoil:
        if (e.time >= 0)
            image = boil::warp(image, origin, e.boil, e.time, scale);
        break;
    default:
        break;
    }
}

} // namespace flippad::filters
