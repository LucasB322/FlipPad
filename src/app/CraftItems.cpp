#include "app/CraftItems.h"
#include "app/IconTable.h"

#include <QHash>
#include <QImage>
#include <QLinearGradient>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QPainterPathStroker>
#include <QRadialGradient>

#include <algorithm>
#include <cmath>
#include <vector>

#include "brand/SvgArt.h"
#include "brand/Textures.h"
#include "domain/MathConstants.h"

namespace flippad {
namespace {


// gerador determinístico (xorshift): o mesmo recorte em qualquer plataforma
struct Rng {
    quint32 s;
    explicit Rng(quint32 seed) : s(seed ? seed : 0x9E3779B9u) {}
    double next() // 0..1
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return double(s & 0xFFFFFF) / double(0x1000000);
    }
    double signedNext() { return next() * 2 - 1; }
};

double smooth01(double x)
{
    x = std::clamp(x, 0.0, 1.0);
    return x * x * (3 - 2 * x);
}

// ruído 1D periódico e suave (os nós dão a volta): u em [0, 1)
double periodicNoise(const std::vector<double>& nodes, double u)
{
    const int n = int(nodes.size());
    const double x = (u - std::floor(u)) * n;
    const int i = int(std::floor(x)) % n;
    const double s = smooth01(x - std::floor(x));
    return nodes[size_t(i)] * (1 - s) + nodes[size_t((i + 1) % n)] * s;
}

std::vector<double> randomNodes(Rng& rng, int n)
{
    std::vector<double> v(size_t(std::max(2, n)));
    for (double& x : v)
        x = rng.signedNext();
    return v;
}

// --------------------------------------------------------------- materiais
struct Material {
    QColor face, wall, floor;
    double rough;
};

Material materialOf(const QString& m)
{
    if (m == QLatin1String("papelao"))
        return {QColor(0xC8, 0x9D, 0x62), QColor(0xA5, 0x79, 0x44), QColor(0xB1, 0x86, 0x51), 0.95};
    if (m == QLatin1String("folha"))
        return {QColor(0xFB, 0xF6, 0xEA), QColor(0xE6, 0xDB, 0xC5), QColor(0xF1, 0xE8, 0xD4), 0.45};
    if (m == QLatin1String("madeira"))
        return {QColor(0xE4, 0xC5, 0x95), QColor(0xBA, 0x91, 0x5E), QColor(0xC9, 0xA4, 0x70), 0.0};
    return {QColor(0xF8, 0xF1, 0xE2), QColor(), QColor(0xE6, 0xD8, 0xBC), 0.35}; // cartolina
}

// Textura que se repete sem emenda (256 px), uma por material e cor, guardada (a pintura roda na thread de render).
QImage craftTexture(const QString& material, const QColor& base)
{
    static QMutex mutex;
    static QHash<QString, QImage> cache;
    const QString key = material + base.name(QColor::HexArgb);
    {
        QMutexLocker lock(&mutex);
        const auto it = cache.constFind(key);
        if (it != cache.constEnd())
            return it.value();
    }
    constexpr int N = 256;
    QImage img;
    if (material == QLatin1String("madeira")) {
        img = brand::woodTexture(N, N, base.lighter(107), base.darker(114), 11, 1.0).convertToFormat(QImage::Format_RGB32);
    } else {
        const bool kraft = material == QLatin1String("papelao");
        const bool sheet = material == QLatin1String("folha");
        Rng rng(brand::stableSeed(material) ^ 0x51ED27u);
        const auto grid = [&rng](int n) {
            std::vector<double> g(size_t(n) * size_t(n));
            for (double& v : g)
                v = rng.signedNext();
            return g;
        };
        const std::vector<double> g8 = grid(8), g32 = grid(32);
        const auto sample = [](const std::vector<double>& g, int n, double x, double y) {
            const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
            const double fx = smooth01(x - x0), fy = smooth01(y - y0);
            const auto at = [&](int i, int j) { return g[size_t(((j % n) + n) % n) * size_t(n) + size_t(((i % n) + n) % n)]; };
            const double a = at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx;
            const double b = at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx;
            return a * (1 - fy) + b * fy;
        };
        const double big = kraft ? 0.06 : (sheet ? 0.012 : 0.016);
        const double mid = kraft ? 0.035 : (sheet ? 0.008 : 0.01);
        const double fine = kraft ? 0.035 : (sheet ? 0.012 : 0.014);
        img = QImage(N, N, QImage::Format_RGB32);
        for (int y = 0; y < N; ++y) {
            QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
            for (int x = 0; x < N; ++x) {
                const quint32 h = (quint32(x) * 73856093u) ^ (quint32(y) * 19349663u) ^ 0x2545F491u;
                const double grain = double((h * 2654435761u) >> 24) / 127.5 - 1.0;
                const double v = 1.0 + big * sample(g8, 8, x * 8.0 / N, y * 8.0 / N) + mid * sample(g32, 32, x * 32.0 / N, y * 32.0 / N)
                                 + fine * grain;
                line[x] = qRgb(std::clamp(int(base.red() * v), 0, 255), std::clamp(int(base.green() * v), 0, 255),
                               std::clamp(int(base.blue() * v), 0, 255));
            }
        }
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        const int fibers = kraft ? 110 : (sheet ? 45 : 30);
        for (int k = 0; k < fibers; ++k) { // fibras curtas (claras e escuras), desenhadas com a volta (sem emenda)
            const QPointF a(rng.next() * N, rng.next() * N);
            const double ang = rng.next() * kPi, len = (kraft ? 4 : 3) + rng.next() * (kraft ? 12 : 9);
            const QPointF b = a + QPointF(std::cos(ang), std::sin(ang)) * len;
            const bool dark = rng.next() < (kraft ? 0.6 : 0.5);
            const QColor c = dark ? base.darker(kraft ? 135 : 118) : base.lighter(kraft ? 122 : 108);
            p.setPen(QPen(QColor(c.red(), c.green(), c.blue(), kraft ? 46 : 26), 0.6 + rng.next() * 0.7, Qt::SolidLine, Qt::RoundCap));
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy)
                    p.drawLine(a + QPointF(dx * N, dy * N), b + QPointF(dx * N, dy * N));
        }
        if (kraft) { // pintinhas escuras do papelão reciclado
            for (int k = 0; k < 40; ++k) {
                const QPointF c(rng.next() * N, rng.next() * N);
                const double r = 0.5 + rng.next() * 1.1;
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(80, 52, 24, 40 + int(rng.next() * 40)));
                for (int dx = -1; dx <= 1; ++dx)
                    for (int dy = -1; dy <= 1; ++dy)
                        p.drawEllipse(c + QPointF(dx * N, dy * N), r, r);
            }
        }
    }
    QMutexLocker lock(&mutex);
    if (cache.size() > 96)
        cache.clear();
    cache.insert(key, img);
    return img;
}

