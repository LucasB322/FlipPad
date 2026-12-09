#include "brand/SplashScenes.h"

#include <QHash>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "brand/SvgArt.h"
#include "brand/Textures.h"
#include "domain/MathConstants.h"

namespace flippad::brand {

namespace {

// ------------------------------------------------------------------ paleta e tempo
const QColor kInk(0x2A, 0x2F, 0x45);
const QColor kPaper(0xFB, 0xF5, 0xE6);
const QColor kCream(0xFF, 0xF9, 0xEC);
const QColor kStar(0xFF, 0xD2, 0x3F);
const QColor kOrange(0xFF, 0x9F, 0x1C);
const QColor kBlue(0x3C, 0x8D, 0xFF);
const QColor kGreen(0x5C, 0xC4, 0x6B);
const QColor kRed(0xE8, 0x55, 0x3C);
const QColor kPink(0xFF, 0x8F, 0xA3);
const QColor kSkin(0xF5, 0xC9, 0xA3);
const QColor kNight(0x15, 0x20, 0x42);
const QColor kNight2(0x24, 0x33, 0x66);

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }
double span(double t, double a, double b) { return b > a ? clamp01((t - a) / (b - a)) : (t >= b ? 1.0 : 0.0); }
double smooth(double x) { x = clamp01(x); return x * x * (3 - 2 * x); }
double easeOut(double x) { x = clamp01(x); return 1 - (1 - x) * (1 - x); }
double easeOutBack(double x)
{
    x = clamp01(x);
    const double c1 = 1.70158, c3 = c1 + 1;
    return 1 + c3 * std::pow(x - 1, 3) + c1 * std::pow(x - 1, 2);
}
QPointF lerp(QPointF a, QPointF b, double t) { return a + (b - a) * t; }
QPointF bezier(QPointF a, QPointF b, QPointF c, QPointF d, double t)
{
    const double u = 1 - t;
    return a * (u * u * u) + b * (3 * u * u * t) + c * (3 * u * t * t) + d * (t * t * t);
}
QColor withAlpha(QColor c, double a)
{
    c.setAlphaF(float(clamp01(a) * c.alphaF()));
    return c;
}

SvgArt art(const char* name)
{
    // as ilustrações vêm do cache do SvgArt (dados compartilhados: copiar custa só um ponteiro)
    return SvgArt::load(QStringLiteral(":/branding/") + QLatin1String(name));
}

// ------------------------------------------------------------------ composição comum
struct Layout {
    QRectF stage;  // onde a cena acontece e o símbolo aparece
    QRectF name;   // o nome, embaixo
    QRectF bar;    // o indicador de progresso
};

Layout layoutFor(const QSizeF& size)
{
    const double W = size.width(), H = size.height();
    const double unit = std::min(W * 0.92, H * 0.62);
    const double side = unit * 0.78;
    const SvgArt& name = art("logo-nome.svg");
    const double nameAspect = name.viewBox().height() > 0 ? name.viewBox().width() / name.viewBox().height() : 4.0;
    const double nameW = std::min(side * 1.15, W * 0.86);
    const double nameH = nameW / nameAspect;
    const double barH = std::max(12.0, side * 0.055);
    const double gap = side * 0.06;
    const double total = side + gap + nameH + gap * 1.4 + barH;
    const double top = (H - total) / 2;
    Layout l;
    l.stage = QRectF((W - side) / 2, top, side, side);
    l.name = QRectF((W - nameW) / 2, l.stage.bottom() + gap, nameW, nameH);
    l.bar = QRectF((W - side * 0.9) / 2, l.name.bottom() + gap * 1.4, side * 0.9, barH);
    return l;
}

void paintName(QPainter& p, const Layout& l, double t, bool dark)
{
    const SvgArt& name = art(dark ? "logo-nome-fundo-escuro.svg" : "logo-nome.svg");
    // o nome entra logo no começo e fica legível até o fim
    name.paintFaded(p, name.fitTransform(l.name), smooth(span(t, 0.05, 0.3)));
}

QTransform symbolTransform(const Layout& l, double scale = 1.0, QPointF offset = {})
{
    const SvgArt& sym = art("logo-simbolo.svg");
    const QRectF r = l.stage;
    const QPointF c = r.center() + offset;
    const QRectF target(c.x() - r.width() * scale / 2, c.y() - r.height() * scale / 2, r.width() * scale, r.height() * scale);
    return sym.fitTransform(target);
}

// estrela arredondada (pontas suaves), centrada na origem
QPainterPath starPath(double R, double inner = 0.5)
{
    std::array<QPointF, 10> v;
    for (int k = 0; k < 10; ++k) {
        const double r = k % 2 == 0 ? R : R * inner;
        const double a = (-90 + 36 * k) * kPi / 180;
        v[size_t(k)] = QPointF(r * std::cos(a), r * std::sin(a));
    }
    QPainterPath path;
    const double f = 0.2;
    for (int k = 0; k < 10; ++k) {
        const QPointF cur = v[size_t(k)], prev = v[size_t((k + 9) % 10)], next = v[size_t((k + 1) % 10)];
        const QPointF a = cur + (prev - cur) * f, b = cur + (next - cur) * f;
        if (k == 0)
            path.moveTo(a);
        else
            path.lineTo(a);
        path.quadTo(cur, b);
    }
    path.closeSubpath();
    return path;
}

// a estrela que ganhou vida (com rosto). blink 0 = olhos abertos, 1 = fechados
void drawLivingStar(QPainter& p, QPointF c, double R, double rotDeg, double sx, double sy, double alpha, double blink = 0,
                    double fill = 1.0, bool face = true)
{
    if (alpha <= 0 || R <= 0.5)
        return;
    p.save();
    p.translate(c);
    p.rotate(rotDeg);
    p.scale(sx, sy);
    const QPainterPath star = starPath(R);
    p.fillPath(star, withAlpha(kStar, alpha * fill));
    p.setPen(QPen(withAlpha(kInk, alpha), R * 0.13, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(star);
    if (face && fill > 0.3) {
        const double eyeH = std::max(0.02, R * 0.11 * (1 - blink));
        p.setPen(Qt::NoPen);
        p.setBrush(withAlpha(kInk, alpha));
        p.drawEllipse(QPointF(-R * 0.2, -R * 0.02), R * 0.065, eyeH);
        p.drawEllipse(QPointF(R * 0.2, -R * 0.05), R * 0.065, eyeH);
        p.setBrush(withAlpha(kPink, alpha * 0.7));
        p.drawEllipse(QPointF(-R * 0.33, R * 0.15), R * 0.09, R * 0.055);
        p.drawEllipse(QPointF(R * 0.33, R * 0.12), R * 0.09, R * 0.055);
        QPainterPath smile;
        smile.moveTo(-R * 0.16, R * 0.16);
        smile.quadTo(0, R * 0.32, R * 0.16, R * 0.14);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(withAlpha(kInk, alpha), R * 0.075, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(smile);
        p.setPen(QPen(withAlpha(Qt::white, alpha * 0.8), R * 0.07, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(-R * 0.5, -R * 0.22), QPointF(-R * 0.34, -R * 0.38));
    }
    p.restore();
}

// lápis com a ponta em `tip`, apontando para `tip` a partir da direção `angleDeg` (onde fica a borracha)
void drawPencil(QPainter& p, QPointF tip, double angleDeg, double L, bool hand)
{
    p.save();
    p.translate(tip);
    p.rotate(angleDeg);
    const double w = L * 0.075;
    const QPen ink(kInk, std::max(1.2, L * 0.022), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(ink);
    QPolygonF cone{QPointF(0, 0), QPointF(L * 0.18, -w), QPointF(L * 0.18, w)};
    p.setBrush(QColor(0xF3, 0xCF, 0xA0));
    p.drawPolygon(cone);
    p.setBrush(kInk);
    p.drawPolygon(QPolygonF{QPointF(0, 0), QPointF(L * 0.06, -w * 0.33), QPointF(L * 0.06, w * 0.33)});
    p.setBrush(QColor(0xFF, 0xC8, 0x3D));
    p.drawRect(QRectF(L * 0.18, -w, L * 0.64, 2 * w));
    p.setBrush(QColor(0xC9, 0xCE, 0xD6));
    p.drawRect(QRectF(L * 0.82, -w, L * 0.08, 2 * w));
    p.setBrush(QColor(0xF4, 0x9A, 0xAE));
    p.drawRoundedRect(QRectF(L * 0.9, -w, L * 0.1, 2 * w), w * 0.5, w * 0.5);
    if (hand) { // a mão (luva de desenho animado) segurando o lápis
        p.setBrush(kSkin);
        p.drawEllipse(QPointF(L * 0.38, w * 1.4), L * 0.15, L * 0.11);
        p.drawEllipse(QPointF(L * 0.27, -w * 0.4), L * 0.06, L * 0.045);
        p.drawEllipse(QPointF(L * 0.5, w * 2.6), L * 0.1, L * 0.06);
    }
    p.restore();
}

// --- indicadores de progresso: determinado (0..1) ou indeterminado (< 0, anima com t)
void barPencil(QPainter& p, const QRectF& bar, double progress, double t, const QColor& line)
{
    const double y = bar.center().y();
    p.setPen(QPen(withAlpha(line, 0.25), bar.height() * 0.5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(bar.left(), y), QPointF(bar.right(), y));
    QPen graphite(line, bar.height() * 0.55, Qt::SolidLine, Qt::RoundCap);
    p.setPen(graphite);
    double a, b;
    if (progress >= 0) {
        a = bar.left();
        b = bar.left() + bar.width() * clamp01(progress);
    } else { // um rabisco curto indo e voltando
        const double phase = 0.5 + 0.5 * std::sin(t * 2.8);
        const double len = bar.width() * 0.22;
        a = bar.left() + (bar.width() - len) * phase;
        b = a + len;
    }
    if (b > a + 0.5) {
        QPainterPath scribble;
        scribble.moveTo(a, y);
        const int steps = std::max(2, int((b - a) / 6));
        for (int k = 1; k <= steps; ++k) {
            const double x = a + (b - a) * k / steps;
            scribble.lineTo(x, y + std::sin(x * 0.35) * bar.height() * 0.12);
        }
        p.drawPath(scribble);
        drawPencil(p, QPointF(b, y), -35, bar.height() * 4.2, false);
    }
}

// ------------------------------------------------------------------ fundos
void paperBackground(QPainter& p, const QSizeF& size, bool ruled)
{
    const QRectF r(QPointF(0, 0), size);
    p.fillRect(r, QBrush(sharedTexture(QStringLiteral("papel"), kPaper, kPaper, 1.2)));
    if (!ruled)
        return;
    p.setPen(QPen(QColor(0xD7, 0xE6, 0xF2), 1.2));
    const double step = std::max(18.0, std::min(size.width(), size.height()) / 22);
    for (double y = step * 2; y < size.height(); y += step)
        p.drawLine(QPointF(0, y), QPointF(size.width(), y));
    p.setPen(QPen(QColor(0xF2, 0xA5, 0x9C), 1.5));
    p.drawLine(QPointF(step * 2.2, 0), QPointF(step * 2.2, size.height()));
}

// ================================================================== 1. A estrela desenhada (3 s)
void sceneStar(QPainter& p, const QSizeF& size, double t, double progress)
{
    paperBackground(p, size, true);
    const Layout l = layoutFor(size);
    const SvgArt& sym = art("logo-simbolo.svg");
    const QTransform st = symbolTransform(l);
    const QRectF starBox = st.mapRect(sym.boundsOf(QStringLiteral("estrela")));
    const QPointF home = starBox.center();          // onde a estrela mora no símbolo
    const double homeR = starBox.width() * 0.47;
    const QPointF drawAt = l.stage.center() + QPointF(-l.stage.width() * 0.05, l.stage.height() * 0.02);
    const double R = l.stage.width() * 0.2;

    // 1) a mão desenha a estrela a lápis
    const double draw = smooth(span(t, 0.1, 1.0));
    const QPainterPath outline = starPath(R).translated(drawAt);
    const double length = outline.length();
    if (t < 1.9) {
        if (draw < 1.0) {
            QPen pencilLine(kInk, R * 0.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            pencilLine.setDashPattern({std::max(1e-3, draw * length / (R * 0.1)), (length + R) / (R * 0.1)});
            p.setPen(pencilLine);
            p.setBrush(Qt::NoBrush);
            p.drawPath(outline);
        }
    }
    // 2) ganha vida: cor, rosto, piscadinha e um pulinho; depois pula para o lugar dela no símbolo
    const double alive = span(t, 0.95, 1.25);
    const double blink = t > 1.32 && t < 1.42 ? 1.0 : 0.0;
    const double hop = span(t, 1.45, 1.95);
    const double home2 = smooth(span(t, 1.7, 2.2));
    QPointF c = drawAt;
    double sx = 1, sy = 1, radius = R, rot = 0;
    if (hop > 0) {
        // agacha (estica e achata) e pula
        const double up = std::sin(hop * kPi);
        c.ry() -= up * R * 0.9;
        sx = 1 + 0.12 * std::sin(hop * 2 * kPi);
        sy = 1 - 0.12 * std::sin(hop * 2 * kPi);
        rot = 12 * std::sin(hop * kPi);
    }
    c = lerp(c, home, home2);
    radius = R + (homeR - R) * home2;
    // 3) o símbolo aparece "desenhado à mão" ao redor da estrela
    const double reveal = smooth(span(t, 1.6, 2.75));
    sym.paintFiltered(p, st, reveal, [](const ArtElement& e) { return e.group != QLatin1String("estrela") && e.group != QLatin1String("rosto"); });
    if (t >= 2.2) {
        sym.paintFiltered(p, st, 1.0, [](const ArtElement& e) { return e.group == QLatin1String("estrela") || e.group == QLatin1String("rosto"); });
    } else if (draw >= 1.0 || alive > 0) {
        drawLivingStar(p, c, radius, rot, sx, sy, 1.0, blink, alive, alive > 0.5);
    }
    // o lápis segue a ponta do traço e depois sai de cena
    if (t < 1.35) {
        QPointF tip = outline.pointAtPercent(std::min(0.999, draw));
        const double leave = smooth(span(t, 1.0, 1.35));
        tip += QPointF(l.stage.width(), l.stage.height() * 0.6) * leave;
        drawPencil(p, tip, -40, R * 1.5, true);
    }
    paintName(p, l, t, false);
    barPencil(p, l.bar, progress, t, kInk);
}

// ================================================================== 2. Flipbook mágico (4 s)
void drawRunner(QPainter& p, QPointF feet, double h, double phase, const QColor& ink)
{
    const double s = std::sin(phase * 2 * kPi);
    const QPointF hip = feet - QPointF(0, h * 0.45);
    const QPointF neck = hip - QPointF(-h * 0.06, h * 0.32);
    const QPointF head = neck - QPointF(-h * 0.03, h * 0.13);
    p.setPen(QPen(ink, std::max(1.5, h * 0.07), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(head, h * 0.11, h * 0.11);
    p.drawLine(hip, neck);
    const auto limb = [&](QPointF from, double ang, double len, double bend) {
        const QPointF knee = from + QPointF(std::sin(ang) * len * 0.5, std::cos(ang) * len * 0.5);
        const QPointF end = knee + QPointF(std::sin(ang + bend) * len * 0.5, std::cos(ang + bend) * len * 0.5);
        p.drawPolyline(QPolygonF{from, knee, end});
    };
    limb(hip, 0.7 * s, h * 0.47, -0.5 * std::max(0.0, s));
    limb(hip, -0.7 * s, h * 0.47, -0.5 * std::max(0.0, -s));
    limb(neck + QPointF(0, h * 0.04), -0.9 * s + 0.2, h * 0.32, 0.8);
    limb(neck + QPointF(0, h * 0.04), 0.9 * s + 0.2, h * 0.32, 0.8);
}

void sceneFlipbook(QPainter& p, const QSizeF& size, double t, double progress)
{
    p.fillRect(QRectF(QPointF(0, 0), size), QBrush(sharedTexture(QStringLiteral("madeira"), QColor(0xDE, 0xC5, 0x9D), QColor(0xC2, 0x9E, 0x6C), 0.7)));
    const Layout l = layoutFor(size);
    const double bookAlpha = 1.0 - smooth(span(t, 2.65, 3.05));
    const double pop = easeOutBack(span(t, 0.0, 0.45));
    const QPointF c = l.stage.center() + QPointF(0, l.stage.height() * 0.08);
    const double bw = l.stage.width() * 0.86 * pop, bh = l.stage.height() * 0.56 * pop;
    const QRectF book(c.x() - bw / 2, c.y() - bh / 2, bw, bh);
    const QPen ink(kInk, std::max(2.0, l.stage.width() * 0.018), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    if (bookAlpha > 0 && pop > 0.05) {
        p.save();
        p.setOpacity(bookAlpha);
        // pilha de folhas
        p.setPen(ink);
        p.setBrush(QColor(0xEA, 0xD3, 0xA6));
        p.drawRoundedRect(book.translated(bw * 0.025, bh * 0.05), bw * 0.03, bw * 0.03);
        p.setBrush(kCream);
        p.drawRoundedRect(book, bw * 0.03, bw * 0.03);
        // a página de cima: quadro do corredor (troca a cada folha virada)
        const double flips = span(t, 0.75, 2.35) * 11;
        const int page = int(flips);
        const double turn = flips - page; // 0..1: a folha atual subindo
        const double runX = book.left() + bw * (0.22 + 0.05 * std::min(page, 10));
        if (t >= 0.75) {
            p.setPen(QPen(QColor(0xD7, 0xE6, 0xF2), 1.2));
            for (int k = 1; k < 5; ++k)
                p.drawLine(QPointF(book.left() + bw * 0.05, book.top() + bh * k / 5), QPointF(book.right() - bw * 0.05, book.top() + bh * k / 5));
            if (t < 2.4)
                drawRunner(p, QPointF(runX, book.bottom() - bh * 0.12), bh * 0.62, page * 0.25, kInk);
        }
        // capa abrindo (0,45 a 0,75 s) e depois as folhas virando para cima, presas na espiral
        const auto flipQuad = [&](double k, const QColor& fill, bool drawRunnerOnIt, int runnerPage) {
            const double ang = k * kPi;          // 0 = deitada, pi = virada
            const double hgt = bh * std::cos(ang); // projeção: encolhe e passa para cima da espiral
            QRectF r(book.left(), book.top(), bw, hgt);
            if (hgt < 0)
                r = QRectF(book.left(), book.top() + hgt, bw, -hgt);
            p.setPen(ink);
            p.setBrush(fill);
            p.drawRoundedRect(r, bw * 0.02, bw * 0.02);
            if (drawRunnerOnIt && hgt > bh * 0.3) {
                p.save();
                p.translate(0, book.top());
                p.scale(1, hgt / bh);
                p.translate(0, -book.top());
                drawRunner(p, QPointF(book.left() + bw * (0.22 + 0.05 * runnerPage), book.bottom() - bh * 0.12), bh * 0.62,
                           runnerPage * 0.25, withAlpha(kInk, 0.8));
                p.restore();
            }
        };
        if (t < 0.75)
            flipQuad(smooth(span(t, 0.45, 0.75)), kOrange, false, 0);
        else if (t < 2.35 && page < 11)
            flipQuad(turn, kCream, true, std::max(0, page - 1));
        // espiral
        p.setPen(QPen(kInk, std::max(1.5, bw * 0.012)));
        p.setBrush(Qt::NoBrush);
        for (int k = 0; k < 9; ++k) {
            const double x = book.left() + bw * (0.1 + 0.1 * k);
            p.drawEllipse(QPointF(x, book.top()), bw * 0.018, bh * 0.07);
        }
        p.restore();
    }
    // o corredor pula para fora do caderno...
    const double jump = span(t, 2.35, 2.85);
    if (jump > 0 && jump < 1) {
        const QPointF from(book.left() + bw * 0.72, book.bottom() - bh * 0.12);
        const QPointF to = l.stage.center();
        const QPointF pos = bezier(from, from + QPointF(0, -bh * 1.1), to + QPointF(bw * 0.2, -bh * 0.4), to, jump);
        drawRunner(p, pos, bh * 0.62 * (1 + jump * 0.6), jump * 2, kInk);
    }
    // ...e vira a logo
    const double logo = span(t, 2.75, 3.25);
    if (logo > 0) {
        const SvgArt& sym = art("logo-simbolo.svg");
        const double scale = 0.55 + 0.45 * easeOutBack(logo);
        sym.paintFaded(p, symbolTransform(l, scale), smooth(span(t, 2.75, 3.0)));
        if (logo < 1) { // estalo de mágica
            p.setPen(QPen(withAlpha(kOrange, 1 - logo), std::max(2.0, l.stage.width() * 0.02), Qt::SolidLine, Qt::RoundCap));
            for (int k = 0; k < 10; ++k) {
                const double a = k * 2 * kPi / 10;
                const double r1 = l.stage.width() * (0.32 + 0.25 * logo), r2 = r1 + l.stage.width() * 0.07;
                p.drawLine(l.stage.center() + QPointF(std::cos(a), std::sin(a)) * r1, l.stage.center() + QPointF(std::cos(a), std::sin(a)) * r2);
            }
        }
    }
    paintName(p, l, t, false);
    // progresso: uma tira de quadros que vai sendo desenhada (ou a "reprodução" passando por ela)
    const int cells = 12;
    const double gap = l.bar.width() * 0.012;
    const double cw = (l.bar.width() - gap * (cells - 1)) / cells;
    const int filled = progress >= 0 ? int(std::floor(clamp01(progress) * cells + 1e-9)) : -1;
    const int playing = progress < 0 ? int(t * 12) % cells : -1;
    for (int k = 0; k < cells; ++k) {
        const QRectF cell(l.bar.left() + k * (cw + gap), l.bar.top(), cw, l.bar.height());
        const bool on = k < filled || k == playing || (playing >= 0 && k == (playing + cells - 1) % cells);
        p.setPen(QPen(kInk, 1.4));
        p.setBrush(on ? (k == playing ? kOrange : kCream) : withAlpha(kCream, 0.35));
        p.drawRoundedRect(cell, 2, 2);
        if (on && k != playing) {
            p.setPen(QPen(kInk, 1.4, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(cell.center() + QPointF(-cw * 0.2, cell.height() * 0.15), cell.center() + QPointF(cw * 0.2, -cell.height() * 0.15));
        }
    }
}

// ================================================================== 3. A estrela no espaço (4 s)
void sceneSpace(QPainter& p, const QSizeF& size, double t, double progress)
{
    QLinearGradient sky(0, 0, 0, size.height());
    sky.setColorAt(0, kNight);
    sky.setColorAt(1, kNight2);
    p.fillRect(QRectF(QPointF(0, 0), size), sky);
    // estrelinhas do fundo (posições fixas, brilho piscando)
    quint32 h = 12345;
    const auto rnd = [&h]() { h = h * 1664525u + 1013904223u; return double((h >> 8) & 0xFFFF) / 65535.0; };
    p.setPen(Qt::NoPen);
    for (int k = 0; k < 70; ++k) {
        const QPointF at(rnd() * size.width(), rnd() * size.height());
        const double tw = 0.35 + 0.65 * (0.5 + 0.5 * std::sin(t * (1.5 + rnd() * 3) + rnd() * 6.28));
        p.setBrush(withAlpha(QColor(0xFF, 0xF6, 0xD8), tw * 0.8));
        const double r = 0.8 + rnd() * 1.6;
        p.drawEllipse(at, r, r);
    }
    const Layout l = layoutFor(size);
    // a logo aparece aos poucos e fica (o símbolo tem papel claro: legível no azul-escuro)
    const SvgArt& sym = art("logo-simbolo.svg");
    const double logoIn = smooth(span(t, 1.1, 1.9));
    sym.paintFaded(p, symbolTransform(l, 0.82, QPointF(0, l.stage.height() * 0.1)), logoIn);
    // o caminho da estrela: entra pela esquerda, ondula pela tela e para ACIMA da logo
    // (o caminho fica sempre ACIMA do nome: o rastro nunca passa por cima dele)
    const double floor = l.name.top() - l.stage.width() * 0.16;
    const QPointF start(-size.width() * 0.1, l.stage.top() + l.stage.height() * 0.55);
    const QPointF end(l.stage.center().x(), l.stage.top() + l.stage.height() * 0.02);
    const QPointF c1(size.width() * 0.4, floor), c2(size.width() * 1.0, l.stage.top() - l.stage.height() * 0.25);
    const double travel = smooth(span(t, 0.0, 2.7));
    const auto pathAt = [&](double u) {
        QPointF q = bezier(start, c1, c2, end, u);
        q.ry() += std::sin(u * 3 * kPi) * l.stage.height() * 0.05 * (1 - u);
        q.setY(std::min(q.y(), floor));
        return q;
    };
    // rastro de lápis colorido (cada cor um pouco deslocada), mais fraco quanto mais antigo
    const QColor trail[] = {kRed, kOrange, kStar, kGreen, kBlue};
    const double R = l.stage.width() * 0.085;
    for (int c = 0; c < 5; ++c) {
        QPainterPath tr;
        const int steps = 40;
        const double from = std::max(0.0, travel - 0.45);
        for (int k = 0; k <= steps; ++k) {
            const double u = from + (travel - from) * k / steps;
            const QPointF q = pathAt(u) + QPointF(0, (c - 2) * R * 0.22);
            if (k == 0)
                tr.moveTo(q);
            else
                tr.lineTo(q);
        }
        const double fade = 1.0 - smooth(span(t, 2.7, 3.6));
        p.setPen(QPen(withAlpha(trail[c], 0.75 * fade), R * 0.16, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(tr);
    }
    // a estrela gira enquanto viaja e assenta no lugar
    const double spin = t < 2.7 ? t * 260 : 260 * 2.7 + 360 * easeOut(span(t, 2.7, 3.3));
    const double settle = easeOutBack(span(t, 2.7, 3.4));
    drawLivingStar(p, pathAt(travel), R * (1 + 0.25 * settle), std::fmod(spin, 360.0), 1, 1, 1.0, t > 3.5 && t < 3.6 ? 1 : 0);
    paintName(p, l, t, true);
    // progresso: uma trilha de estrelas que se acendem
    const int count = 10;
    const double step = l.bar.width() / (count - 1);
    const double lit = progress >= 0 ? clamp01(progress) * count : -1;
    for (int k = 0; k < count; ++k) {
        const QPointF at(l.bar.left() + k * step, l.bar.center().y());
        double glow = 0.25;
        if (progress >= 0)
            glow = k < lit ? 1.0 : (k < lit + 1 ? lit - k : 0.25);
        else
            glow = 0.25 + 0.75 * std::max(0.0, std::cos((k * 0.6 - t * 6.0)));
        p.save();
        p.translate(at);
        const QPainterPath sp = starPath(l.bar.height() * 0.6);
        p.fillPath(sp, withAlpha(kStar, std::max(0.2, glow)));
        p.setPen(QPen(withAlpha(QColor(0xFF, 0xF6, 0xD8), 0.6), 1));
        p.drawPath(sp);
        p.restore();
    }
}

// ================================================================== 4. A paleta de tinta (3 s)
void scenePalette(QPainter& p, const QSizeF& size, double t, double progress)
{
    paperBackground(p, size, false);
    const Layout l = layoutFor(size);
    const SvgArt& palette = art("ferramentas/paleta.svg");
    const double pop = easeOutBack(span(t, 0.0, 0.4));
    const double paletteAlpha = 1.0 - smooth(span(t, 1.5, 2.0));
    const QRectF board(l.stage.center().x() - l.stage.width() * 0.3, l.stage.top() + l.stage.height() * 0.34, l.stage.width() * 0.6,
                       l.stage.width() * 0.6);
    if (pop > 0.02 && paletteAlpha > 0) {
        const QRectF b(board.center() - QPointF(board.width(), board.height()) * pop / 2, board.size() * pop);
        palette.paintFaded(p, palette.fitTransform(b), paletteAlpha);
    }
    // as gotas saltam da paleta, voam até o centro e se juntam
    const QColor colors[] = {kRed, kStar, kGreen, kBlue, QColor(0xFF, 0xFF, 0xFF)};
    const QPointF spots[] = {QPointF(0.30, 0.39), QPointF(0.45, 0.27), QPointF(0.64, 0.25), QPointF(0.78, 0.38), QPointF(0.31, 0.61)};
    const QPointF meet = l.stage.center() + QPointF(0, -l.stage.height() * 0.04);
    const double dropR = l.stage.width() * 0.07;
    for (int k = 0; k < 5; ++k) {
        const double start = 0.45 + k * 0.09;
        const double fly = span(t, start, start + 0.75);
        if (fly <= 0 || t > 2.05)
            continue;
        const QPointF from(board.left() + board.width() * spots[k].x(), board.top() + board.height() * spots[k].y());
        const QPointF pos = bezier(from, from + QPointF((k - 2) * dropR * 2, -l.stage.height() * 0.65),
                                   meet + QPointF((k - 2) * dropR * 3, -l.stage.height() * 0.35), meet, smooth(fly));
        const double squash = 1 + 0.25 * std::sin(fly * kPi * 2);
        const double merge = smooth(span(t, 1.6, 2.05));
        p.save();
        p.translate(pos);
        p.rotate((k - 2) * 15 * (1 - fly));
        p.scale(1 / squash, squash);
        p.setPen(QPen(kInk, std::max(1.5, dropR * 0.2)));
        p.setBrush(colors[k]);
        p.setOpacity(1 - merge);
        QPainterPath drop; // gota (ponta para cima)
        drop.moveTo(0, -dropR * 1.5);
        drop.cubicTo(dropR * 0.9, -dropR * 0.4, dropR * 1.1, dropR, 0, dropR);
        drop.cubicTo(-dropR * 1.1, dropR, -dropR * 0.9, -dropR * 0.4, 0, -dropR * 1.5);
        p.drawPath(drop);
        p.restore();
    }
    // o borrão de tinta vira a logo
    const double form = span(t, 1.75, 2.4);
    if (form > 0) {
        const SvgArt& sym = art("logo-simbolo.svg");
        sym.paintFaded(p, symbolTransform(l, 0.5 + 0.5 * easeOutBack(form)), smooth(span(t, 1.75, 2.1)));
    }
    paintName(p, l, t, false);
    // progresso: uma pincelada colorida
    QLinearGradient grad(l.bar.topLeft(), l.bar.topRight());
    grad.setColorAt(0, kBlue);
    grad.setColorAt(0.35, kGreen);
    grad.setColorAt(0.7, kStar);
    grad.setColorAt(1, kOrange);
    const double y = l.bar.center().y();
    p.setPen(QPen(withAlpha(kInk, 0.12), l.bar.height(), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(l.bar.left(), y), QPointF(l.bar.right(), y));
    double a = l.bar.left(), b;
    if (progress >= 0) {
        b = l.bar.left() + l.bar.width() * clamp01(progress);
    } else {
        const double phase = 0.5 + 0.5 * std::sin(t * 2.6);
        const double len = l.bar.width() * 0.3;
        a = l.bar.left() + (l.bar.width() - len) * phase;
        b = a + len;
    }
    if (b > a + 0.5) {
        p.setPen(QPen(QBrush(grad), l.bar.height(), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(a, y), QPointF(b, y));
    }
}

// ================================================================== 5. Pixel art retrô (5 s)
// sprites 8x12: . transparente, k contorno, s pele, h cabelo, r camisa, b calça
const char* const kWalk[2][12] = {
    {"..hhhh..", ".hhhhhh.", ".hskssk.", ".hsssss.", "..ssss..", ".rrrrrr.", "srrrrrrs", "s.rrrr.s", "..bbbb..",
     "..b..b..", ".bb...b.", ".kk...kk"},
    {"..hhhh..", ".hhhhhh.", ".hskssk.", ".hsssss.", "..ssss..", ".rrrrrr.", ".rrrrrr.", ".srrrrs.", "..bbbb..",
     "...bb...", "...bb...", "..kkkk.."}};
const char* const kDraw[12] = {"..hhhh..", ".hhhhhh.", ".hhsksk.", ".hsssss.", "..ssss.s", ".rrrrrrs", ".rrrrrr.",
                               ".srrrr..", "..bbbb..", "..b..b..", "..b..b..", ".kk..kk."};
const char* const kPixelStar[9] = {"....y....", "....y....", "...yyy...", "yyyyyyyyy", ".yyyyyyy.",
                                   "..yyyyy..", "..yy.yy..", ".yy...yy.", ".y.....y."};

QColor pixelColor(char c)
{
    switch (c) {
    case 'k': return QColor(0x1E, 0x1A, 0x2E);
    case 's': return QColor(0xF5, 0xC9, 0xA3);
    case 'h': return QColor(0x6B, 0x3E, 0x26);
    case 'r': return QColor(0xFF, 0x9F, 0x1C);
    case 'b': return QColor(0x3C, 0x64, 0xB4);
    case 'y': return QColor(0xFF, 0xD2, 0x3F);
    default: return Qt::transparent;
    }
}

void drawSprite(QPainter& p, const char* const rows[], int count, int x, int y, bool mirror = false)
{
    for (int r = 0; r < count; ++r) {
        const int w = int(std::strlen(rows[r]));
        for (int c = 0; c < w; ++c) {
            const QColor col = pixelColor(rows[r][mirror ? w - 1 - c : c]);
            if (col.alpha() > 0)
                p.fillRect(x + c, y + r, 1, 1, col);
        }
    }
}

void scenePixel(QPainter& p, const QSizeF& size, double t, double progress)
{
    p.fillRect(QRectF(QPointF(0, 0), size), QColor(0x1E, 0x1A, 0x2E));
    const Layout l = layoutFor(size);
    // a paisagem é desenhada numa imagem pequena (128x96) e ampliada sem suavizar: pixels de verdade
    QImage img(128, 96, QImage::Format_ARGB32_Premultiplied);
    {
        QPainter q(&img);
        const QColor bands[] = {QColor(0x5A, 0xB4, 0xF0), QColor(0x7C, 0xC6, 0xF5), QColor(0xA4, 0xD9, 0xF8)};
        for (int k = 0; k < 3; ++k)
            q.fillRect(0, k * 22, 128, 22, bands[k]);
        q.fillRect(98, 10, 12, 12, QColor(0xFF, 0xD2, 0x3F)); // sol
        q.fillRect(96, 13, 16, 6, QColor(0xFF, 0xD2, 0x3F));
        const int cloud = int(t * 6) % 160 - 30;
        q.fillRect(cloud, 14, 18, 5, Qt::white);
        q.fillRect(cloud + 4, 11, 9, 4, Qt::white);
        for (int x = 0; x < 128; ++x) { // morros
            const int hgt = 8 + int(5 * std::sin(x * 0.07) + 3 * std::sin(x * 0.19));
            q.fillRect(x, 66 - hgt, 1, hgt, QColor(0x4F, 0x9D, 0x5A));
        }
        q.fillRect(0, 66, 128, 30, QColor(0x6C, 0xC0, 0x5C));
        q.fillRect(0, 66, 128, 2, QColor(0x3E, 0x8A, 0x48));
        for (int x = 3; x < 128; x += 9)
            q.fillRect(x, 72 + (x * 7) % 9, 2, 1, QColor(0x3E, 0x8A, 0x48));
        // cavalete com a tela
        q.fillRect(92, 54, 2, 20, QColor(0x8A, 0x5A, 0x2E));
        q.fillRect(110, 54, 2, 20, QColor(0x8A, 0x5A, 0x2E));
        q.fillRect(101, 50, 2, 24, QColor(0x8A, 0x5A, 0x2E));
        q.fillRect(88, 34, 28, 22, QColor(0x8A, 0x5A, 0x2E));
        q.fillRect(90, 36, 24, 18, QColor(0xFF, 0xFD, 0xF5));
        // o personagem anda até o cavalete (dois quadros de caminhada) e desenha
        const double walk = span(t, 0.3, 2.4);
        const int x = 4 + int(walk * 74);
        if (t < 2.4)
            drawSprite(q, kWalk[int(t * 8) % 2], 12, x, 62 + (int(t * 8) % 2));
        else
            drawSprite(q, kDraw, 12, 78, 62);
        // a estrela aparece pixel a pixel na tela
        const double paint = span(t, 2.5, 3.4);
        int shown = int(paint * 45);
        const bool flash = t > 3.45 && t < 3.85 && int(t * 12) % 2 == 0;
        for (int r = 0; r < 9; ++r)
            for (int c = 0; c < 9; ++c)
                if (kPixelStar[r][c] == 'y' && shown-- > 0)
                    q.fillRect(97 + c, 40 + r, 1, 1, flash ? QColor(Qt::white) : QColor(0xFF, 0xD2, 0x3F));
    }
    const double panelOut = smooth(span(t, 3.8, 4.4));
    const QRectF panel(l.stage.left() - l.stage.width() * 0.08, l.stage.top() + l.stage.height() * 0.1, l.stage.width() * 1.16,
                       l.stage.width() * 1.16 * 96 / 128);
    if (panelOut < 1) {
        p.save();
        p.setOpacity(1 - panelOut);
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.fillRect(panel.adjusted(-6, -6, 6, 6), QColor(0xFF, 0xF6, 0xD8));
        p.drawImage(panel, img);
        p.restore();
    }
    // a estrela da tela vira a logo
    const double logo = span(t, 3.8, 4.5);
    if (logo > 0) {
        const SvgArt& sym = art("logo-simbolo.svg");
        sym.paintFaded(p, symbolTransform(l, 0.4 + 0.6 * easeOutBack(logo)), smooth(span(t, 3.8, 4.2)));
    }
    paintName(p, l, t, true);
    // progresso: bloquinhos de pixel
    const int blocks = 16;
    const double bw = l.bar.width() / blocks;
    const int filled = progress >= 0 ? int(std::floor(clamp01(progress) * blocks + 1e-9)) : -1;
    const int head = progress < 0 ? int(t * 10) % (blocks + 3) : -1;
    p.setPen(Qt::NoPen);
    for (int k = 0; k < blocks; ++k) {
        const QRectF b(l.bar.left() + k * bw + 1.5, l.bar.top(), bw - 3, l.bar.height());
        const bool on = progress >= 0 ? k < filled : (k <= head && k > head - 3);
        p.setBrush(on ? QColor(0xFF, 0xD2, 0x3F) : QColor(0x3A, 0x34, 0x55));
        p.drawRect(b);
    }
}

} // namespace

const SplashSceneInfo& splashSceneInfo(int scene)
{
    static const SplashSceneInfo info[kSplashSceneCount] = {
        {"estrela", "A estrela desenhada", 3.0},
        {"flipbook", "Flipbook mágico", 4.0},
        {"espaco", "A estrela no espaço", 4.0},
        {"paleta", "A paleta de tinta", 3.0},
        {"pixel", "Pixel art retrô", 5.0},
    };
    return info[std::clamp(scene, 0, kSplashSceneCount - 1)];
}

void paintSplash(QPainter& painter, const QSizeF& size, int scene, double t, double progress)
{
    if (size.width() < 8 || size.height() < 8)
        return;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    switch (std::clamp(scene, 0, kSplashSceneCount - 1)) {
    case 0: sceneStar(painter, size, t, progress); break;
    case 1: sceneFlipbook(painter, size, t, progress); break;
    case 2: sceneSpace(painter, size, t, progress); break;
    case 3: scenePalette(painter, size, t, progress); break;
    default: scenePixel(painter, size, t, progress); break;
    }
    painter.restore();
}

SplashLayout splashLayout(const QSizeF& size)
{
    const Layout l = layoutFor(size);
    return {l.stage, l.name, l.bar};
}

int pickSplashScene(int last, quint32 random)
{
    if (last < 0 || last >= kSplashSceneCount)
        return int(random % kSplashSceneCount);
    const int pick = int(random % (kSplashSceneCount - 1)); // as outras quatro
    return pick >= last ? pick + 1 : pick;
}

} // namespace flippad::brand
