#include "brand/Textures.h"

#include <QHash>
#include <QMutex>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>

#include <algorithm>
#include <cmath>
#include <vector>

#include "domain/MathConstants.h"

namespace flippad::brand {

namespace {

// Gerador pequeno e determinístico (não depende da implementação da biblioteca padrão: mesma textura em toda plataforma).
struct Rng {
    quint32 s;
    explicit Rng(quint32 seed) : s(seed * 2654435761u + 0x6D2B79F5u) {}
    quint32 next()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    double uniform() { return double(next() % 1000000u) / 1000000.0; }
};

// Ruído de valor PERIÓDICO numa grade px x py (sem emenda quando a imagem se repete).
class PeriodicNoise {
public:
    PeriodicNoise(int px, int py, quint32 seed) : px_(std::max(1, px)), py_(std::max(1, py)), v_(size_t(px_) * size_t(py_))
    {
        Rng r(seed);
        for (float& x : v_)
            x = float(r.uniform() * 2.0 - 1.0);
    }
    // u, v em 0..1 (uma volta do período)
    double at(double u, double v) const
    {
        const double x = u * px_;
        const double y = v * py_;
        const int x0 = int(std::floor(x));
        const int y0 = int(std::floor(y));
        const double fx = smooth(x - x0);
        const double fy = smooth(y - y0);
        const double a = cell(x0, y0), b = cell(x0 + 1, y0), c = cell(x0, y0 + 1), d = cell(x0 + 1, y0 + 1);
        return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
    }

private:
    static double smooth(double t) { return t * t * (3.0 - 2.0 * t); }
    double cell(int x, int y) const { return v_[size_t(((y % py_) + py_) % py_) * size_t(px_) + size_t(((x % px_) + px_) % px_)]; }
    int px_, py_;
    std::vector<float> v_;
};

QColor mix(const QColor& a, const QColor& b, double t)
{
    t = std::clamp(t, 0.0, 1.0);
    return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t), float(a.greenF() + (b.greenF() - a.greenF()) * t),
                            float(a.blueF() + (b.blueF() - a.blueF()) * t), float(a.alphaF() + (b.alphaF() - a.alphaF()) * t));
}

QRgb scaled(const QColor& c, double factor)
{
    const auto ch = [factor](int v) { return std::clamp(int(std::lround(v * factor)), 0, 255); };
    return qRgba(ch(c.red()), ch(c.green()), ch(c.blue()), c.alpha());
}

} // namespace

QImage paperTexture(int size, const QColor& base, quint32 seed, double strength)
{
    size = std::clamp(size, 16, 1024);
    strength = std::clamp(strength, 0.0, 2.0);
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    const PeriodicNoise n1(4, 4, seed), n2(9, 9, seed + 1), n3(23, 23, seed + 2), n4(61, 61, seed + 3);
    for (int y = 0; y < size; ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        const double v = double(y) / size;
        for (int x = 0; x < size; ++x) {
            const double u = double(x) / size;
            const double n = 0.45 * n1.at(u, v) + 0.3 * n2.at(u, v) + 0.17 * n3.at(u, v) + 0.08 * n4.at(u, v);
            line[x] = scaled(base, 1.0 + 0.03 * strength * n);
        }
    }
    // fibras: traços curtos e muito claros/escuros, repetidos nas bordas para a emenda não aparecer
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    Rng r(seed ^ 0xA5A5A5u);
    const int fibers = size * size / 700;
    for (int k = 0; k < fibers; ++k) {
        const QPointF a(r.uniform() * size, r.uniform() * size);
        const double angle = r.uniform() * 2 * kPi;
        const double len = 3.0 + r.uniform() * 9.0;
        const QPointF b = a + QPointF(std::cos(angle), std::sin(angle)) * len;
        const QPointF c = (a + b) / 2 + QPointF(r.uniform() - 0.5, r.uniform() - 0.5) * 3.0;
        const bool dark = r.uniform() < 0.55;
        QColor col = dark ? base.darker(130) : base.lighter(112);
        col.setAlphaF(float(std::clamp((0.05 + r.uniform() * 0.07) * strength, 0.0, 1.0)));
        p.setPen(QPen(col, 0.6 + r.uniform() * 0.5, Qt::SolidLine, Qt::RoundCap));
        QPainterPath fiber(a);
        fiber.quadTo(c, b);
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                p.drawPath(fiber.translated(dx * size, dy * size));
    }
    p.end();
    return img;
}

