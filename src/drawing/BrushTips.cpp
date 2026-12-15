#include "drawing/BrushTips.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <mutex>

#include <QCryptographicHash>
#include <QFile>
#include <QHash>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>

namespace flippad::tips {

namespace {

constexpr int kSide = 128;    // as pontas de fábrica são desenhadas em 128 x 128
constexpr double kPi = 3.14159265358979323846;

// Sorteio DETERMINÍSTICO (xorshift): o mesmo desenho em toda plataforma e compilador (as distribuições da biblioteca
// padrão não garantem isso).
struct Rng {
    quint32 s;
    explicit Rng(quint32 seed) : s(seed ? seed : 0x9e3779b9u) {}
    double next()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return double(s & 0xffffffu) / double(0x1000000);
    }
    double range(double a, double b) { return a + (b - a) * next(); }
};

using Painter = std::function<void(QPainter&, Rng&)>;

struct Builtin {
    const char* name;  // id = "flippad.tip.<name>@1"
    const char* label;
    const char* category;
    Painter paint;
};

void disc(QPainter& p, double x, double y, double r)
{
    p.drawEllipse(QPointF(x, y), r, r);
}

// Cada sorteio numa instrução própria: a ordem de avaliação dos argumentos de uma função não é definida em C++ (o
// mesmo código sortearia em ordens diferentes em compiladores diferentes).
QPointF randomPoint(Rng& rng, double x0, double x1, double y0, double y1)
{
    const double x = rng.range(x0, x1);
    const double y = rng.range(y0, y1);
    return QPointF(x, y);
}

void randomDisc(QPainter& p, Rng& rng, double x0, double x1, double y0, double y1, double r0, double r1)
{
    const QPointF c = randomPoint(rng, x0, x1, y0, y1);
    const double r = rng.range(r0, r1);
    disc(p, c.x(), c.y(), r);
}

// Borda irregular: um polígono em volta de (cx, cy) com o raio variando
QPainterPath roughBlob(Rng& rng, double cx, double cy, double r, double rough, int points = 48)
{
    QPainterPath path;
    for (int i = 0; i < points; ++i) {
        const double a = 2 * kPi * i / points;
        const double rr = r * (1.0 - rough * rng.next());
        const QPointF pt(cx + std::cos(a) * rr, cy + std::sin(a) * rr);
        if (i == 0)
            path.moveTo(pt);
        else
            path.lineTo(pt);
    }
    path.closeSubpath();
    return path;
}

void speckle(QPainter& p, Rng& rng, double cx, double cy, double r, int count, double minDot, double maxDot)
{
    for (int i = 0; i < count; ++i) {
        const double a = rng.range(0, 2 * kPi);
        const double d = r * std::sqrt(rng.next());
        const double dot = rng.range(minDot, maxDot);
        disc(p, cx + std::cos(a) * d, cy + std::sin(a) * d, dot);
    }
}

const QList<Builtin>& builtins()
{
    static const QList<Builtin> list = {
        // ---------------------------------------------------------------------------------------------- Natureza
        {"grama", "Grama", "Natureza", [](QPainter& p, Rng& rng) {
             for (int i = 0; i < 9; ++i) { // lâminas finas que se curvam
                 const double x = 20 + i * 11 + rng.range(-4, 4);
                 const double h = rng.range(55, 105);
                 const double lean = rng.range(-22, 22);
                 QPainterPath blade;
                 blade.moveTo(x - 4, 124);
                 blade.quadTo(x + lean * 0.3, 124 - h * 0.6, x + lean, 124 - h);
                 blade.quadTo(x + lean * 0.3 + 3, 124 - h * 0.55, x + 4, 124);
                 blade.closeSubpath();
                 p.drawPath(blade);
             }
         }},
        {"folha", "Folha", "Natureza", [](QPainter& p, Rng&) {
             QPainterPath leaf;
             leaf.moveTo(64, 8);
             leaf.cubicTo(118, 40, 108, 96, 64, 120);
             leaf.cubicTo(20, 96, 10, 40, 64, 8);
             p.drawPath(leaf);
             p.setCompositionMode(QPainter::CompositionMode_Clear); // a nervura central
             p.setPen(QPen(Qt::black, 3));
             p.drawLine(QPointF(64, 18), QPointF(64, 112));
         }},
        {"arvore", "Árvore", "Natureza", [](QPainter& p, Rng& rng) {
             p.drawRect(QRectF(58, 78, 12, 48)); // tronco
             for (int i = 0; i < 7; ++i)
                 randomDisc(p, rng, 38, 90, 24, 68, 18, 28);
         }},
        {"flor", "Flor", "Natureza", [](QPainter& p, Rng&) {
             for (int i = 0; i < 6; ++i) {
                 p.save();
                 p.translate(64, 64);
                 p.rotate(i * 60);
                 p.drawEllipse(QPointF(0, -32), 15, 28);
                 p.restore();
             }
             p.setCompositionMode(QPainter::CompositionMode_Clear);
             disc(p, 64, 64, 12);
             p.setCompositionMode(QPainter::CompositionMode_SourceOver);
             disc(p, 64, 64, 8);
         }},
        {"arbusto", "Arbusto", "Natureza", [](QPainter& p, Rng& rng) {
             for (int i = 0; i < 12; ++i)
                 randomDisc(p, rng, 24, 104, 50, 102, 14, 24);
             p.drawRect(QRectF(16, 96, 96, 26));
         }},
        {"nuvem", "Nuvem", "Natureza", [](QPainter& p, Rng&) {
             disc(p, 44, 72, 24);
             disc(p, 70, 56, 32);
             disc(p, 96, 72, 22);
             p.drawRoundedRect(QRectF(20, 70, 98, 26), 13, 13);
         }},
        {"pedra", "Pedra", "Natureza", [](QPainter& p, Rng& rng) {
             QPainterPath stone;
             for (int i = 0; i < 9; ++i) {
                 const double a = 2 * kPi * i / 9;
                 const double rx = rng.range(40, 58);
                 const double ry = rng.range(30, 44);
                 const QPointF pt(64 + std::cos(a) * rx, 70 + std::sin(a) * ry);
                 i == 0 ? stone.moveTo(pt) : stone.lineTo(pt);
             }
             stone.closeSubpath();
             p.drawPath(stone);
         }},
        {"planta", "Planta", "Natureza", [](QPainter& p, Rng&) {
             p.setPen(QPen(Qt::white, 5, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(64, 124), QPointF(64, 14));
             p.setPen(Qt::NoPen);
             for (int i = 0; i < 4; ++i) {
                 const double y = 100 - i * 24, side = i % 2 ? 1 : -1;
                 p.save();
                 p.translate(64, y);
                 p.rotate(side * 50);
                 p.drawEllipse(QPointF(0, -18), 8, 18);
                 p.restore();
             }
         }},
        {"galho", "Galho", "Natureza", [](QPainter& p, Rng& rng) {
             const std::function<void(QPointF, double, double, int)> branch = [&](QPointF from, double angle, double len, int depth) {
                 const QPointF to(from.x() + std::cos(angle) * len, from.y() - std::sin(angle) * len);
                 p.setPen(QPen(Qt::white, 2.0 + depth * 2.0, Qt::SolidLine, Qt::RoundCap));
                 p.drawLine(from, to);
                 if (depth > 0) {
                     const double left = rng.range(0.3, 0.6);
                     branch(to, angle + left, len * 0.7, depth - 1);
                     const double right = rng.range(0.3, 0.6);
                     branch(to, angle - right, len * 0.7, depth - 1);
                 }
             };
             branch(QPointF(64, 124), kPi / 2, 42, 3);
         }},
        // ---------------------------------------------------------------------------------------------- Cenários
        {"predio", "Prédio", "Cenários", [](QPainter& p, Rng&) {
             p.drawRect(QRectF(34, 8, 60, 118));
             p.setCompositionMode(QPainter::CompositionMode_Clear);
             for (int r = 0; r < 7; ++r)
                 for (int c = 0; c < 3; ++c)
                     p.drawRect(QRectF(42 + c * 17, 16 + r * 15, 10, 9));
         }},
        {"casa", "Casa", "Cenários", [](QPainter& p, Rng&) {
             QPainterPath roof;
             roof.moveTo(10, 62);
             roof.lineTo(64, 14);
             roof.lineTo(118, 62);
             roof.closeSubpath();
             p.drawPath(roof);
             p.drawRect(QRectF(22, 60, 84, 64));
             p.setCompositionMode(QPainter::CompositionMode_Clear);
             p.drawRect(QRectF(56, 88, 18, 36)); // porta
             p.drawRect(QRectF(32, 74, 16, 14));
             p.drawRect(QRectF(82, 74, 16, 14));
         }},
        {"janela", "Janela", "Cenários", [](QPainter& p, Rng&) {
             p.setPen(QPen(Qt::white, 8));
             p.setBrush(Qt::NoBrush);
             p.drawRect(QRectF(20, 16, 88, 96));
             p.drawLine(QPointF(64, 16), QPointF(64, 112));
             p.drawLine(QPointF(20, 64), QPointF(108, 64));
         }},
        {"cerca", "Cerca", "Cenários", [](QPainter& p, Rng&) {
             for (int i = 0; i < 4; ++i) {
                 QPainterPath picket;
                 const double x = 10 + i * 30;
                 picket.moveTo(x, 124);
                 picket.lineTo(x, 34);
                 picket.lineTo(x + 9, 22);
                 picket.lineTo(x + 18, 34);
                 picket.lineTo(x + 18, 124);
                 picket.closeSubpath();
                 p.drawPath(picket);
             }
             p.drawRect(QRectF(4, 52, 120, 8));
             p.drawRect(QRectF(4, 94, 120, 8));
         }},
        {"poste", "Poste", "Cenários", [](QPainter& p, Rng&) {
             p.drawRect(QRectF(60, 30, 8, 96));
             p.drawRect(QRectF(48, 120, 32, 6));
             p.drawRoundedRect(QRectF(44, 8, 40, 26), 8, 8);
         }},
        {"montanha", "Montanha", "Cenários", [](QPainter& p, Rng&) {
             QPainterPath m;
             m.moveTo(2, 124);
             m.lineTo(48, 30);
             m.lineTo(70, 62);
             m.lineTo(88, 40);
             m.lineTo(126, 124);
             m.closeSubpath();
             p.drawPath(m);
             p.setCompositionMode(QPainter::CompositionMode_Clear); // a neve: um recorte no pico
             QPainterPath snow;
             snow.moveTo(48, 30);
             snow.lineTo(62, 58);
             snow.lineTo(54, 52);
             snow.lineTo(46, 60);
             snow.lineTo(38, 50);
             snow.closeSubpath();
             p.drawPath(snow);
         }},
        {"estrela", "Estrela", "Cenários", [](QPainter& p, Rng&) {
             QPainterPath star;
             for (int i = 0; i < 10; ++i) {
                 const double a = -kPi / 2 + i * kPi / 5, r = i % 2 ? 24 : 60;
                 const QPointF pt(64 + std::cos(a) * r, 68 + std::sin(a) * r);
                 i == 0 ? star.moveTo(pt) : star.lineTo(pt);
             }
             star.closeSubpath();
             p.drawPath(star);
         }},
        {"ornamento", "Ornamento", "Cenários", [](QPainter& p, Rng&) {
             p.setPen(QPen(Qt::white, 7, Qt::SolidLine, Qt::RoundCap));
             p.setBrush(Qt::NoBrush);
             QPainterPath s;
             s.moveTo(10, 64);
             s.cubicTo(30, 10, 60, 10, 64, 64);
             s.cubicTo(68, 118, 98, 118, 118, 64);
             p.drawPath(s);
             p.setPen(Qt::NoPen);
             p.setBrush(Qt::white);
             disc(p, 36, 46, 9);
             disc(p, 92, 82, 9);
         }},
        // ---------------------------------------------------------------------------------------------- Texturas
        {"aquarela", "Aquarela", "Texturas", [](QPainter& p, Rng& rng) {
             p.setOpacity(0.35);
             for (int i = 0; i < 6; ++i) {
                 const QPointF c = randomPoint(rng, 56, 72, 56, 72);
                 p.drawPath(roughBlob(rng, c.x(), c.y(), 56 - i * 4, 0.18));
             }
             p.setOpacity(1.0);
         }},
        {"tinta", "Tinta", "Texturas", [](QPainter& p, Rng& rng) {
             p.drawPath(roughBlob(rng, 64, 64, 36, 0.25));
             speckle(p, rng, 64, 64, 60, 18, 2, 6);
         }},
        {"carvao", "Carvão", "Texturas", [](QPainter& p, Rng& rng) {
             p.setClipPath(roughBlob(rng, 64, 64, 60, 0.3));
             speckle(p, rng, 64, 64, 62, 900, 0.8, 2.4);
         }},
        {"giz", "Giz", "Texturas", [](QPainter& p, Rng& rng) {
             p.setClipPath(roughBlob(rng, 64, 64, 58, 0.15));
             speckle(p, rng, 64, 64, 60, 1300, 0.6, 1.8);
         }},
        {"grafite", "Grafite", "Texturas", [](QPainter& p, Rng& rng) {
             p.setClipPath(roughBlob(rng, 64, 64, 56, 0.08));
             p.setOpacity(0.8);
             speckle(p, rng, 64, 64, 58, 2200, 0.4, 1.0);
         }},
        {"pastel", "Pastel", "Texturas", [](QPainter& p, Rng& rng) {
             QPainterPath body;
             body.addRoundedRect(QRectF(14, 30, 100, 68), 20, 20);
             p.setClipPath(body);
             speckle(p, rng, 64, 64, 64, 1700, 0.8, 2.2);
         }},
        {"ruido", "Ruído analógico", "Texturas", [](QPainter& p, Rng& rng) {
             for (int i = 0; i < 1600; ++i) {
                 p.setOpacity(rng.range(0.2, 1.0));
                 randomDisc(p, rng, 4, 124, 4, 124, 0.4, 1.3);
             }
             p.setOpacity(1.0);
         }},
        {"papel", "Papel", "Texturas", [](QPainter& p, Rng& rng) {
             p.setBrush(Qt::NoBrush);
             for (int i = 0; i < 90; ++i) { // fibras
                 p.setPen(QPen(Qt::white, rng.range(0.6, 1.6)));
                 p.setOpacity(rng.range(0.3, 0.9));
                 const QPointF a = randomPoint(rng, 4, 124, 4, 124);
                 const double ang = rng.range(0, kPi);
                 const double len = rng.range(8, 26);
                 p.drawLine(a, a + QPointF(std::cos(ang) * len, std::sin(ang) * len));
             }
             p.setOpacity(1.0);
         }},
        {"riscos", "Riscos", "Texturas", [](QPainter& p, Rng& rng) {
             p.setBrush(Qt::NoBrush);
             for (int i = 0; i < 26; ++i) {
                 p.setPen(QPen(Qt::white, rng.range(0.8, 2.2), Qt::SolidLine, Qt::RoundCap));
                 const double y = rng.range(10, 118);
                 const double x = rng.range(4, 30);
                 const double dx = rng.range(60, 96);
                 const double dy = rng.range(-16, 16);
                 p.drawLine(QPointF(x, y), QPointF(x + dx, y + dy));
             }
         }},
        {"grunge", "Grunge", "Texturas", [](QPainter& p, Rng& rng) {
             for (int i = 0; i < 9; ++i) {
                 const QPointF c = randomPoint(rng, 20, 108, 20, 108);
                 const double r = rng.range(8, 22);
                 p.drawPath(roughBlob(rng, c.x(), c.y(), r, 0.5, 20));
             }
             speckle(p, rng, 64, 64, 62, 160, 0.8, 2.5);
         }},
        // ---------------------------------------------------------------------------------------------- Elementos
        {"corrente", "Elo de corrente", "Elementos", [](QPainter& p, Rng&) {
             p.setBrush(Qt::NoBrush);
             p.setPen(QPen(Qt::white, 12));
             p.drawRoundedRect(QRectF(20, 40, 88, 48), 24, 24);
         }},
        {"escama", "Escama", "Elementos", [](QPainter& p, Rng&) {
             p.setBrush(Qt::NoBrush);
             p.setPen(QPen(Qt::white, 8, Qt::SolidLine, Qt::RoundCap));
             p.drawArc(QRectF(16, 16, 96, 96), 200 * 16, 140 * 16);
         }},
        {"folhagem", "Folhagem", "Elementos", [](QPainter& p, Rng& rng) {
             for (int i = 0; i < 5; ++i) {
                 p.save();
                 p.translate(randomPoint(rng, 40, 88, 40, 88));
                 p.rotate(rng.range(0, 360));
                 p.drawEllipse(QPointF(0, 0), 10, 22);
                 p.restore();
             }
         }},
        {"estrelinha", "Estrelinha", "Elementos", [](QPainter& p, Rng&) {
             QPainterPath sparkle; // brilho de 4 pontas
             sparkle.moveTo(64, 6);
             sparkle.quadTo(70, 58, 122, 64);
             sparkle.quadTo(70, 70, 64, 122);
             sparkle.quadTo(58, 70, 6, 64);
             sparkle.quadTo(58, 58, 64, 6);
             p.drawPath(sparkle);
         }},
        {"ponto", "Ponto", "Elementos", [](QPainter& p, Rng&) { disc(p, 64, 64, 40); }},
        {"losango", "Padrão losango", "Elementos", [](QPainter& p, Rng&) {
             QPainterPath d;
             d.moveTo(64, 8);
             d.lineTo(120, 64);
             d.lineTo(64, 120);
             d.lineTo(8, 64);
             d.closeSubpath();
             p.drawPath(d);
             p.setCompositionMode(QPainter::CompositionMode_Clear);
             disc(p, 64, 64, 16);
         }},
    };
    return list;
}

QString builtinId(const char* name)
{
    return QStringLiteral("flippad.tip.%1@1").arg(QString::fromLatin1(name));
}

quint32 seedFor(const char* name)
{
    quint32 h = 2166136261u; // FNV-1a: igual em toda plataforma (qHash varia)
    for (const char* c = name; *c; ++c)
        h = (h ^ quint32(uchar(*c))) * 16777619u;
    return h;
}

QImage toAlpha(const QImage& argb)
{
    QImage out(argb.size(), QImage::Format_Alpha8);
    for (int y = 0; y < argb.height(); ++y) {
        const QRgb* src = reinterpret_cast<const QRgb*>(argb.constScanLine(y));
        uchar* dst = out.scanLine(y);
        for (int x = 0; x < argb.width(); ++x)
            dst[x] = uchar(qAlpha(src[x]));
    }
    return out;
}

QImage drawBuiltin(const Builtin& b)
{
    QImage img(kSide, kSide, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    Rng rng(seedFor(b.name));
    b.paint(p, rng);
    p.end();
    return toAlpha(img);
}

struct Registry {
    std::mutex mutex;
    QHash<QString, QImage> masks;
};

Registry& registry()
{
    static Registry r;
    return r;
}

// Corta as bordas vazias e reduz para caber em kMaxSide
QImage normalize(const QImage& alpha)
{
    int x0 = alpha.width(), y0 = alpha.height(), x1 = -1, y1 = -1;
    for (int y = 0; y < alpha.height(); ++y) {
        const uchar* row = alpha.constScanLine(y);
        for (int x = 0; x < alpha.width(); ++x)
            if (row[x] > 2) {
                x0 = std::min(x0, x);
                x1 = std::max(x1, x);
                y0 = std::min(y0, y);
                y1 = std::max(y1, y);
            }
    }
    if (x1 < 0)
        return {};
    QImage cropped = alpha.copy(QRect(QPoint(x0, y0), QPoint(x1, y1)));
    if (cropped.width() > kMaxSide || cropped.height() > kMaxSide) {
        // reduz pelo canal alfa (Alpha8 não escala bem com suavização em todas as versões do Qt): passa por ARGB
        QImage argb(cropped.size(), QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < cropped.height(); ++y) {
            const uchar* src = cropped.constScanLine(y);
            QRgb* dst = reinterpret_cast<QRgb*>(argb.scanLine(y));
            for (int x = 0; x < cropped.width(); ++x)
                dst[x] = qRgba(src[x], src[x], src[x], src[x]);
        }
        cropped = toAlpha(argb.scaled(kMaxSide, kMaxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    return cropped;
}

} // namespace

int userTipCount()
{
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    int n = 0;
    for (auto it = r.masks.cbegin(); it != r.masks.cend(); ++it)
        n += isBuiltin(it.key()) ? 0 : 1;
    return n;
}

QList<TipInfo> builtin()
{
    QList<TipInfo> out;
    for (const Builtin& b : builtins())
        out.append(TipInfo{builtinId(b.name), QString::fromUtf8(b.label), QString::fromUtf8(b.category)});
    return out;
}

bool isBuiltin(const QString& id)
{
    return id.startsWith(QLatin1String("flippad.tip."));
}

QImage mask(const QString& id)
{
    if (id.isEmpty())
        return {};
    Registry& r = registry();
    {
        std::lock_guard<std::mutex> lock(r.mutex);
        const auto it = r.masks.constFind(id);
        if (it != r.masks.cend())
            return it.value();
    }
    if (!isBuiltin(id))
        return {};
    for (const Builtin& b : builtins())
        if (builtinId(b.name) == id) {
            const QImage drawn = drawBuiltin(b); // fora da trava (é o trabalho pesado)
            std::lock_guard<std::mutex> lock(r.mutex);
            return *r.masks.insert(id, drawn);
        }
    return {};
}

bool known(const QString& id)
{
    return !mask(id).isNull();
}

QByteArray encode(const QImage& alpha8)
{
    QByteArray raw("FTIP");
    const auto u16 = [&](int v) {
        raw.append(char(v & 0xff));
        raw.append(char((v >> 8) & 0xff));
    };
    u16(alpha8.width());
    u16(alpha8.height());
    for (int y = 0; y < alpha8.height(); ++y)
        raw.append(reinterpret_cast<const char*>(alpha8.constScanLine(y)), alpha8.width());
    return qCompress(raw, 9);
}

QImage decode(const QByteArray& data, QString* error)
{
    const auto fail = [&](const QString& why) {
        if (error)
            *error = why;
        return QImage();
    };
    if (data.size() > 4 * 1024 * 1024)
        return fail(QStringLiteral("ponta grande demais"));
    const QByteArray raw = qUncompress(data);
    if (raw.size() < 8 || !raw.startsWith("FTIP"))
        return fail(QStringLiteral("ponta de pincel inválida"));
    const auto u16 = [&](int at) { return int(uchar(raw[at])) | (int(uchar(raw[at + 1])) << 8); };
    const int w = u16(4), h = u16(6);
    if (w < 1 || h < 1 || w > kMaxSide || h > kMaxSide || raw.size() != 8 + qsizetype(w) * h)
        return fail(QStringLiteral("ponta de pincel com tamanho inválido"));
    QImage img(w, h, QImage::Format_Alpha8);
    for (int y = 0; y < h; ++y)
        memcpy(img.scanLine(y), raw.constData() + 8 + qsizetype(y) * w, size_t(w));
    return img;
}

QString idFor(const QImage& alpha8)
{
    return QStringLiteral("sha1-") + QString::fromLatin1(QCryptographicHash::hash(encode(alpha8), QCryptographicHash::Sha1).toHex());
}

bool registerEncoded(const QString& id, const QByteArray& data, QString* error)
{
    if (isBuiltin(id)) // as de fábrica vêm do código; o que estiver guardado com esse nome é ignorado
        return true;
    const QImage img = decode(data, error);
    if (img.isNull())
        return false;
    if (idFor(img) != id) {
        if (error)
            *error = QStringLiteral("a ponta \"%1\" não confere com o conteúdo").arg(id);
        return false;
    }
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.masks.insert(id, img);
    return true;
}

QString addImage(const QImage& image, QString* error)
{
    if (image.isNull()) {
        if (error)
            *error = QStringLiteral("a imagem está vazia");
        return {};
    }
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    QImage alpha(argb.size(), QImage::Format_Alpha8);
    const bool hasAlpha = argb.hasAlphaChannel() && [&] {
        for (int y = 0; y < argb.height(); ++y) {
            const QRgb* row = reinterpret_cast<const QRgb*>(argb.constScanLine(y));
            for (int x = 0; x < argb.width(); ++x)
                if (qAlpha(row[x]) < 250)
                    return true;
        }
        return false;
    }();
    for (int y = 0; y < argb.height(); ++y) {
        const QRgb* src = reinterpret_cast<const QRgb*>(argb.constScanLine(y));
        uchar* dst = alpha.scanLine(y);
        for (int x = 0; x < argb.width(); ++x) {
            const int lum = (qRed(src[x]) * 299 + qGreen(src[x]) * 587 + qBlue(src[x]) * 114) / 1000;
            // com transparência: o alfa (a cor não importa: a ponta pinta na cor do pincel); sem: o escuro pinta
            dst[x] = uchar(hasAlpha ? qAlpha(src[x]) : 255 - lum);
        }
    }
    const QImage tip = normalize(alpha);
    if (tip.isNull()) {
        if (error)
            *error = hasAlpha ? QStringLiteral("a imagem é toda transparente") : QStringLiteral("a imagem é toda branca");
        return {};
    }
    const QString id = idFor(tip);
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.masks.insert(id, tip);
    return id;
}

QString addFile(const QString& path, QString* error)
{
    QFile f(path);
    if (f.size() > kMaxImportBytes) {
        if (error)
            *error = QStringLiteral("arquivo grande demais para ponta de pincel (máximo 16 MB)");
        return {};
    }
    QImageReader reader(path);
    reader.setAutoTransform(true);
    reader.setAllocationLimit(256);
    const QImage img = reader.read();
    if (img.isNull()) {
        if (error)
            *error = QStringLiteral("não é uma imagem que este aparelho lê (%1)").arg(reader.errorString());
        return {};
    }
    return addImage(img, error);
}

} // namespace flippad::tips