QBrush textureBrush(const QString& material, const QColor& base, quint32 seed, double rotate = 0)
{
    QBrush brush(craftTexture(material, base));
    Rng rng(seed);
    QTransform t;
    t.translate(rng.next() * 256, rng.next() * 256); // peças vizinhas não ficam iguais
    if (rotate != 0)
        t.rotate(rotate);
    brush.setTransform(t);
    return brush;
}

// Desfoque de caixa (3 passadas ~ gaussiana) no alfa de uma imagem pré-multiplicada de uma só cor.
void blurAlpha(QImage& img, int radius)
{
    if (radius < 1)
        return;
    const int w = img.width(), h = img.height();
    std::vector<int> a(size_t(w) * size_t(h)), tmp(size_t(w) * size_t(h));
    for (int y = 0; y < h; ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < w; ++x)
            a[size_t(y) * size_t(w) + size_t(x)] = qAlpha(line[x]);
    }
    const long inv = (1L << 20) / (2 * radius + 1);
    std::vector<long> col(static_cast<size_t>(w), 0L);
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < h; ++y) {
            const int* row = &a[size_t(y) * size_t(w)];
            int* out = &tmp[size_t(y) * size_t(w)];
            long sum = 0;
            for (int x = 0; x <= radius && x < w; ++x)
                sum += row[x];
            for (int x = 0; x < w; ++x) {
                out[x] = int((sum * inv) >> 20);
                if (x + radius + 1 < w)
                    sum += row[x + radius + 1];
                if (x - radius >= 0)
                    sum -= row[x - radius];
            }
        }
        std::fill(col.begin(), col.end(), 0L);
        for (int y = 0; y <= radius && y < h; ++y)
            for (int x = 0; x < w; ++x)
                col[size_t(x)] += tmp[size_t(y) * size_t(w) + size_t(x)];
        for (int y = 0; y < h; ++y) {
            int* out = &a[size_t(y) * size_t(w)];
            for (int x = 0; x < w; ++x)
                out[x] = int((col[size_t(x)] * inv) >> 20);
            if (y + radius + 1 < h) {
                const int* add = &tmp[size_t(y + radius + 1) * size_t(w)];
                for (int x = 0; x < w; ++x)
                    col[size_t(x)] += add[x];
            }
            if (y - radius >= 0) {
                const int* rem = &tmp[size_t(y - radius) * size_t(w)];
                for (int x = 0; x < w; ++x)
                    col[size_t(x)] -= rem[x];
            }
        }
    }
    for (int y = 0; y < h; ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        const int* row = &a[size_t(y) * size_t(w)];
        for (int x = 0; x < w; ++x)
            line[x] = qRgba(0, 0, 0, row[x]);
    }
}

// Sombra macia de uma forma (coordenadas do item), calculada em meia resolução e pintada com a cor (alfa incluso).
void drawSoftShadow(QPainter* p, const QPainterPath& shape, double blur, const QColor& color, const QRectF& clip)
{
    if (shape.isEmpty() || color.alpha() == 0)
        return;
    const double k = 0.5;
    const double margin = blur * 2 + 2;
    const QRectF br = shape.boundingRect().adjusted(-margin, -margin, margin, margin).intersected(clip);
    if (br.width() < 1 || br.height() < 1)
        return;
    QImage mask(int(std::ceil(br.width() * k)) + 2, int(std::ceil(br.height() * k)) + 2, QImage::Format_ARGB32_Premultiplied);
    mask.fill(Qt::transparent);
    {
        QPainter m(&mask);
        m.setRenderHint(QPainter::Antialiasing, true);
        m.scale(k, k);
        m.translate(-br.topLeft());
        m.fillPath(shape, Qt::black);
    }
    blurAlpha(mask, std::max(1, int(std::lround(blur * k * 0.55))));
    {
        QPainter tint(&mask);
        tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tint.fillRect(mask.rect(), QColor(color.red(), color.green(), color.blue()));
    }
    p->save();
    p->setOpacity(p->opacity() * color.alphaF());
    p->setRenderHint(QPainter::SmoothPixmapTransform, true);
    p->drawImage(QRectF(br.topLeft(), QSizeF(mask.width() / k, mask.height() / k)), mask);
    p->restore();
}

