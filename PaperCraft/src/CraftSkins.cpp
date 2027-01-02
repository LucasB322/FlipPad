#include "CraftSkins.h"
#include "LegibleLook.h"

#include <QConicalGradient>
#include <QCoreApplication>
#include <QHash>
#include <QLinearGradient>
#include <QPainterPath>
#include <QPointer>
#include <QPolygonF>
#include <QSet>
#include <QThread>
#include <QThreadPool>

#include <algorithm>
#include <array>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <utility>
#include <vector>

#include "brand/Textures.h"
#include "domain/MathConstants.h"

namespace flippad::papercraft {
namespace {

// trecho de borda que se repete, em px lógicos: o normal e o das peças pequenas de cartolina, papel e madeira
constexpr double kTile = 128.0, kShortTile = 44.0;

// O que já foi pintado, compartilhado entre as linhas (a do desenho e as que preparam moldes em segundo plano). Quem
// pede algo que outra linha está fazendo espera por ela, em vez de fazer de novo.
template <class Key, class Value> class Workshop {
public:
    explicit Workshop(int limit) : limit_(limit) {}
    template <class Make> Value get(const Key& key, Make&& make)
    {
        std::unique_lock lock(mutex_);
        for (;;) {
            const auto it = done_.constFind(key);
            if (it != done_.constEnd())
                return it.value();
            if (!making_.contains(key))
                break;
            ready_.wait(lock);
        }
        making_.insert(key);
        lock.unlock();
        Value value = make();
        lock.lock();
        making_.remove(key);
        if (done_.size() >= limit_) // tamanhos de passagem (redimensionar): recomeça em vez de crescer sem fim
            done_.clear();
        done_.insert(key, value);
        ready_.notify_all();
        return value;
    }
    bool has(const Key& key)
    {
        const std::lock_guard lock(mutex_);
        return done_.contains(key) || making_.contains(key);
    }
    int count()
    {
        const std::lock_guard lock(mutex_);
        return int(done_.size());
    }
    void clear()
    {
        const std::lock_guard lock(mutex_);
        done_.clear();
    }

private:
    const int limit_;
    std::mutex mutex_;
    std::condition_variable ready_;
    QHash<Key, Value> done_;
    QSet<Key> making_;
};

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

// --------------------------------------------------------------- materiais
struct Look {
    QColor face, side, floor;
    double rough;
};

Look lookOf(Material m)
{
    switch (m) {
    case Material::Kraft: return {QColor(0xC8, 0x9D, 0x62), QColor(0xA5, 0x79, 0x44), QColor(0x9F, 0x75, 0x46), 1.3};
    case Material::Sheet: return {QColor(0xFB, 0xF6, 0xEA), QColor(0xE6, 0xDB, 0xC5), QColor(0xF1, 0xE8, 0xD4), 0.45};
    case Material::Wood: return {QColor(0xE4, 0xC5, 0x95), QColor(0xBA, 0x91, 0x5E), QColor(0xC9, 0xA4, 0x70), 0.0};
    default: return {QColor(0xF8, 0xF1, 0xE2), QColor(), QColor(0xE6, 0xD8, 0xBC), 0.35};
    }
}

// O relevo de um material: um fator de brilho por ponto (256 = 1,0), sem emenda, na densidade da tela.
struct Grain {
    int n = 0;
    std::vector<quint16> v;
};

constexpr double kKraftTile = 256.0, kPaperTile = 128.0; // px lógicos até a textura se repetir

int textureSize(Material m, double scale)
{
    return std::max(64, int(std::lround((m == Material::Kraft ? kKraftTile : kPaperTile) * std::min(scale, 3.0))));
}

// A madeira é gerada numa densidade menor (o veio é macio) e ampliada pelo pincel.
double woodScale(double scale) { return std::min(scale, 1.5); }

std::shared_ptr<const Grain> makeGrain(Material m, int n)
{
    const bool kraft = m == Material::Kraft, sheet = m == Material::Sheet;
    auto g = std::make_shared<Grain>();
    g->n = n;
    g->v.resize(size_t(n) * size_t(n));
    Rng rng(0x51ED27u + quint32(m) * 7919u);
    const auto grid = [&rng](int k) {
        std::vector<float> v(size_t(k) * size_t(k));
        for (float& x : v)
            x = float(rng.signedNext());
        return v;
    };
    const std::vector<float> coarse = grid(6), mid = grid(24);
    // no papelão as manchas largas são bem leves: numa peça grande (a base) a mesma mancha a cada 256 px denunciaria o azulejo
    const float big = kraft ? 0.007f : (sheet ? 0.010f : 0.014f);
    const float medium = kraft ? 0.018f : (sheet ? 0.007f : 0.009f);
    const float fine = kraft ? 0.032f : (sheet ? 0.012f : 0.013f);
    // ruído suave (bilinear com curva) que dá a volta: os pesos por coluna são calculados uma vez
    struct Axis { int a, b; float f; };
    const auto axis = [n](int k) {
        std::vector<Axis> v(static_cast<size_t>(n));
        for (int x = 0; x < n; ++x) {
            const double p = double(x) * k / n;
            const int i = int(p);
            v[size_t(x)] = {i % k, (i + 1) % k, float(smooth01(p - i))};
        }
        return v;
    };
    const std::vector<Axis> ax = axis(6), bx = axis(24);
    const auto lerp = [](float a, float b, float f) { return a + (b - a) * f; };
    for (int y = 0; y < n; ++y) {
        const Axis ay = ax[size_t(y)], by = bx[size_t(y)];
        quint16* out = &g->v[size_t(y) * size_t(n)];
        for (int x = 0; x < n; ++x) {
            const Axis cx = ax[size_t(x)], dx = bx[size_t(x)];
            const float c = lerp(lerp(coarse[size_t(ay.a * 6 + cx.a)], coarse[size_t(ay.a * 6 + cx.b)], cx.f),
                                 lerp(coarse[size_t(ay.b * 6 + cx.a)], coarse[size_t(ay.b * 6 + cx.b)], cx.f), ay.f);
            const float d = lerp(lerp(mid[size_t(by.a * 24 + dx.a)], mid[size_t(by.a * 24 + dx.b)], dx.f),
                                 lerp(mid[size_t(by.b * 24 + dx.a)], mid[size_t(by.b * 24 + dx.b)], dx.f), by.f);
            const quint32 h = (quint32(x) * 73856093u) ^ (quint32(y) * 19349663u) ^ 0x2545F491u;
            const float grain = float((h * 2654435761u) >> 24) / 127.5f - 1.0f;
            out[x] = quint16(std::clamp(256.0f * (1.0f + big * c + medium * d + fine * grain), 0.0f, 511.0f));
        }
    }
    // fibras curtas (claras e escuras) e, no papelão, pintinhas de reciclado: desenhadas com a volta (sem emenda)
    QImage marks(n, n, QImage::Format_ARGB32_Premultiplied);
    marks.fill(QColor(128, 128, 128));
    {
        QPainter p(&marks);
        p.setRenderHint(QPainter::Antialiasing, true);
        const double unit = n / (kraft ? kKraftTile : kPaperTile);
        const auto wrapped = [&](auto&& draw) {
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy)
                    draw(QPointF(dx * n, dy * n));
        };
        const int fibers = kraft ? 120 : (sheet ? 14 : 10);
        for (int k = 0; k < fibers; ++k) {
            const QPointF a(rng.next() * n, rng.next() * n);
            const double ang = rng.next() * kPi, len = ((kraft ? 4 : 3) + rng.next() * (kraft ? 12 : 9)) * unit;
            const QPointF b = a + QPointF(std::cos(ang), std::sin(ang)) * len;
            const bool dark = rng.next() < (kraft ? 0.6 : 0.5);
            const int amount = kraft ? 24 + int(rng.next() * 18) : 18;
            p.setPen(QPen(dark ? QColor(0, 0, 0, amount) : QColor(255, 255, 255, amount), (0.6 + rng.next() * 0.7) * unit, Qt::SolidLine, Qt::RoundCap));
            wrapped([&](QPointF o) { p.drawLine(a + o, b + o); });
        }
        if (kraft) {
            p.setPen(Qt::NoPen);
            for (int k = 0; k < 40; ++k) {
                const QPointF c(rng.next() * n, rng.next() * n);
                const double r = (0.5 + rng.next() * 1.1) * unit;
                p.setBrush(QColor(0, 0, 0, 34 + int(rng.next() * 34)));
                wrapped([&](QPointF o) { p.drawEllipse(c + o, r, r); });
            }
        }
    }
    for (int y = 0; y < n; ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(marks.constScanLine(y));
        quint16* out = &g->v[size_t(y) * size_t(n)];
        for (int x = 0; x < n; ++x)
            out[x] = quint16(std::clamp(int(out[x]) + (qRed(line[x]) - 128), 0, 511));
    }
    return g;
}

std::shared_ptr<const Grain> grainOf(Material m, int n)
{
    static Workshop<qint64, std::shared_ptr<const Grain>> grains(16);
    return grains.get((qint64(m) << 32) | n, [&] { return makeGrain(m, n); });
}

// --------------------------------------------------------------- o recorte (contorno irregular e periódico)
// Um lado do recorte: o deslocamento para fora ao longo do trecho do meio, periódico (o molde se repete sem emenda).
struct EdgeNoise {
    std::array<double, 7> amp{}, phase{};
    double at(double u) const // um período = 1
    {
        double v = 0;
        for (size_t j = 0; j < amp.size(); ++j)
            v += amp[j] * std::sin(2 * kPi * (double(j + 1) * u + phase[j]));
        return v;
    }
};

EdgeNoise makeNoise(Rng& rng, double amplitude)
{
    EdgeNoise e;
    double sum = 0;
    for (size_t j = 0; j < e.amp.size(); ++j) {
        e.amp[j] = (0.35 + 0.65 * rng.next()) / std::pow(double(j + 1), 0.7);
        e.phase[j] = rng.next();
        sum += e.amp[j];
    }
    for (double& a : e.amp)
        a *= amplitude * 1.7 / std::max(1e-9, sum);
    return e;
}

// O contorno da peça (sentido horário na tela). O tremor de cada lado é periódico (`kTile` px) em TODA a parte reta, contado
// a partir de `corner`: o molde se repete sem emenda, mesmo na parede e na sombra, que são este contorno deslocado. No arco
// do canto o deslocamento passa suavemente de um lado para o outro.
QPolygonF cutOutline(const QRectF& r, double radius, QSizeF corner, double period, double amplitude, quint32 seed)
{
    radius = std::clamp(radius, 0.5, std::max(0.5, std::min(r.width(), r.height()) / 2));
    Rng rng(seed);
    const std::array<EdgeNoise, 4> noise = {makeNoise(rng, amplitude), makeNoise(rng, amplitude), makeNoise(rng, amplitude),
                                            makeNoise(rng, amplitude)};
    const std::array<QPointF, 4> normal = {QPointF(0, -1), QPointF(1, 0), QPointF(0, 1), QPointF(-1, 0)};
    const std::array<QPointF, 4> along = {QPointF(1, 0), QPointF(0, 1), QPointF(-1, 0), QPointF(0, -1)};
    const std::array<QPointF, 4> start = {r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()};
    const std::array<double, 4> length = {r.width(), r.height(), r.width(), r.height()};
    const std::array<double, 4> from = {corner.width(), corner.height(), corner.width(), corner.height()};
    const auto offset = [&](size_t side, double t) { return noise[side].at((t - from[side]) / period); };
    QPolygonF out;
    for (size_t side = 0; side < 4; ++side) {
        const size_t next = (side + 1) % 4;
        const double len = length[side] - 2 * radius;
        const int steps = std::max(1, int(len / 2.5));
        for (int i = 0; i < steps; ++i) { // a parte reta
            const double t = radius + len * i / steps;
            out << start[side] + along[side] * t + normal[side] * offset(side, t);
        }
        const double a = offset(side, radius + len), b = offset(next, radius); // o arco
        const QPointF pivot = start[next] - along[side] * radius + along[next] * radius;
        const int arcSteps = std::max(3, int(radius * kPi / 2 / 1.6));
        for (int i = 0; i < arcSteps; ++i) {
            const double x = double(i) / arcSteps, q = x * kPi / 2;
            const QPointF n = normal[side] * std::cos(q) + normal[next] * std::sin(q);
            out << pivot + n * (radius + a + (b - a) * smooth01(x));
        }
    }
    return out;
}

QPainterPath closed(const QPolygonF& poly)
{
    QPainterPath path;
    path.addPolygon(poly);
    path.closeSubpath();
    path.setFillRule(Qt::WindingFill);
    return path;
}

// O sólido visto pela câmera: a face mais tudo o que ela cobre andando `e` até a base (só as arestas que olham para `e`).
QPainterPath swept(const QPolygonF& face, QPointF e)
{
    const int n = int(face.size());
    QPolygonF out;
    out.reserve(n + 8);
    std::vector<char> front(size_t(std::max(0, n)), 0);
    for (int i = 0; i < n; ++i) {
        const QPointF d = face[(i + 1) % n] - face[i];
        front[size_t(i)] = d.y() * e.x() - d.x() * e.y() > 0; // normal para fora (sentido horário): (d.y, -d.x)
    }
    for (int i = 0; i < n; ++i) {
        const bool cur = front[size_t(i)], prev = front[size_t((i + n - 1) % n)];
        if (cur != prev) {
            if (cur)
                out << face[i] << face[i] + e;
            else
                out << face[i] + e << face[i];
        } else {
            out << (cur ? face[i] + e : face[i]);
        }
    }
    QPainterPath path = closed(out);
    path.addPolygon(face);
    path.closeSubpath();
    path.addPolygon(face.translated(e));
    path.closeSubpath();
    path.setFillRule(Qt::WindingFill);
    return path;
}

// --------------------------------------------------------------- sombra macia
// Desfoque de caixa (3 passadas) num plano de 8 bits.
void blurPlane(std::vector<int>& a, int w, int h, int radius)
{
    if (radius < 1 || w < 1 || h < 1)
        return;
    std::vector<int> tmp(a.size());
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
}

// Pinta a sombra (cor com alfa) de `shape` (px lógicos) no pintor já em px lógicos. `area` = até onde o molde vai; a
// borda do molde repete o que está nela (`clamp`), para o trecho repetido não clarear nas pontas.
void drawShadow(QPainter* p, const QPainterPath& shape, double blur, const QColor& color, const QRectF& area, double scale)
{
    if (color.alpha() == 0 || shape.isEmpty())
        return;
    const double k = blur * scale > 5 ? scale * 0.5 : scale; // sombras largas em meia resolução (ficam iguais)
    const int w = std::max(1, int(std::ceil(area.width() * k))), h = std::max(1, int(std::ceil(area.height() * k)));
    QImage mask(w, h, QImage::Format_ARGB32_Premultiplied);
    mask.fill(Qt::transparent);
    {
        QPainter m(&mask);
        m.setRenderHint(QPainter::Antialiasing, true);
        m.scale(w / area.width(), h / area.height());
        m.translate(-area.topLeft());
        m.fillPath(shape, Qt::black);
    }
    std::vector<int> a(size_t(w) * size_t(h));
    for (int y = 0; y < h; ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(mask.constScanLine(y));
        for (int x = 0; x < w; ++x)
            a[size_t(y) * size_t(w) + size_t(x)] = qAlpha(line[x]);
    }
    blurPlane(a, w, h, std::max(1, int(std::lround(blur * k * 0.55))));
    const int r = color.red(), g = color.green(), b = color.blue(), ca = color.alpha();
    for (int y = 0; y < h; ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(mask.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const int v = std::min(255, a[size_t(y) * size_t(w) + size_t(x)]) * ca / 255;
            line[x] = qRgba(r * v / 255, g * v / 255, b * v / 255, v);
        }
    }
    p->save();
    p->setRenderHint(QPainter::SmoothPixmapTransform, true);
    p->drawImage(area, mask);
    p->restore();
}

double wavePeriod(double height, double span)
{
    const double wanted = std::max(4.5, height * 1.55);
    return span > wanted ? span / std::max(1.0, std::round(span / wanted)) : wanted;
}

// --------------------------------------------------------------- moldes
// Uma imagem em 9 partes. Os cantos são copiados exatos (posições inteiras, px do aparelho). O trecho do meio de cada
// lado se repete um número INTEIRO de vezes, esticando ou encolhendo um pouco para caber: as bordas não têm emenda em
// tamanho nenhum (o grão do papel não passa por aqui, então nada parece borrado).
struct NineSlice {
    QImage img;
    int l = 0, t = 0, r = 0, b = 0;