QImage woodTexture(int width, int height, const QColor& light, const QColor& dark, quint32 seed, double strength)
{
    width = std::clamp(width, 16, 2048);
    height = std::clamp(height, 16, 2048);
    strength = std::clamp(strength, 0.0, 2.0);
    QImage img(width, height, QImage::Format_ARGB32_Premultiplied);
    // veios quase paralelos (madeira de tábua), com ondulação suave, riscos finos e poros
    const PeriodicNoise warp(2, 5, seed), warpFine(5, 13, seed + 5), streak(2, 151, seed + 9), pores(31, 211, seed + 13);
    const double rings = 13.0;
    for (int y = 0; y < height; ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        const double v = double(y) / height;
        for (int x = 0; x < width; ++x) {
            const double u = double(x) / width;
            const double w = 0.55 * warp.at(u, v) + 0.12 * warpFine.at(u, v);
            const double grain = 0.5 + 0.5 * std::sin(2 * kPi * (rings * v + w));
            const double s = 0.5 + 0.5 * streak.at(u, v);
            const double pore = std::max(0.0, pores.at(u, v) - 0.55) * 2.2;
            const double t = strength * (0.42 * std::pow(grain, 3.0) + 0.22 * s + 0.18 * pore);
            const QColor c = mix(light, dark, t);
            line[x] = qRgba(c.red(), c.green(), c.blue(), 255);
        }
    }
    return img;
}

QPainterPath handDrawnRoundedRect(const QRectF& rect, double radius, double amplitude, quint32 seed)
{
    QPainterPath base;
    radius = std::clamp(radius, 0.0, std::min(rect.width(), rect.height()) / 2.0);
    base.addRoundedRect(rect, radius, radius);
    if (amplitude <= 0.0)
        return base;
    const QPolygonF poly = base.toFillPolygon();
    Rng rng(seed);
    const double ph1 = rng.uniform() * 2 * kPi, ph2 = rng.uniform() * 2 * kPi, ph3 = rng.uniform() * 2 * kPi;
    // perímetro acumulado: a oscilação acompanha o contorno (não depende do tamanho do retângulo)
    QVector<double> acc{0.0};
    for (int k = 1; k < poly.size(); ++k)
        acc.push_back(acc.last() + QLineF(poly[k - 1], poly[k]).length());
    const double total = std::max(1.0, acc.last());
    const int k1 = std::max(2, int(std::lround(total / 90.0)));
    const int k2 = 2 * k1 + 1;
    QPolygonF wobbly;
    const QPointF c = rect.center();
    for (int k = 0; k < poly.size(); ++k) {
        const QPointF d = poly[k] - c;
        const double len = std::hypot(d.x(), d.y());
        const double u = acc[k] / total;
        const double off = amplitude * (0.6 * std::sin(2 * kPi * k1 * u + ph1) + 0.3 * std::sin(2 * kPi * k2 * u + ph2)
                                        + 0.1 * std::sin(2 * kPi * (k2 + 4) * u + ph3));
        wobbly << (len > 1e-6 ? poly[k] + d / len * off : poly[k]);
    }
    QPainterPath shape;
    shape.addPolygon(wobbly);
    shape.closeSubpath();
    return shape;
}

QImage sharedTexture(const QString& kind, const QColor& a, const QColor& b, double strength)
{
    static QMutex mutex;
    static QHash<QString, QImage> cache;
    const QString key = QStringLiteral("%1|%2|%3|%4").arg(kind, a.name(QColor::HexArgb), b.name(QColor::HexArgb)).arg(strength);
    QMutexLocker lock(&mutex);
    const auto it = cache.constFind(key);
    if (it != cache.constEnd())
        return *it;
    QImage img;
    if (kind == QLatin1String("madeira")) {
        img = woodTexture(384, 384, a, b, 11, strength);
    } else if (kind == QLatin1String("xadrez")) { // fundo de transparência: quadradinhos de 6 px entre as duas cores
        img = QImage(12, 12, QImage::Format_ARGB32_Premultiplied);
        img.fill(a);
        QPainter p(&img);
        p.fillRect(0, 0, 6, 6, b);
        p.fillRect(6, 6, 6, 6, b);
    } else {
        img = paperTexture(256, a, 7, strength);
    }
    cache.insert(key, img);
    return img;
}

quint32 stableSeed(const QString& text)
{
    quint32 h = 2166136261u;
    for (const QChar ch : text) {
        h ^= ch.unicode();
        h *= 16777619u;
    }
    return h;
}

QImage sketchCard(int size, int radius, const QColor& fill, const QColor& edge, double edgeWidth, quint32 seed)
{
    size = std::clamp(size, 16, 512);
    radius = std::clamp(radius, 0, size / 2 - 4);
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    const double inset = edgeWidth / 2.0 + 1.0;
    const QRectF r(inset, inset, size - 2 * inset, size - 2 * inset - 1.5); // 1,5 px embaixo para a sombra
    const QPainterPath shape = handDrawnRoundedRect(r, radius, 0.6, seed);
    // sombra curta (o cartão está "sobre a mesa")
    p.fillPath(shape.translated(0, 1.5), QColor(40, 28, 10, 34));
    p.fillPath(shape, fill);
    if (edgeWidth > 0) {
        p.setPen(QPen(edge, edgeWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(shape);
        // segunda passada mais clara e deslocada: o "lápis" que não fechou exatamente em cima
        QColor faint = edge;
        faint.setAlphaF(edge.alphaF() * 0.35f);
        p.setPen(QPen(faint, std::max(0.6, edgeWidth * 0.55), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(shape.translated(0.6, -0.4));
    }
    p.end();
    return img;
}

} // namespace flippad::brand