// As ondas do papelão ondulado numa faixa horizontal (o corte da chapa): dois forros e a onda entre eles.
void drawCorrugation(QPainter* p, double left, double right, double top, double height, const QColor& wall, quint32 seed)
{
    if (height < 3.2) { // fino demais para as ondas: só os forros
        p->setPen(QPen(wall.lighter(118), std::max(0.6, height * 0.2)));
        p->drawLine(QPointF(left, top + height * 0.16), QPointF(right, top + height * 0.16));
        return;
    }
    const double liner = std::max(0.8, height * 0.15);
    p->setPen(Qt::NoPen);
    p->setBrush(wall.darker(150)); // o vão entre os forros, na sombra
    p->drawRect(QRectF(left, top + liner, right - left, height - 2 * liner));
    const QColor light = wall.lighter(116);
    p->setBrush(light);
    p->drawRect(QRectF(left, top, right - left, liner));
    p->setBrush(wall.lighter(104));
    p->drawRect(QRectF(left, top + height - liner, right - left, liner));
    // a onda: senoide entre os forros; o lado de cima de cada arco pega luz, o de baixo fica escuro
    Rng rng(seed);
    const double period = std::max(4.5, height * 1.55);
    const double phase = rng.next() * period;
    const double mid = top + height / 2, amp = (height - 2 * liner) * 0.42;
    QPainterPath wave;
    bool first = true;
    for (double x = left - period; x <= right + period; x += std::max(0.8, period / 14)) {
        const QPointF pt(x, mid + amp * std::sin(2 * kPi * (x + phase) / period));
        if (first)
            wave.moveTo(pt);
        else
            wave.lineTo(pt);
        first = false;
    }
    const double w = std::max(0.9, height * 0.13);
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(wall.darker(125), w + 0.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(wave.translated(0, 0.5));
    p->setPen(QPen(wall.lighter(112), w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(wave);
}

} // namespace

QPainterPath craftCutOutline(const QRectF& rect, double radius, double amplitude, quint32 seed)
{
    radius = std::clamp(radius, 0.0, std::min(rect.width(), rect.height()) / 2.0);
    QPainterPath base;
    base.addRoundedRect(rect, radius, radius);
    if (amplitude <= 0.01 || rect.width() < 4 || rect.height() < 4)
        return base;
    QPolygonF poly = base.toFillPolygon();
    if (poly.size() > 1 && poly.first() == poly.last())
        poly.removeLast();
    const int n0 = int(poly.size());
    if (n0 < 3)
        return base;
    std::vector<double> acc(size_t(n0) + 1, 0.0);
    for (int k = 1; k <= n0; ++k)
        acc[size_t(k)] = acc[size_t(k - 1)] + QLineF(poly[k - 1], poly[k % n0]).length();
    const double total = std::max(1.0, acc[size_t(n0)]);
    Rng rng(seed);
    const std::vector<double> low = randomNodes(rng, int(total / 140) + 3);
    const std::vector<double> mid = randomNodes(rng, int(total / 26) + 6);
    const std::vector<double> nick = randomNodes(rng, int(total / 6) + 12);
    const int samples = std::max(32, int(total / 2.5));
    QPolygonF out;
    out.reserve(samples);
    int seg = 0;
    const QPointF c = rect.center();
    for (int k = 0; k < samples; ++k) {
        const double d = total * k / samples;
        while (seg < n0 - 1 && acc[size_t(seg + 1)] < d)
            ++seg;
        const QPointF a = poly[seg], b = poly[(seg + 1) % n0];
        const double segLen = std::max(1e-6, acc[size_t(seg + 1)] - acc[size_t(seg)]);
        const QPointF pt = a + (b - a) * ((d - acc[size_t(seg)]) / segLen);
        QPointF nrm(b.y() - a.y(), -(b.x() - a.x()));
        const double len = std::hypot(nrm.x(), nrm.y());
        nrm = len > 1e-9 ? nrm / len : QPointF();
        if (QPointF::dotProduct(nrm, pt - c) < 0)
            nrm = -nrm; // para fora
        const double u = d / total;
        const double off = amplitude * (0.55 * periodicNoise(low, u) + 0.3 * periodicNoise(mid, u) + 0.15 * periodicNoise(nick, u));
        out << pt + nrm * off;
    }
    QPainterPath shape;
    shape.addPolygon(out);
    shape.closeSubpath();
    return shape;
}

// --------------------------------------------------------------- CraftSlab
CraftSlab::CraftSlab(QQuickItem* parent) : DensePaintedItem(parent)
{
    setAntialiasing(true);
}

void CraftSlab::touch()
{
    emit changed();
    update();
}

#define FLIPPAD_CRAFT_SETTER(Name, member, Type)                                                                                \
    void CraftSlab::Name(Type v)                                                                                                \
    {                                                                                                                           \
        if (member == v)                                                                                                        \
            return;                                                                                                             \
        member = v;                                                                                                             \
        touch();                                                                                                                \
    }
FLIPPAD_CRAFT_SETTER(setMaterial, material_, const QString&)
FLIPPAD_CRAFT_SETTER(setColor, color_, const QColor&)
FLIPPAD_CRAFT_SETTER(setSideColor, side_, const QColor&)
FLIPPAD_CRAFT_SETTER(setFloorColor, floor_, const QColor&)
FLIPPAD_CRAFT_SETTER(setSeedKey, seedKey_, const QString&)
#undef FLIPPAD_CRAFT_SETTER

#define FLIPPAD_CRAFT_REAL(Name, member, lo, hi)                                                                                \
    void CraftSlab::Name(qreal v)                                                                                               \
    {                                                                                                                           \
        v = std::clamp(v, qreal(lo), qreal(hi));                                                                                \
        if (qFuzzyCompare(member + 1, v + 1))                                                                                   \
            return;                                                                                                             \
        member = v;                                                                                                             \
        touch();                                                                                                                \
    }
FLIPPAD_CRAFT_REAL(setThickness, thickness_, 0, 60)
FLIPPAD_CRAFT_REAL(setElevation, elevation_, 0, 120)
FLIPPAD_CRAFT_REAL(setPress, press_, 0, 1)
FLIPPAD_CRAFT_REAL(setRadius, radius_, 0, 400)
FLIPPAD_CRAFT_REAL(setRoughness, roughness_, -1, 6)
FLIPPAD_CRAFT_REAL(setRecess, recess_, 0, 80)
FLIPPAD_CRAFT_REAL(setRim, rim_, 0, 200)
FLIPPAD_CRAFT_REAL(setShadowStrength, shadowStrength_, 0, 1.5)
#undef FLIPPAD_CRAFT_REAL

void CraftSlab::setSheets(int n)
{
    n = std::clamp(n, 1, 12);
    if (n == sheets_)
        return;
    sheets_ = n;
    touch();
}

qreal CraftSlab::wallAtRest() const { return thickness_ * 0.85; }
qreal CraftSlab::sink() const { return wallAtRest() * 0.75 * press_; }
qreal CraftSlab::height3d() const { return elevation_ + thickness_ * (1 - 0.75 * press_); }

// As margens não dependem do aperto (a face não "pula" no layout quando o botão afunda).
// A câmera oblíqua: um px de espessura aparece como (0,3; 0,85) px na tela (a parede da frente e a da direita).
// A sombra é jogada para baixo e à direita, (0,3; 0,45) px por px de altura.
static constexpr double kWallX = 0.3, kWallY = 0.85, kThrowX = 0.3, kThrowY = 0.45;
static double blurFor(double h) { return 1.4 + h * 0.36; }
qreal CraftSlab::padLeft() const { return std::ceil(blurFor(elevation_ + thickness_) * 1.6 + 1); }
qreal CraftSlab::padTop() const { return std::ceil(blurFor(elevation_ + thickness_) * 1.2 + 1); }
qreal CraftSlab::padRight() const
{
    const double h = elevation_ + thickness_;
    return std::ceil(thickness_ * kWallX + h * kThrowX + blurFor(h) * 2 + 1);
}
qreal CraftSlab::padBottom() const
{
    const double h = elevation_ + thickness_;
    return std::ceil(thickness_ * kWallY + h * kThrowY + blurFor(h) * 2 + 1);
}
qreal CraftSlab::sinkX() const { return thickness_ * kWallX * 0.75 * press_; }

// A forma "varrida" ao longo de e: a face mais tudo o que ela cobre andando até a base (o sólido visto pela câmera).
// Para cada aresta, a normal de fora diz se a parede dela aparece (aponta para e) — essas arestas vão para a base.
static QPainterPath sweptAlong(const QPainterPath& face, QPointF e)
{
    QPolygonF poly = face.toFillPolygon();
    if (poly.size() > 1 && poly.first() == poly.last())
        poly.removeLast();
    const int n = int(poly.size());
    if (n < 3 || (std::abs(e.x()) < 0.05 && std::abs(e.y()) < 0.05))
        return face;
    double area = 0;
    for (int i = 0; i < n; ++i) {
        const QPointF a = poly[i], b = poly[(i + 1) % n];
        area += a.x() * b.y() - b.x() * a.y();
    }
    std::vector<char> front(size_t(n), 0);
    for (int i = 0; i < n; ++i) {
        const QPointF d = poly[(i + 1) % n] - poly[i];
        const QPointF out = area > 0 ? QPointF(d.y(), -d.x()) : QPointF(-d.y(), d.x());
        front[size_t(i)] = QPointF::dotProduct(out, e) > 0;
    }
    QPolygonF swept;
    swept.reserve(n + 8);
    for (int i = 0; i < n; ++i) {
        const bool cur = front[size_t(i)], prev = front[size_t((i + n - 1) % n)];
        const QPointF a = poly[i];
        if (cur != prev) {
            if (cur)
                swept << a << a + e;
            else
                swept << a + e << a;
        } else {
            swept << (cur ? a + e : a);
        }
    }
    QPainterPath path;
    path.addPolygon(swept);
    path.closeSubpath();
    path.setFillRule(Qt::WindingFill);
    return path.united(face);
}

void CraftSlab::paint(QPainter* p)
{
    const QRectF all(0, 0, width(), height());
    const QRectF rest(padLeft(), padTop(), width() - padLeft() - padRight(), height() - padTop() - padBottom());
    if (rest.width() < 2 || rest.height() < 2)
        return;
    p->setRenderHint(QPainter::Antialiasing, true);
    const Material mat = materialOf(material_);
    const bool kraft = material_ == QLatin1String("papelao");
    const bool wood = material_ == QLatin1String("madeira");
    const bool sheet = material_ == QLatin1String("folha");
    const QColor face = color_.isValid() ? color_ : mat.face;
    const QColor wallC = side_.isValid() ? side_
                                         : (color_.isValid() || !mat.wall.isValid() ? face.darker(kraft ? 126 : (sheet ? 108 : 122)) : mat.wall);
    const quint32 seed = brand::stableSeed(seedKey_.isEmpty() ? material_ : seedKey_);
    const double rough = roughness_ >= 0 ? roughness_ : mat.rough;
    const double t = thickness_ * (1 - 0.75 * press_); // espessura aparente (apertada, a face desce)
    const QPointF e(t * kWallX, t * kWallY);             // da face até a base, na tela
    const QRectF faceR = rest.translated(sinkX(), sink());
    const QPainterPath faceP = craftCutOutline(faceR, radius_, rough, seed);
    const QPainterPath body = sweptAlong(faceP, e);

    // 1) a sombra na superfície de baixo: a base jogada para baixo e à direita, tão longe e macia quanto a altura
    const double h = height3d();
    if (shadowStrength_ > 0) {
        const QPointF thr(kThrowX, kThrowY);
        const QPainterPath base = faceP.translated(e + thr * elevation_);
        const QPainterPath cast = sweptAlong(base, thr * (h - elevation_));
        const int alpha = int(std::clamp(126 - h * 1.0, 64.0, 126.0) * shadowStrength_);
        drawSoftShadow(p, cast, blurFor(h), QColor(52, 30, 8, std::clamp(alpha, 0, 255)), all);
        if (elevation_ < 2.5) // contato: escuro e curto junto da base
            drawSoftShadow(p, faceP.translated(e + QPointF(0.8, 1.2)), 1.8, QColor(36, 20, 6, int(160 * shadowStrength_)), all);
    }

    // 2) as paredes que a câmera vê: a da frente (embaixo) e a da direita (mais escura, longe da luz)
    if (t > 0.3) {
        const QPainterPath walls = body.subtracted(faceP);
        p->save();
        p->setClipPath(body);
        p->fillPath(body, wallC);
        QLinearGradient side(QPointF(faceR.right() - std::max(4.0, radius_ * 0.7), 0), QPointF(faceR.right() + e.x() * 0.6, 0));
        side.setColorAt(0.0, QColor(20, 10, 0, 0));
        side.setColorAt(1.0, QColor(20, 10, 0, kraft ? 78 : 64));
        p->fillPath(body, side);
        QLinearGradient depth(QPointF(0, faceR.bottom() - 1), QPointF(0, faceR.bottom() + e.y()));
        depth.setColorAt(0.0, QColor(255, 250, 238, kraft ? 26 : 40));
        depth.setColorAt(0.35, QColor(255, 250, 238, 0));
        depth.setColorAt(1.0, QColor(30, 16, 4, 46));
        p->fillPath(walls, depth);
        if (kraft) { // o corte do papelão ondulado: forro, onda, forro — inclinado como a parede
            p->save();
            p->setClipPath(walls);
            const double sh = e.y() > 0.1 ? e.x() / e.y() : 0;
            p->setTransform(QTransform(1, 0, sh, 1, 0, faceR.bottom() - 0.5), true);
            drawCorrugation(p, faceR.left() - 4 - e.x(), faceR.right() + 4, 0, e.y() + 0.5, wallC, seed);
            p->restore();
            // na parede da direita, as camadas aparecem de lado: o forro de cima claro, o miolo escuro
            p->save();
            p->setClipPath(walls);
            QLinearGradient layers(QPointF(faceR.right(), 0), QPointF(faceR.right() + e.x() + 1, 0));
            layers.setColorAt(0.0, wallC.lighter(118));
            layers.setColorAt(0.2, wallC.lighter(118));
            layers.setColorAt(0.24, wallC.darker(150));
            layers.setColorAt(0.78, wallC.darker(140));
            layers.setColorAt(0.82, wallC.lighter(104));
            layers.setColorAt(1.0, wallC.lighter(104));
            p->fillRect(QRectF(faceR.right() - 1, faceR.top() + radius_, e.x() + 3, faceR.height() - 2 * radius_ + e.y()), layers);
            p->restore();
        } else if (sheet) { // as bordas das folhas empilhadas, uma a uma (cada folha um pouco fora do alinhamento)
            p->save();
            p->setClipPath(walls);
            Rng rng(seed ^ 0xA11CEu);
            const int n = sheets_;
            for (int k = 1; k <= n; ++k) {
                const QPointF at = e * (k / (n + 0.35)) + QPointF((rng.next() - 0.5) * 1.6, 0);
                p->setPen(QPen(QColor(0x96, 0x82, 0x60, 130), 0.75));
                p->setBrush(Qt::NoBrush);
                p->drawPath(faceP.translated(at + QPointF(0, 0.45)));
                p->setPen(QPen(QColor(0xFF, 0xFB, 0xF0, 210), 0.9));
                p->drawPath(faceP.translated(at - QPointF(0, 0.45)));
            }
            p->restore();
        } else if (wood) {
            p->setOpacity(0.6);
            p->fillPath(walls, textureBrush(QStringLiteral("madeira"), wallC, seed));
            p->setOpacity(1);
        }
        // a quina de cima pega luz; o contato com a superfície escurece embaixo
        p->setClipPath(walls);
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(QColor(255, 248, 232, kraft ? 90 : 140), 1.1));
        p->drawPath(faceP.translated(0.35, 0.75));
        p->setPen(QPen(QColor(44, 24, 6, 110), 1.1));
        p->drawPath(faceP.translated(e - QPointF(0.2, 0.45)));
        p->restore();
    }

    // 3) a face: material, luz de cima, quinas (papelão amassado), recorte iluminado no alto à esquerda
    p->save();
    p->setClipPath(faceP);
    p->fillPath(faceP, textureBrush(material_, face, seed));
    if (wood && recess_ > 0) { // moldura: as laterais com o veio na vertical (meia-esquadria)
        const QRectF in = faceR.adjusted(rim_, rim_, -rim_, -rim_);
        const QBrush vertical = textureBrush(QStringLiteral("madeira"), face, seed ^ 0x77u, 90);
        QPolygonF left{faceR.topLeft(), in.topLeft(), in.bottomLeft(), faceR.bottomLeft()};
        QPolygonF right{faceR.topRight(), in.topRight(), in.bottomRight(), faceR.bottomRight()};
        p->setPen(Qt::NoPen);
        p->setBrush(vertical);
        p->drawPolygon(left);
        p->drawPolygon(right);
        p->setPen(QPen(QColor(90, 60, 28, 120), 1.0));
        for (const auto& [a, b] : {std::pair{faceR.topLeft(), in.topLeft()}, std::pair{faceR.topRight(), in.topRight()},
                                   std::pair{faceR.bottomLeft(), in.bottomLeft()}, std::pair{faceR.bottomRight(), in.bottomRight()}})
            p->drawLine(a, b);
        p->setPen(QPen(QColor(255, 244, 222, 90), 1.0));
        for (const auto& [a, b] : {std::pair{faceR.topLeft(), in.topLeft()}, std::pair{faceR.bottomLeft(), in.bottomLeft()}})
            p->drawLine(a + QPointF(1, 0), b + QPointF(1, 0));
    }
    QLinearGradient light(faceR.topLeft(), QPointF(faceR.left() + faceR.width() * 0.22, faceR.bottom()));
    light.setColorAt(0.0, QColor(255, 252, 240, sheet ? 46 : 40));
    light.setColorAt(0.5, QColor(255, 252, 240, 0));
    light.setColorAt(1.0, QColor(40, 24, 8, kraft ? 30 : 20));
    p->fillRect(faceR, light);
    if (kraft) { // quinas amassadas: o papelão escurece na borda
        p->setPen(QPen(face.darker(130), 6.0));
        p->setOpacity(0.32);
        p->drawPath(faceP);
        p->setOpacity(1);
    }
    QLinearGradient edgeLight(faceR.topLeft(), faceR.bottomRight());
    edgeLight.setColorAt(0.0, QColor(255, 255, 250, kraft ? 130 : 200));
    edgeLight.setColorAt(0.45, QColor(255, 255, 250, 45));
    edgeLight.setColorAt(0.7, QColor(255, 255, 250, 0));
    p->setPen(QPen(QBrush(edgeLight), 2.2));
    p->drawPath(faceP);
    p->restore();

    // 4) bandeja: o fundo rebaixado (visto de cima e de frente ele "anda" para baixo e à direita), as paredes de
    // dentro que olham para a câmera (a de cima e a da esquerda) e a sombra da borda no fundo
    if (recess_ > 0.5) {
        const QRectF floorR = faceR.adjusted(rim_, rim_, -rim_, -rim_);
        if (floorR.width() > 2 && floorR.height() > 2) {
            const QPainterPath opening = craftCutOutline(floorR, std::max(2.0, radius_ - rim_ * 0.6), wood ? 0 : rough * 0.6, seed ^ 0x5EEDu);
            const QPointF ed(recess_ * kWallX, recess_ * kWallY);
            const QPainterPath floorVisible = opening.intersected(opening.translated(ed));
            const QPainterPath innerWalls = opening.subtracted(opening.translated(ed));
            const bool open = !floor_.isValid() || floor_.alpha() == 0;
            p->save();
            p->setClipPath(opening);
            if (open) {
                p->setCompositionMode(QPainter::CompositionMode_Clear);
                p->fillRect(floorR.adjusted(-2, -2, 2, 2), Qt::transparent);
                p->setCompositionMode(QPainter::CompositionMode_SourceOver);
            } else {
                p->fillPath(opening, textureBrush(wood ? QStringLiteral("madeira") : QStringLiteral("papelao"), floor_, seed ^ 0xF100u));
            }
            const QColor innerWall = wood ? face.darker(126) : wallC.darker(110);
            p->fillPath(innerWalls, innerWall);
            if (kraft) {
                p->save();
                p->setClipPath(innerWalls);
                const double sh = ed.y() > 0.1 ? ed.x() / ed.y() : 0;
                p->setTransform(QTransform(1, 0, sh, 1, 0, floorR.top()), true);
                drawCorrugation(p, floorR.left() - 4, floorR.right() + 4, 0, ed.y(), innerWall, seed ^ 0xC0u);
                p->restore();
            } else if (wood) {
                p->setOpacity(0.55);
                p->fillPath(innerWalls, textureBrush(QStringLiteral("madeira"), innerWall, seed ^ 0x99u));
                p->setOpacity(1);
            }
            // a parede da esquerda (de lado para a luz): mais escura
            QLinearGradient leftDark(QPointF(floorR.left(), 0), QPointF(floorR.left() + ed.x() + std::max(3.0, radius_ * 0.5), 0));
            leftDark.setColorAt(0.0, QColor(20, 10, 0, 80));
            leftDark.setColorAt(1.0, QColor(20, 10, 0, 0));
            p->fillPath(innerWalls, leftDark);
            // a borda faz sombra no fundo (para baixo e à direita); o pé da parede de dentro escurece
            QPainterPath shadowShape;
            shadowShape.addRect(all.adjusted(-40, -40, 40, 40));
            shadowShape = shadowShape.subtracted(opening.translated(ed + QPointF(recess_ * kThrowX, recess_ * kThrowY)));
            p->setClipPath(floorVisible);
            drawSoftShadow(p, shadowShape, 1.5 + recess_ * 0.35, QColor(36, 20, 4, open ? 110 : 125), all);
            p->setClipPath(opening);
            p->setPen(QPen(QColor(36, 20, 4, 120), 1.0));
            p->setBrush(Qt::NoBrush);
            p->drawPath(opening.translated(ed));
            p->restore();
            // a quina de dentro da borda (o corte que pega luz, embaixo e à direita da abertura)
            p->save();
            p->setClipPath(faceP.subtracted(opening));
            QLinearGradient rimLight(floorR.topLeft(), floorR.bottomRight());
            rimLight.setColorAt(0.0, QColor(255, 250, 235, 0));
            rimLight.setColorAt(0.6, QColor(255, 250, 235, 70));
            rimLight.setColorAt(1.0, QColor(255, 250, 235, 170));
            p->setPen(QPen(QBrush(rimLight), 1.6));
            p->setBrush(Qt::NoBrush);
            p->drawPath(opening);
            p->restore();
        }
    }
}

// --------------------------------------------------------------- CraftIcon
CraftIcon::CraftIcon(QQuickItem* parent) : DensePaintedItem(parent)
{
    setAntialiasing(true);
}

void CraftIcon::setName(const QString& n)
{
    if (n == name_)
        return;
    name_ = n;
    emit changed();
    update();
}

void CraftIcon::setColor(const QColor& c)
{
    if (c == color_)
        return;
    color_ = c;
    emit changed();
    update();
}

void CraftIcon::setDepth(qreal d)
{
    d = std::clamp(d, 0.0, 8.0);
    if (qFuzzyCompare(d + 1, depth_ + 1))
        return;
    depth_ = d;
    emit changed();
    update();
}

void CraftIcon::setSize(qreal s)
{
    s = std::clamp(s, 4.0, 400.0);
    if (qFuzzyCompare(s, size_))
        return;
    size_ = s;
    emit changed();
    update();
}

void CraftIcon::paint(QPainter* p)
{
    const QString fill = icons::solid(name_), line = icons::outline(name_);
    if (fill.isEmpty() && line.isEmpty())
        return;
    p->setRenderHint(QPainter::Antialiasing, true);
    const double k = size_ / 24.0;
    QTransform toItem;
    toItem.translate((width() - size_) / 2, (height() - size_) / 2 - depth_ * 0.5);
    toItem.scale(k, k);
    QPainterPath shape;
    if (!line.isEmpty()) { // a linha vira uma tira de papel (com largura de verdade)
        QPainterPathStroker stroker;
        stroker.setWidth(2.3);
        stroker.setCapStyle(Qt::RoundCap);
        stroker.setJoinStyle(Qt::RoundJoin);
        shape = stroker.createStroke(brand::SvgArt::parsePathData(line));
    }
    if (!fill.isEmpty())
        shape = shape.united(brand::SvgArt::parsePathData(fill));
    shape = toItem.map(shape.simplified());
    const double d = depth_;
    drawSoftShadow(p, shape.translated(d * 0.55 + 0.4, d * 1.05 + 0.6), 0.9 + d * 0.5, QColor(30, 18, 6, 120), QRectF(0, 0, width(), height()));
    const QColor side = color_.darker(155);
    const int steps = std::max(1, int(std::ceil(d * 2)));
    for (int k2 = steps; k2 >= 1; --k2) // a espessura do recorte (a mesma câmera das peças: para baixo e à direita)
        p->fillPath(shape.translated(d * 0.3 * k2 / steps, d * 0.85 * k2 / steps), side);
    const QRectF br = shape.boundingRect();
    QLinearGradient g(br.topLeft(), br.bottomLeft());
    g.setColorAt(0.0, color_.lighter(118));
    g.setColorAt(1.0, color_.darker(104));
    p->fillPath(shape, g);
    p->save();
    p->setClipPath(shape);
    p->setPen(QPen(QColor(255, 255, 255, 120), 1.0));
    p->drawPath(shape.translated(0.35, 0.6)); // luz na quina de cima
    p->restore();
}

// --------------------------------------------------------------- CraftSpiral
CraftSpiral::CraftSpiral(QQuickItem* parent) : DensePaintedItem(parent)
{
    setAntialiasing(true);
}

#define FLIPPAD_SPIRAL_REAL(Name, member, lo, hi)                                                                               \
    void CraftSpiral::Name(qreal v)                                                                                             \
    {                                                                                                                           \
        v = std::clamp(v, qreal(lo), qreal(hi));                                                                                \
        if (qFuzzyCompare(member + 1, v + 1))                                                                                   \
            return;                                                                                                             \
        member = v;                                                                                                             \
        emit changed();                                                                                                         \
        update();                                                                                                               \
    }
FLIPPAD_SPIRAL_REAL(setPitch, pitch_, 8, 200)
FLIPPAD_SPIRAL_REAL(setHoleY, holeY_, 0, 400)
FLIPPAD_SPIRAL_REAL(setEdgeY, edgeY_, 0, 400)
FLIPPAD_SPIRAL_REAL(setWire, wire_, 1, 12)
#undef FLIPPAD_SPIRAL_REAL

void CraftSpiral::setMetal(const QString& m)
{
    if (m == metal_)
        return;
    metal_ = m;
    emit changed();
    update();
}

void CraftSpiral::setHoleColor(const QColor& c)
{
    if (c == hole_)
        return;
    hole_ = c;
    emit changed();
    update();
}

void CraftSpiral::paint(QPainter* p)
{
    p->setRenderHint(QPainter::Antialiasing, true);
    const bool copper = metal_ == QLatin1String("cobre");
    const QColor dark = copper ? QColor(0x6E, 0x42, 0x1E) : QColor(0x4E, 0x4B, 0x48);
    const QColor mid = copper ? QColor(0xB8, 0x7A, 0x42) : QColor(0x9F, 0x9A, 0x93);
    const QColor light = copper ? QColor(0xF6, 0xD6, 0xAA) : QColor(0xF4, 0xF1, 0xEB);
    const double w = wire_;
    const int count = std::max(1, int((width() - pitch_ * 0.6) / pitch_));
    const double x0 = (width() - (count - 1) * pitch_) / 2;
    const double loop = std::max(w * 3, edgeY_ - 2); // quanto o arame sobe acima da borda da folha
    const QRectF all(0, 0, width(), height());
    for (int i = 0; i < count; ++i) {
        const double cx = x0 + i * pitch_;
        // o furo: escuro, com a quina de baixo clara (o corte do papel)
        const QRectF hole(cx - w * 1.6, holeY_ - w * 1.05, w * 3.2, w * 2.1);
        p->setPen(Qt::NoPen);
        p->setBrush(hole_);
        p->drawEllipse(hole);
        p->setPen(QPen(QColor(255, 250, 238, 170), 0.9));
        p->setBrush(Qt::NoBrush);
        p->drawArc(hole.adjusted(0.4, 0.8, -0.4, 0.4), 200 * 16, 140 * 16);
        // o anel: sai do furo, sobe por cima da borda e volta por trás (a parte de trás aparece mais escura)
        const double top = holeY_ - loop - w;
        QPainterPath back;
        back.moveTo(cx + w * 0.9, holeY_ - w * 0.3);
        back.cubicTo(cx + w * 2.4, top + loop * 0.35, cx + w * 2.2, top, cx + w * 0.4, top);
        QPainterPath front;
        front.moveTo(cx - w * 0.6, holeY_ + w * 0.1);
        front.cubicTo(cx - w * 2.2, holeY_ - loop * 0.55, cx - w * 1.9, top - w * 0.2, cx + w * 0.4, top);
        // sombra do anel na folha (para baixo e à direita)
        QPainterPathStroker st;
        st.setWidth(w);
        st.setCapStyle(Qt::RoundCap);
        drawSoftShadow(p, st.createStroke(front).translated(w * 0.9, w * 1.3), w * 0.9, QColor(40, 24, 8, 120), all);
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(dark, w, Qt::SolidLine, Qt::RoundCap));
        p->drawPath(back);
        p->setPen(QPen(mid.darker(115), w * 0.55, Qt::SolidLine, Qt::RoundCap));
        p->drawPath(back);
        // a frente: arame redondo (borda escura, corpo, brilho fino deslocado para a luz)
        p->setPen(QPen(dark, w + 0.8, Qt::SolidLine, Qt::RoundCap));
        p->drawPath(front);
        p->setPen(QPen(mid, w * 0.72, Qt::SolidLine, Qt::RoundCap));
        p->drawPath(front);
        p->setPen(QPen(light, std::max(0.7, w * 0.28), Qt::SolidLine, Qt::RoundCap));
        p->drawPath(front.translated(-w * 0.18, -w * 0.18));
    }
}