    struct Span { int dst, dstLen, src, srcLen; bool middle; };
    static void spans(std::vector<Span>& out, int origin, int target, int size, int first, int last)
    {
        out.clear();
        const int mid = size - first - last, room = target - first - last;
        if (room <= 0 || mid <= 0) { // menor que os dois cantos juntos: cada um perde o que sobra
            const int head = std::clamp(target - last, 0, first);
            if (head > 0)
                out.push_back({origin, head, 0, head, false});
            const int tail = std::min(target - head, last);
            if (tail > 0)
                out.push_back({origin + target - tail, tail, size - tail, tail, false});
            return;
        }
        if (first > 0)
            out.push_back({origin, first, 0, first, false});
        const int times = std::max(1, int(std::lround(double(room) / mid)));
        for (int i = 0; i < times; ++i) {
            const int from = int(std::lround(double(room) * i / times)), to = int(std::lround(double(room) * (i + 1) / times));
            out.push_back({origin + first + from, to - from, first, mid, true});
        }
        if (last > 0)
            out.push_back({origin + target - last, last, size - last, last, false});
    }
    void draw(QPainter* p, const QRect& target, bool center, const QRect& clip) const
    {
        if (img.isNull() || target.width() < 1 || target.height() < 1)
            return;
        std::vector<Span> xs, ys;
        spans(xs, target.x(), target.width(), img.width(), l, r);
        spans(ys, target.y(), target.height(), img.height(), t, b);
        for (const Span& y : ys)
            for (const Span& x : xs) {
                if (x.dstLen <= 0 || y.dstLen <= 0 || (!center && x.middle && y.middle))
                    continue;
                const QRect to(x.dst, y.dst, x.dstLen, y.dstLen);
                if (!clip.isNull() && !clip.intersects(to))
                    continue;
                if (x.dstLen == x.srcLen && y.dstLen == y.srcLen)
                    p->drawImage(to.topLeft(), img, QRect(x.src, y.src, x.srcLen, y.srcLen));
                else
                    p->drawImage(QRectF(to), img, QRectF(x.src, y.src, x.srcLen, y.srcLen));
            }
    }
};

struct Skin {
    NineSlice under;   // sombra na mesa + paredes
    NineSlice mask;    // o recorte da face (alfa); bandeja: com a abertura vazia
    NineSlice shade;   // luz e sombra nas bordas da face, fio colorido, meia-esquadria
    NineSlice inner;   // bandeja: as paredes de dentro e a sombra da borda no fundo (em volta da abertura)
    QImage face;       // peça pequena, sólida: a face pronta (material, recorte e luz)
    QMargins pad;      // margens do `under`, px do aparelho
    int bleed = 0;     // margem do `mask` e do `shade`
    int rim = 0;       // bandeja: a borda, px do aparelho
    int innerBleed = 0;
    bool tray = false;
    bool narrow = false; // pequena em alguma direção: o meio do molde também vale (e é barato)
};

double blurFor(double h) { return 1.4 + h * 0.36; }

SlabStyle resolved(SlabStyle s)
{
    const Look look = lookOf(s.material);
    const bool custom = s.face.isValid();
    if (!s.face.isValid())
        s.face = look.face;
    if (!s.side.isValid())
        s.side = custom || !look.side.isValid() ? s.face.darker(s.material == Material::Kraft ? 126 : (s.material == Material::Sheet ? 108 : 122))
                                                : look.side;
    if (s.roughness < 0)
        s.roughness = look.rough;
    s.thickness = std::clamp(s.thickness, 0.0, 60.0);
    s.elevation = std::round(std::clamp(s.elevation, 0.0, 120.0) * 2) / 2;
    s.recess = std::clamp(s.recess, 0.0, 80.0);
    s.sheets = std::clamp(s.sheets, 1, 12);
    s.variant &= 3;
    if (s.shadowOnly)
        s.thickness = s.recess = 0;
    return s;
}

// a cor da luz numa borda, pela direção para onde ela olha (0 = direita, 90 = em cima, 180 = esquerda, 270 = embaixo)
QConicalGradient rimLight(QPointF center, const QColor& right, const QColor& top, const QColor& left, const QColor& bottom)
{
    QConicalGradient g(center, 0);
    g.setColorAt(0.00, right);
    g.setColorAt(0.25, top);
    g.setColorAt(0.50, left);
    g.setColorAt(0.75, bottom);
    g.setColorAt(1.00, right);
    return g;
}

QImage blankImage(int w, int h)
{
    QImage img(std::max(1, w), std::max(1, h), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    return img;
}

// Um traço ao longo do contorno com a luz de cada lado: os lados com cor cheia e cada canto com um degradê em volta do
// seu centro (o trecho repetido fica com cor constante, sem emenda). Traçar o contorno é a parte cara: ele é traçado uma
// vez só, em preto, e depois cada uma das oito regiões recebe a sua luz.
void strokeLit(QPainter* p, const QPainterPath& outline, const QRectF& r, QSizeF corner, double width, const QColor& right,
               const QColor& top, const QColor& left, const QColor& bottom)
{
    const QTransform t = p->transform(); // só escala e deslocamento
    const int W = p->device()->width(), H = p->device()->height();
    QImage line = blankImage(W, H);
    QPainter q(&line);
    q.setRenderHint(QPainter::Antialiasing, true);
    q.setTransform(t);
    q.setBrush(Qt::NoBrush);
    q.setPen(QPen(Qt::black, width));
    q.drawPath(outline);
    q.resetTransform();
    q.setRenderHint(QPainter::Antialiasing, false);
    q.setCompositionMode(QPainter::CompositionMode_SourceIn);
    const double cx = std::min(corner.width(), r.width() / 2), cy = std::min(corner.height(), r.height() / 2), d = std::min(cx, cy);
    const auto px = [&](double x, double y) { return QPoint(int(std::lround(t.m11() * x + t.dx())), int(std::lround(t.m22() * y + t.dy()))); };
    const QPoint a = px(r.left() + cx, r.top() + cy), b = px(r.right() - cx, r.bottom() - cy); // o miolo, entre os cantos
    const auto light = [&](const QPointF& center, const QColor& e, const QColor& n, const QColor& w, const QColor& s) {
        return QBrush(rimLight(t.map(center), e, n, w, s));
    };
    q.fillRect(QRect(a.x(), 0, b.x() - a.x(), a.y()), top);
    q.fillRect(QRect(a.x(), b.y(), b.x() - a.x(), H - b.y()), bottom);
    q.fillRect(QRect(0, a.y(), a.x(), b.y() - a.y()), left);
    q.fillRect(QRect(b.x(), a.y(), W - b.x(), b.y() - a.y()), right);
    q.fillRect(QRect(0, 0, a.x(), a.y()), light(r.topLeft() + QPointF(d, d), top, top, left, left));
    q.fillRect(QRect(b.x(), 0, W - b.x(), a.y()), light(r.topRight() + QPointF(-d, d), right, top, top, right));
    q.fillRect(QRect(0, b.y(), a.x(), H - b.y()), light(r.bottomLeft() + QPointF(d, -d), bottom, left, left, bottom));
    q.fillRect(QRect(b.x(), b.y(), W - b.x(), H - b.y()), light(r.bottomRight() + QPointF(-d, -d), right, right, bottom, bottom));
    q.end();
    p->save();
    p->resetTransform();
    p->drawImage(0, 0, line);
    p->restore();
}

// O material como pincel, em px do aparelho; `vertical` = o veio da madeira em pé (as laterais da moldura).
QBrush materialBrush(const SlabStyle& s, const QColor& color, double scale, quint32 seed, bool vertical = false)
{
    const QImage texture = materialTexture(s.material, color, scale);
    QBrush brush(texture);
    Rng rng(seed);
    QTransform t = QTransform::fromTranslate(std::floor(rng.next() * texture.width()), std::floor(rng.next() * texture.height()));
    if (vertical)
        t *= QTransform().rotate(90);
    if (s.material == Material::Wood)
        t *= QTransform::fromScale(scale / woodScale(scale), scale / woodScale(scale));
    brush.setTransform(t);
    return brush;
}

// Até onde os cantos do molde vão (px lógicos): dali em diante a borda é igual até o outro canto. Precisa caber o raio, o
// começo da sombra e da parede (que nascem deslocadas) e, na bandeja, a sombra da borda no fundo.
double cornerReach(const SlabStyle& s)
{
    double c = std::max(s.radius + 8, 16.0);
    if (s.shadow > 0) {
        const double h = s.elevation + s.thickness;
        c = std::max(c, s.radius + s.thickness * kWallY + h * kThrowY + blurFor(h) * 1.2);
    }
    if (s.recess > 0.5)
        c = std::max(c, s.rim + s.recess * (kWallY + kThrowY) + 6 + s.recess * 0.8 + std::max(2.0, s.radius - s.rim * 0.6));
    return c;
}

// O corte do papelão ondulado em toda a parede: forro, miolo escuro com a onda, forro. As camadas acompanham o recorte
// (também na lateral e nos cantos); a onda só aparece na parede da frente.
void drawKraftWall(QPainter* p, const QPolygonF& face, QPointF e, double w, double h, const QColor& wall, double period, double phase)
{
    const bool fine = e.y() < 4; // fino demais para a onda
    p->fillPath(swept(face, e), wall.lighter(106));
    p->fillPath(swept(face, e * (fine ? 0.68 : 0.86)), wall.darker(fine ? 132 : 158));
    if (!fine) {
        p->save();
        p->setClipPath(swept(face, e * 0.86), Qt::IntersectClip);
        p->setTransform(QTransform(1, 0, e.x() / e.y(), 1, 0, h), true);
        const double mid = e.y() * 0.52, amp = e.y() * 0.31, line = std::max(0.9, e.y() * 0.12);
        QPolygonF wave;
        for (double x = -e.x() - period; x <= w + period; x += std::max(0.7, period / 14))
            wave << QPointF(x, mid + amp * std::sin(2 * kPi * (x - phase) / period));
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(wall.darker(134), line + 0.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->drawPolyline(wave.translated(0, 0.5));
        p->setPen(QPen(wall.lighter(114), line, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->drawPolyline(wave);
        p->restore();
    }
    p->fillPath(swept(face, e * (fine ? 0.3 : 0.16)), wall.lighter(118));
}

// Monta os moldes de um estilo. `size` = a face pedida (px do aparelho); os lados maiores que o molde usam o trecho
// repetido, os menores são pintados do tamanho exato.
std::shared_ptr<const Skin> buildSkin(const SlabStyle& s, QSize size, double k, bool exactX, bool exactY, int cornerPx, int tilePx)
{
    auto skin = std::make_shared<Skin>();
    const quint32 seed = brand::stableSeed(QStringLiteral("peca%1").arg(int(s.material) * 8 + s.variant));
    const int W = exactX ? size.width() : 2 * cornerPx + tilePx, H = exactY ? size.height() : 2 * cornerPx + tilePx;
    const double w = W / k, h = H / k; // px lógicos
    const double C = cornerPx / k;
    const bool kraft = s.material == Material::Kraft, wood = s.material == Material::Wood, sheet = s.material == Material::Sheet;
    const double radius = std::min(s.radius, std::min(w, h) / 2);
    const QSizeF corner(std::max(radius, std::min(C, w / 2)), std::max(radius, std::min(C, h / 2)));
    const QRectF faceR(0, 0, w, h);
    const double period = tilePx / k;
    const QPolygonF face = cutOutline(faceR, radius, corner, period, s.roughness, seed);
    const QPainterPath faceP = closed(face);
    const QPointF e(s.thickness * kWallX, s.thickness * kWallY);
    skin->tray = s.recess > 0.5;
    skin->narrow = exactX || exactY;
    const bool darkFace = s.face.lightnessF() < 0.45;
    const bool openFloor = !s.floor.isValid() || s.floor.alpha() == 0;
    // bandeja: a abertura (o que fica do lado de dentro da borda)
    const double rim = s.rim, innerRadius = std::max(2.0, s.radius - rim * 0.6);
    const QRectF openR = faceR.adjusted(rim, rim, -rim, -rim);
    const QSizeF innerCorner(std::max(innerRadius, corner.width() - rim), std::max(innerRadius, corner.height() - rim));
    QPolygonF opening;
    if (skin->tray && openR.width() > 2 && openR.height() > 2)
        opening = cutOutline(openR, innerRadius, innerCorner, period, wood ? 0 : s.roughness * 0.55, seed ^ 0x5EEDu);

    // onde cortar o molde: os cantos ficam; o meio (o trecho repetido, ou o que sobra numa peça pequena) estica
    const auto cut = [&](int full, bool exact) { return exact ? std::max(1, std::min(cornerPx, (full - std::max(2, full / 6)) / 2)) : cornerPx; };
    const int cutX = cut(W, exactX), cutY = cut(H, exactY);

    // 1) embaixo da face: a sombra na mesa e as paredes
    {
        const QMarginsF pm = slabMargins(s);
        skin->pad = QMargins(int(std::ceil(pm.left() * k)), int(std::ceil(pm.top() * k)), int(std::ceil(pm.right() * k)), int(std::ceil(pm.bottom() * k)));
        const QMargins& m = skin->pad;
        QImage img = blankImage(W + m.left() + m.right(), H + m.top() + m.bottom());
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.translate(m.left(), m.top());
        p.scale(k, k);
        const QRectF all(-m.left() / k, -m.top() / k, img.width() / k, img.height() / k);
        if (s.shadow > 0) {
            const double height = s.elevation + s.thickness;
            const QPointF thr(kThrowX, kThrowY);
            const QPolygonF base = face.translated(e + thr * s.elevation);
            const int alpha = int(std::clamp(126 - height, 64.0, 126.0) * s.shadow);
            drawShadow(&p, swept(base, thr * s.thickness), blurFor(height), QColor(52, 30, 8, std::clamp(alpha, 0, 255)), all, k);
            if (s.elevation < 2.5) // contato: escuro e curto junto da base
                drawShadow(&p, closed(face.translated(e + QPointF(0.8, 1.2))), 1.8, QColor(36, 20, 6, std::clamp(int(150 * s.shadow), 0, 255)), all, k);
        }
        if (s.thickness > 0.3) {
            const QPainterPath body = swept(face, e);
            p.save();
            p.setClipPath(body);
            if (kraft) {
                drawKraftWall(&p, face, e, w, h, s.side, wavePeriod(e.y(), exactX ? w : period), corner.width());
            } else if (sheet) { // as bordas das folhas empilhadas, uma a uma (cada folha um pouco fora do lugar)
                p.fillPath(body, s.side);
                Rng rng(seed ^ 0xA11CEu);
                p.setBrush(Qt::NoBrush);
                for (int j = 1; j <= s.sheets; ++j) {
                    const QPointF at = e * (j / (s.sheets + 0.35)) + QPointF((rng.next() - 0.5) * 1.2, 0);
                    p.setPen(QPen(QColor(0x96, 0x82, 0x60, 135), 0.75));
                    p.drawPath(faceP.translated(at + QPointF(0, 0.45)));
                    p.setPen(QPen(QColor(0xFF, 0xFB, 0xF0, 215), 0.9));
                    p.drawPath(faceP.translated(at - QPointF(0, 0.45)));
                }
            } else {
                p.fillPath(body, s.side);
                QLinearGradient depth(QPointF(0, h - 1), QPointF(0, h + e.y()));
                depth.setColorAt(0.0, QColor(255, 250, 238, 44));
                depth.setColorAt(0.4, QColor(255, 250, 238, 0));
                depth.setColorAt(1.0, QColor(30, 16, 4, 54));
                p.fillRect(QRectF(-4, h - radius, w + 8, radius + e.y() + 4), depth);
            }
            QLinearGradient side(QPointF(w - std::max(3.0, radius * 0.6), 0), QPointF(w + e.x() * 0.6, 0)); // longe da luz
            side.setColorAt(0.0, QColor(20, 10, 0, 0));
            side.setColorAt(1.0, QColor(20, 10, 0, kraft ? 54 : 62));
            p.fillRect(QRectF(w - std::max(3.0, radius * 0.6), -4, radius + e.x() + 8, h + e.y() + 8), side);
            // a quina de cima pega luz; o contato com a mesa escurece embaixo
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(255, 248, 232, kraft ? 90 : 150), 1.1));
            p.drawPath(faceP.translated(0.35, 0.8));
            p.setPen(QPen(QColor(44, 24, 6, 120), 1.1));
            p.drawPath(faceP.translated(e - QPointF(0.2, 0.45)));
            p.restore();
        }
        if (!opening.isEmpty() && openFloor) { // moldura vazada: pela abertura se vê o que está embaixo
            p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
            p.fillPath(closed(opening), Qt::black);
        }
        p.end();
        skin->under = {img, m.left() + cutX, m.top() + cutY, m.right() + cutX, m.bottom() + cutY};
    }
    if (s.shadowOnly)
        return skin;

    // 2) o recorte da face e 3) a luz nas bordas dela
    skin->bleed = int(std::ceil((s.roughness * 1.7 + 1.2) * k));
    const int bl = skin->bleed;
    QImage mask = blankImage(W + 2 * bl, H + 2 * bl), shade = blankImage(W + 2 * bl, H + 2 * bl);
    {
        QPainter p(&mask);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.translate(bl, bl);
        p.scale(k, k);
        p.fillPath(faceP, Qt::black);
        if (!opening.isEmpty()) {
            p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
            p.fillPath(closed(opening), Qt::black);
        }
    }
    {
        QPainter p(&shade);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.translate(bl, bl);
        p.scale(k, k);
        // luz larga e suave: em cima e à esquerda clareia, embaixo e à direita escurece (a face tem um leve volume)
        const auto band = [&](const QRectF& r, QPointF a, QPointF b, const QColor& c0) {
            QLinearGradient g(a, b);
            QColor c1 = c0;
            c1.setAlpha(0);
            g.setColorAt(0, c0);
            g.setColorAt(1, c1);
            p.fillRect(r, g);
        };
        const double reach = std::min({C - 1, 14.0, h / 2, w / 2});
        const double soft = darkFace ? 0.6 : 1.0;
        band(QRectF(-4, -4, w + 8, reach + 4), {0, 0}, {0, reach}, QColor(255, 252, 240, int((sheet ? 60 : 52) * soft)));
        band(QRectF(-4, h - reach, w + 8, reach + 4), {0, h}, {0, h - reach}, QColor(44, 26, 8, kraft ? 40 : 26));
        band(QRectF(-4, -4, reach * 0.7 + 4, h + 8), {0, 0}, {reach * 0.7, 0}, QColor(255, 252, 240, int(26 * soft)));
        band(QRectF(w - reach * 0.7, -4, reach * 0.7 + 4, h + 8), {w, 0}, {w - reach * 0.7, 0}, QColor(44, 26, 8, kraft ? 26 : 16));
        if (kraft) { // quinas amassadas: o papelão escurece na borda
            QColor worn = s.face.darker(130);
            worn.setAlpha(84);
            p.setPen(QPen(worn, 6.0));
            p.setBrush(Qt::NoBrush);
            p.drawPath(faceP);
        }
        if (wood && !opening.isEmpty()) { // moldura: cantos em meia-esquadria
            for (const auto& [a, b] : {std::pair{faceR.topLeft(), openR.topLeft()}, std::pair{faceR.topRight(), openR.topRight()},
                                       std::pair{faceR.bottomLeft(), openR.bottomLeft()}, std::pair{faceR.bottomRight(), openR.bottomRight()}}) {
                p.setPen(QPen(QColor(88, 58, 26, 130), 1.0));
                p.drawLine(a, b);
                p.setPen(QPen(QColor(255, 244, 222, 80), 0.9));
                p.drawLine(a + QPointF(1, 0), b + QPointF(1, 0));
            }
        }
        // o fio de luz no recorte: forte em cima, médio à esquerda, escuro embaixo
        const int glow = darkFace ? 105 : (kraft ? 118 : 205);
        strokeLit(&p, faceP, faceR, corner, kraft ? 2.0 : 2.4, QColor(60, 36, 12, 16), QColor(255, 255, 250, glow),
                  QColor(255, 255, 250, int(glow * 0.62)), QColor(60, 36, 12, kraft ? 52 : 34));
        if (!opening.isEmpty()) // a borda de dentro: o corte pega luz embaixo e à direita da abertura
            strokeLit(&p, closed(opening), openR, innerCorner, 1.8, QColor(255, 250, 235, 110), QColor(60, 36, 12, 60),
                      QColor(60, 36, 12, 50), QColor(255, 250, 235, 165));
        if (s.accent.isValid() && s.accentWidth > 0) {
            p.setPen(QPen(s.accent, s.accentWidth * 2)); // metade fica para fora do recorte
            p.setBrush(Qt::NoBrush);
            p.drawPath(faceP);
        }
    }
    if (skin->tray || !exactX || !exactY) {
        skin->mask = {mask, bl + cutX, bl + cutY, bl + cutX, bl + cutY};
        skin->shade = {shade, bl + cutX, bl + cutY, bl + cutX, bl + cutY};
    } else { // peça pequena e sólida: a face inteira pronta
        QImage img = blankImage(W + 2 * bl, H + 2 * bl);
        QPainter p(&img);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.setRenderHint(QPainter::SmoothPixmapTransform, wood);
        p.fillRect(img.rect(), materialBrush(s, s.face, k, seed));
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        p.drawImage(0, 0, shade);
        p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        p.drawImage(0, 0, mask);
        p.end();
        skin->face = img;
    }

    // 4) bandeja: as paredes de dentro que olham para a câmera (a de cima e a da esquerda) e a sombra da borda no fundo
    if (!opening.isEmpty()) {
        skin->rim = int(std::lround(rim * k));
        skin->innerBleed = bl;
        const int ow = W - 2 * skin->rim, oh = H - 2 * skin->rim;
        QImage img = blankImage(ow + 2 * bl, oh + 2 * bl);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.translate(bl - skin->rim, bl - skin->rim);
        p.scale(k, k);
        const QPainterPath openP = closed(opening);
        const QPointF ed(s.recess * kWallX, s.recess * kWallY);
        const QPainterPath floorP = openP.translated(ed);
        const QColor wall = wood ? s.side.darker(112) : s.side.darker(110);
        const QRectF all = openR.adjusted(-bl / k, -bl / k, bl / k, bl / k);
        p.fillRect(all, wall);
        if (kraft && ed.y() >= 4) { // forro em cima, miolo com a onda, forro embaixo
            const double band = ed.y(), wavelength = wavePeriod(band, exactX ? w : period);
            p.save();
            p.setTransform(QTransform(1, 0, ed.x() / ed.y(), 1, 0, openR.top()), true);
            const double x0 = openR.left() - 6 - ed.x(), span = openR.width() + 12 + ed.x();
            p.fillRect(QRectF(x0, band * 0.16, span, band * 0.70), wall.darker(150));
            p.fillRect(QRectF(x0, band * 0.86, span, band * 0.14 + 0.6), wall.lighter(108));
            const double mid = band * 0.52, amp = band * 0.31, line = std::max(0.9, band * 0.12);
            QPolygonF wave;
            for (double x = x0 - wavelength; x <= x0 + span + wavelength; x += std::max(0.7, wavelength / 14))
                wave << QPointF(x, mid + amp * std::sin(2 * kPi * (x - corner.width()) / wavelength + 1.1));
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(wall.darker(130), line + 0.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(wave.translated(0, 0.5));
            p.setPen(QPen(wall.lighter(112), line, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(wave);
            p.restore();
        } else {
            QLinearGradient g(openR.topLeft(), openR.topLeft() + QPointF(0, std::max(1.0, ed.y())));
            g.setColorAt(0, QColor(30, 16, 4, 70));
            g.setColorAt(1, QColor(30, 16, 4, 10));
            p.fillRect(QRectF(all.left(), openR.top(), all.width(), ed.y()), g);
        }
        QLinearGradient dark(QPointF(openR.left(), 0), QPointF(openR.left() + ed.x() + std::max(3.0, innerRadius * 0.5), 0));
        dark.setColorAt(0, QColor(20, 10, 0, 90));
        dark.setColorAt(1, QColor(20, 10, 0, 0));
        p.fillRect(all, dark);
        p.setCompositionMode(QPainter::CompositionMode_DestinationOut); // o fundo aparece por baixo
        p.fillPath(floorP, Qt::black);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        QPainterPath cast; // tudo menos o vão iluminado: a borda faz sombra no fundo
        cast.setFillRule(Qt::OddEvenFill);
        cast.addRect(all.adjusted(-30, -30, 30, 30));
        cast.addPath(openP.translated(ed + QPointF(s.recess * kThrowX, s.recess * kThrowY)));
        p.save();
        p.setClipPath(floorP);
        drawShadow(&p, cast, 1.5 + s.recess * 0.35, QColor(36, 20, 4, openFloor ? 112 : 128), all, k);
        p.restore();
        p.setPen(QPen(QColor(36, 20, 4, 120), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(floorP);
        QImage keep = blankImage(img.width(), img.height()); // só a abertura, um pouco além (a borda da face cobre por cima)
        {
            QPainter q(&keep);
            q.setRenderHint(QPainter::Antialiasing, true);
            q.translate(bl - skin->rim, bl - skin->rim);
            q.scale(k, k);
            q.setPen(QPen(Qt::black, 1.5));
            q.setBrush(Qt::black);
            q.drawPath(openP);
        }
        p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        p.resetTransform();
        p.drawImage(0, 0, keep);
        p.end();
        const int ix = std::max(1, bl + cutX - skin->rim), iy = std::max(1, bl + cutY - skin->rim);
        skin->inner = {img, ix, iy, ix, iy};
    }
    return skin;
}

Workshop<QByteArray, std::shared_ptr<const Skin>>& skins()
{
    static Workshop<QByteArray, std::shared_ptr<const Skin>> all(400);
    return all;
}

// O molde que serve a uma peça: os lados compridos usam o trecho repetido (que estica de 0,5 a 1,5 vez para caber); os
// curtos são pintados do tamanho exato. Assim os botões com texto, cada um de uma largura, dividem um molde só, e arrastar
// a divisa muda a altura das bandejas sem pintar nenhum.
struct Mould {
    int corner, tile;
    bool exactX, exactY;
    QByteArray id;
};

Mould mouldFor(const SlabStyle& s, QSize size, double k)
{
    Mould m;
    m.corner = int(std::ceil(cornerReach(s) * k));
    m.tile = int(std::lround(kTile * k));
    const bool kraft = s.material == Material::Kraft; // a onda do papelão não pode esticar: na largura, exato por mais tempo
    if (!kraft && std::max(size.width(), size.height()) <= 2 * m.corner + m.tile + m.tile / 2)
        m.tile = int(std::lround(kShortTile * k));
    m.exactX = size.width() <= 2 * m.corner + (kraft ? m.tile + m.tile / 2 : m.tile / 2);
    m.exactY = size.height() <= 2 * m.corner + m.tile / 2;
    char key[256];
    const int n = std::snprintf(key, sizeof(key), "%d|%d|%08x|%08x|%08x|%08x|%.2f|%.2f|%.1f|%.2f|%.2f|%.2f|%.2f|%.2f|%d|%d|%d|%d|%.3f", int(s.material),
                                int(s.shadowOnly),
                                s.face.rgba(), s.side.rgba(), s.floor.isValid() ? s.floor.rgba() : 0u, s.accent.isValid() ? s.accent.rgba() : 0u,
                                s.accentWidth, s.thickness, s.elevation, s.radius, s.roughness, s.recess, s.rim, s.shadow, s.sheets, s.variant,
                                m.exactX ? size.width() : -m.tile, m.exactY ? size.height() : -m.tile, k);
    m.id = QByteArray(key, std::clamp(n, 0, int(sizeof(key)) - 1));
    return m;
}

std::shared_ptr<const Skin> skinFor(const SlabStyle& s, QSize size, double k)
{
    const Mould m = mouldFor(s, size, k);
    return skins().get(m.id, [&] { return buildSkin(s, size, k, m.exactX, m.exactY, m.corner, m.tile); });
}

double density(double scale) { return std::round(std::max(0.25, scale) * 1000) / 1000; }

// o fundo claro de uma bandeja é folha; o escuro, papelão
Material floorMaterial(const SlabStyle& s)
{
    return s.material == Material::Wood ? Material::Wood : (s.floor.lightnessF() > 0.86 ? Material::Sheet : Material::Kraft);
}

// As linhas que preparam moldes: poucas e de prioridade baixa (a interface e o desenho vêm primeiro). Vive com o
// aplicativo: ao sair, o que está na fila é descartado e o que está em andamento termina antes de tudo ser desmontado.
class WarmPool : public QObject {
public:
    struct Job {
        SlabStyle style;
        QSize size;
        double k = 1;
        QByteArray id;
    };
    explicit WarmPool(QObject* parent) : QObject(parent)
    {
        pool_.setMaxThreadCount(std::clamp(QThread::idealThreadCount() - 1, 1, 3));
        pool_.setThreadPriority(QThread::LowPriority);
    }
    ~WarmPool() override
    {
        {
            const std::lock_guard lock(mutex_);
            jobs_.clear();
        }
        finish();
    }
    void add(Job job)
    {
        {
            const std::lock_guard lock(mutex_);
            if (queued_.contains(job.id))
                return;
            queued_.insert(job.id);
            jobs_.push_back(std::move(job));
        }
        pool_.start([this] { work(); }); // cada linha pega o próximo da fila
    }
    void finish() { pool_.waitForDone(); }

private:
    void work()
    {
        Job job;
        {
            const std::lock_guard lock(mutex_);
            if (jobs_.empty())
                return;
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }
        const SlabStyle& s = job.style;
        if (!s.shadowOnly) {
            materialTexture(s.material, s.face, job.k);
            if (s.recess > 0.5 && s.floor.isValid() && s.floor.alpha() > 0)
                materialTexture(floorMaterial(s), s.floor, job.k);
        }
        skinFor(s, job.size, job.k);
        const std::lock_guard lock(mutex_);
        queued_.remove(job.id);
    }
    QThreadPool pool_;
    std::mutex mutex_;
    std::deque<Job> jobs_;
    QSet<QByteArray> queued_;
};

WarmPool* warmPool()
{
    static QPointer<WarmPool> pool; // (só a linha principal chega aqui)
    if (!pool && QCoreApplication::instance() && !QCoreApplication::closingDown())
        pool = new WarmPool(QCoreApplication::instance());
    return pool;
}

} // namespace

QImage materialTexture(Material material, const QColor& color, double scale)
{
    static Workshop<QByteArray, QImage> textures(96);
    // madeira: tábuas compridas, com o veio na horizontal (384 x 112 px lógicos)
    const bool wood = material == Material::Wood;
    const int n = wood ? int(std::lround(384 * woodScale(scale))) : textureSize(material, scale);
    const int wide = wood ? int(std::lround(112 * woodScale(scale))) : n;
    const QByteArray key = QByteArray::number(int(material)) + '|' + QByteArray::number(color.rgb(), 16) + '|' + QByteArray::number(n);
    return textures.get(key, [&] {
        if (wood)
            return brand::woodTexture(n, wide, color.lighter(107), color.darker(114), 11, 1.0).convertToFormat(QImage::Format_RGB32);
        const auto grain = grainOf(material, n);
        QImage img(n, n, QImage::Format_RGB32);
        const int r = color.red(), g = color.green(), b = color.blue();
        for (int y = 0; y < n; ++y) {
            QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
            const quint16* f = &grain->v[size_t(y) * size_t(n)];
            for (int x = 0; x < n; ++x) {
                const int v = f[x];
                line[x] = qRgb(std::min(255, (r * v) >> 8), std::min(255, (g * v) >> 8), std::min(255, (b * v) >> 8));
            }
        }
        return img;
    });
}

int slabCorner(const SlabStyle& style, double scale)
{
    return int(std::ceil(cornerReach(resolved(style)) * density(scale)));
}

void warmSlab(QSizeF face, const SlabStyle& wanted, double scale)
{
    WarmPool* warm = warmPool();
    const double k = density(scale);
    const QSize size(int(std::lround(face.width() * k)), int(std::lround(face.height() * k)));
    if (!warm || size.width() < 3 || size.height() < 3)
        return;
    const SlabStyle s = resolved(wanted);
    const QByteArray id = mouldFor(s, size, k).id;
    if (!skins().has(id))
        warm->add({s, size, k, id});
}

void finishWarming()
{
    if (WarmPool* warm = warmPool())
        warm->finish();
}

Material materialFromName(const QString& name)
{
    if (name == QLatin1String("papelao"))
        return Material::Kraft;
    if (name == QLatin1String("folha"))
        return Material::Sheet;
    if (name == QLatin1String("madeira"))
        return Material::Wood;
    return Material::Card;
}

QColor faceColor(const SlabStyle& style) { return style.face.isValid() ? style.face : lookOf(style.material).face; }

QMarginsF slabMargins(const SlabStyle& s)
{
    const double h = s.elevation + s.thickness, blur = s.shadow > 0 ? blurFor(h) : 0.6, reach = s.shadow > 0 ? 1.0 : 0.0;
    return QMarginsF(std::ceil(blur * 1.6 + 2), std::ceil(blur * 1.2 + 2), std::ceil(s.thickness * kWallX + h * kThrowX * reach + blur * 2 + 2),
                     std::ceil(s.thickness * kWallY + h * kThrowY * reach + blur * 2 + 2));
}

QPointF pressOffset(const SlabStyle& style, double press)
{
    const double d = style.thickness * 0.75 * std::clamp(press, 0.0, 1.0);
    return {d * kWallX, d * kWallY};
}

namespace {

// A peça com o papel de verdade: montada com o molde, a textura e a luz.
void paintCrafted(QPainter* painter, const QRectF& face, const SlabStyle& s, double press, double scale)
{
    const double k = density(scale);
    const QRectF f = painter->transform().mapRect(face);
    const QRect F(int(std::lround(f.x())), int(std::lround(f.y())), int(std::lround(f.width())), int(std::lround(f.height())));
    if (F.width() < 3 || F.height() < 3)
        return;
    const std::shared_ptr<const Skin> skin = skinFor(s, F.size(), k);
    const QPointF pressed = pressOffset(s, press) * k;
    const QPoint off(int(std::lround(pressed.x())), int(std::lround(pressed.y())));
    const QRect top = F.translated(off); // a face, onde ela está agora
    const QRect clip = painter->hasClipping() ? painter->transform().mapRect(painter->clipBoundingRect()).toAlignedRect()
                                              : QRect(0, 0, painter->device()->width(), painter->device()->height());
    painter->save();
    painter->resetTransform();
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true); // só vale para os trechos que esticam
    // a base não sai do lugar: a parede encurta conforme a face desce
    const QRect under(top.x() - skin->pad.left(), top.y() - skin->pad.top(), F.width() - off.x() + skin->pad.left() + skin->pad.right(),
                      F.height() - off.y() + skin->pad.top() + skin->pad.bottom());
    if (s.shadowOnly) {
        skin->under.draw(painter, under, true, clip);
        painter->restore();
        return;
    }
    if (!skin->face.isNull()) { // peça pequena: sombra e parede, e a face pronta por cima
        skin->under.draw(painter, under, true, clip);
        painter->drawImage(top.topLeft() - QPoint(skin->bleed, skin->bleed), skin->face);
        painter->restore();
        return;
    }
    // peça grande: a textura corrida, recortada nas bordas, com a luz por cima; paredes, fundo e sombra entram por baixo
    const quint32 seed = brand::stableSeed(QStringLiteral("peca%1").arg(int(s.material) * 8 + s.variant));
    const QRect grown = top.adjusted(-skin->bleed, -skin->bleed, skin->bleed, skin->bleed);
    const QRect opening = top.adjusted(skin->rim, skin->rim, -skin->rim, -skin->rim);
    const bool mitre = skin->tray && s.material == Material::Wood;
    painter->setCompositionMode(QPainter::CompositionMode_Source);
    painter->setPen(Qt::NoPen);
    QBrush brush = materialBrush(s, s.face, k, seed);
    brush.setTransform(brush.transform() * QTransform::fromTranslate(top.x(), top.y()));
    if (!skin->tray) {
        painter->fillRect(grown.intersected(clip), brush);
    } else {
        const QRect in = opening.adjusted(skin->bleed + 1, skin->bleed + 1, -skin->bleed - 1, -skin->bleed - 1);
        const QRect bandT(grown.left(), grown.top(), grown.width(), in.top() - grown.top());
        const QRect bandB(grown.left(), in.bottom() + 1, grown.width(), grown.bottom() - in.bottom());
        const QRect bandL(grown.left(), in.top(), in.left() - grown.left(), in.height());
        const QRect bandR(in.right() + 1, in.top(), grown.right() - in.right(), in.height());
        painter->fillRect(bandT.intersected(clip), brush);
        painter->fillRect(bandB.intersected(clip), brush);
        if (mitre) { // as laterais da moldura têm o veio na vertical, até a meia-esquadria
            QBrush vertical = materialBrush(s, s.face, k, seed ^ 0x77u, true);
            vertical.setTransform(vertical.transform() * QTransform::fromTranslate(top.x(), top.y()));
            painter->fillRect(bandL.intersected(clip), vertical);
            painter->fillRect(bandR.intersected(clip), vertical);
            painter->setBrush(vertical);
            painter->drawPolygon(QPolygonF{QPointF(top.topLeft()), QPointF(opening.topLeft()), QPointF(in.topLeft()), QPointF(grown.left(), in.top()), QPointF(grown.left(), grown.top())});
            painter->drawPolygon(QPolygonF{QPointF(grown.right() + 1, grown.top()), QPointF(in.right() + 1, in.top()), QPointF(grown.right() + 1, in.top())});
            painter->drawPolygon(QPolygonF{QPointF(grown.left(), grown.bottom() + 1), QPointF(in.left(), in.bottom() + 1), QPointF(grown.left(), in.bottom() + 1)});
            painter->drawPolygon(QPolygonF{QPointF(grown.right() + 1, grown.bottom() + 1), QPointF(in.right() + 1, in.bottom() + 1), QPointF(grown.right() + 1, in.bottom() + 1)});
        } else {
            painter->fillRect(bandL.intersected(clip), brush);
            painter->fillRect(bandR.intersected(clip), brush);
        }
    }
    painter->setCompositionMode(QPainter::CompositionMode_SourceAtop);
    skin->shade.draw(painter, grown, skin->narrow, clip);
    painter->setCompositionMode(QPainter::CompositionMode_DestinationIn);
    skin->mask.draw(painter, grown, skin->narrow, clip);
    painter->setCompositionMode(QPainter::CompositionMode_DestinationOver);
    if (skin->tray && opening.width() > 2 && opening.height() > 2) {
        skin->inner.draw(painter, opening.adjusted(-skin->innerBleed, -skin->innerBleed, skin->innerBleed, skin->innerBleed), skin->narrow, clip);
        if (s.floor.isValid() && s.floor.alpha() > 0) {
            SlabStyle ground = s;
            ground.material = floorMaterial(s);
            QBrush floor = materialBrush(ground, s.floor, k, seed ^ 0x33u);
            floor.setTransform(floor.transform() * QTransform::fromTranslate(top.x(), top.y()));
            painter->fillRect(opening.intersected(clip), floor);
        }
    }
    skin->under.draw(painter, under, false, clip);
    painter->restore();
}

} // namespace

namespace {

QPainterPath roundedFace(const QRectF& r, double radius)
{
    QPainterPath path;
    const double c = std::clamp(radius, 0.0, std::min(r.width(), r.height()) / 2);
    path.addRoundedRect(r, c, c);
    return path;
}

// A peça chapada (LegibleLook): a parede numa cor só, a face lisa e o contorno firme. Não usa molde: é uma dúzia de formas.
void paintPlain(QPainter* p, const QRectF& face, const SlabStyle& s, double press, const LegibleLook& look)
{
    if (s.shadowOnly)
        return; // sem sombras macias em volta das letras
    const QPointF pressed = pressOffset(s, press), wall(s.thickness * kWallX, s.thickness * kWallY);
    const QRectF top = face.translated(pressed);
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    p->setPen(Qt::NoPen);
    if (s.thickness > 0.5) {
        p->setBrush(s.side);
        const QPointF run = wall - pressed;
        const int steps = std::max(1, int(std::ceil(std::max(run.x(), run.y()))));
        for (int i = steps; i > 0; --i)
            p->drawPath(roundedFace(top.translated(run * (double(i) / steps)), s.radius));
    }
    p->setBrush(s.face);
    p->drawPath(roundedFace(top, s.radius));
    if (s.recess > 0.5) { // bandeja: a borda fica com a cor da face e o vão com a do fundo
        const QRectF inside = top.adjusted(s.rim, s.rim, -s.rim, -s.rim);
        if (inside.width() > 2 && inside.height() > 2) {
            const QPainterPath hole = roundedFace(inside, std::max(0.0, s.radius - s.rim * 0.6));
            if (s.floor.isValid() && s.floor.alpha() > 0) {
                p->setBrush(s.floor);
                p->drawPath(hole);
            } else { // moldura aberta: o desenho aparece por trás
                p->setCompositionMode(QPainter::CompositionMode_Clear);
                p->drawPath(hole);
                p->setCompositionMode(QPainter::CompositionMode_SourceOver);
            }
            if (look.outline() > 0) {
                p->setBrush(Qt::NoBrush);
                p->setPen(QPen(look.outlineColor(), look.outline() * 0.75));
                p->drawPath(hole);
                p->setPen(Qt::NoPen);
            }
        }
    }
    p->restore();
}

// O contorno firme, por cima da peça pronta; a cor da seleção, mais grossa, vence.
void paintOutline(QPainter* p, const QRectF& face, const SlabStyle& s, double press, const LegibleLook& look)
{
    const bool chosen = s.accent.isValid() && s.accent.alpha() > 0 && s.accentWidth > 0;
    const double w = chosen ? std::max(s.accentWidth, look.outline()) : (s.thickness > 0.5 || s.recess > 0.5 ? look.outline() : 0);
    if (s.shadowOnly || w <= 0)
        return;
    p->save();
    p->setRenderHint(QPainter::Antialiasing, true);
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(chosen ? s.accent : look.outlineColor(), w));
    p->drawPath(roundedFace(face.translated(pressOffset(s, press)).adjusted(w / 2, w / 2, -w / 2, -w / 2), s.radius));
    p->restore();
}

} // namespace

void paintSlab(QPainter* painter, const QRectF& face, const SlabStyle& wanted, double press, double scale)
{
    const LegibleLook& look = *LegibleLook::instance();
    const SlabStyle s = resolved(wanted);
    if (look.plain()) {
        paintPlain(painter, face, s, press, look);
        paintOutline(painter, face, s, press, look);
        return;
    }
    paintCrafted(painter, face, s, press, scale);
    if (look.outline() > 0)
        paintOutline(painter, face, s, press, look);
}

int cachedSkins() { return skins().count(); }

void clearSkins() { skins().clear(); }

} // namespace flippad::papercraft