// --------------------------------------------------------------- CraftShadow
CraftShadow::CraftShadow(QQuickItem* parent) : DensePaintedItem(parent)
{
    setAntialiasing(true);
}

void CraftShadow::setRadius(qreal r)
{
    if (qFuzzyCompare(r + 1, radius_ + 1))
        return;
    radius_ = r;
    emit changed();
    update();
}

void CraftShadow::setBlur(qreal b)
{
    b = std::clamp(b, 0.5, 80.0);
    if (qFuzzyCompare(b, blur_))
        return;
    blur_ = b;
    emit changed();
    update();
}

void CraftShadow::setColor(const QColor& c)
{
    if (c == color_)
        return;
    color_ = c;
    emit changed();
    update();
}

void CraftShadow::paint(QPainter* p)
{
    const QRectF all(0, 0, width(), height());
    const QRectF r = all.adjusted(blur_, blur_, -blur_, -blur_);
    if (r.width() < 1 || r.height() < 1)
        return;
    QPainterPath shape;
    shape.addRoundedRect(r, radius_, radius_);
    drawSoftShadow(p, shape, blur_ * 0.5, color_, all);
}

// --------------------------------------------------------------- CraftMotion
qreal CraftMotion::ramp(qreal t, qreal a, qreal b) const { return b <= a ? (t >= b ? 1 : 0) : smooth01((t - a) / (b - a)); }

qreal CraftMotion::pulse(qreal t, qreal a, qreal b, qreal c, qreal d) const { return ramp(t, a, b) * (1 - ramp(t, c, d)); }

qreal CraftMotion::back(qreal t, qreal a, qreal b) const
{
    if (b <= a)
        return t >= b ? 1 : 0;
    const double x = std::clamp((t - a) / (b - a), 0.0, 1.0);
    constexpr double c1 = 1.70158, c3 = c1 + 1;
    return 1 + c3 * std::pow(x - 1, 3) + c1 * std::pow(x - 1, 2);
}

qreal CraftMotion::bump(qreal t, qreal a, qreal b) const
{
    if (b <= a || t <= a || t >= b)
        return 0;
    return std::sin(kPi * (t - a) / (b - a));
}

} // namespace flippad
