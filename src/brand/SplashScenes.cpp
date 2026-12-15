#include "brand/SplashScenes.h"

#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QRadialGradient>

#include <algorithm>
#include <array>
#include <cmath>

#include "brand/SvgArt.h"
#include "brand/Textures.h"
#include "domain/MathConstants.h"

namespace flippad::brand {

namespace {

// ------------------------------------------------------------------ paleta (a dos vídeos de referência)
const QColor kInk(0x2A, 0x2F, 0x45);          // tinta da logo
const QColor kCutInk(0x23, 0x1F, 0x20);       // contorno grosso dos recortes
const QColor kOrangePaper(0xEB, 0xA7, 0x53);  // a mesa de papel laranja
const QColor kCream(0xF3, 0xEE, 0xDC);
const QColor kStar(0xFF, 0xD2, 0x3F);         // amarelo da estrela da logo
const QColor kStarFold(0xF0, 0xB2, 0x2C);     // a metade dobrada dos triângulos (origami)
const QColor kPink(0xF4, 0xA9, 0xC6);
const QColor kBlue(0x8F, 0xC1, 0xF2);
const QColor kGreen(0x9B, 0xD6, 0xA8);
const QColor kWhite(0xFF, 0xFD, 0xF7);
const QColor kCover(0x35, 0x32, 0x3B);        // capa escura do caderno fechado
const QColor kCoverPanel(0x45, 0x41, 0x4B);
const QColor kCoverInside(0x5E, 0x58, 0x63);
const QColor kPageBack(0xF0, 0xE7, 0xD0);

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }
double span(double t, double a, double b) { return b > a ? clamp01((t - a) / (b - a)) : (t >= b ? 1.0 : 0.0); }
double smooth(double x) { x = clamp01(x); return x * x * (3 - 2 * x); }
double easeOut(double x) { x = clamp01(x); return 1 - (1 - x) * (1 - x); }
double easeInOut(double x) { x = clamp01(x); return x < 0.5 ? 2 * x * x : 1 - 2 * (1 - x) * (1 - x); }
double easeOutBack(double x)
{
    x = clamp01(x);
    const double c1 = 1.70158, c3 = c1 + 1;
    return 1 + c3 * std::pow(x - 1, 3) + c1 * std::pow(x - 1, 2);
}
// stop-motion: o tempo anda em passos (como animação feita quadro a quadro)
double steps(double t, double fps) { return std::floor(t * fps) / fps; }

// sorteio determinístico (o mesmo pedaço de confete voa sempre igual)
double rnd(int i, int salt)
{
    quint32 x = quint32(i) * 7919u + quint32(salt) * 104729u + 1u;
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return double(x & 0xffffffu) / double(0x1000000);
}

SvgArt art(const char* name) { return SvgArt::load(QStringLiteral(":/branding/") + QLatin1String(name)); }
SvgArt symbol() { return art("logo-simbolo.svg"); }
SvgArt wordmark() { return art("logo-nome.svg"); }

// p -> girar/escalar em torno de `o` e depois deslocar (ordem: primeiro esta, depois as que vierem multiplicadas à direita)
QTransform about(QPointF o, double degrees, double sx, double sy, double dx = 0, double dy = 0)
{
    return QTransform::fromTranslate(-o.x(), -o.y()) * QTransform().rotate(degrees) * QTransform::fromScale(sx, sy)
           * QTransform::fromTranslate(o.x() + dx, o.y() + dy);
}

// Uma folha que vira PARA CIMA em torno da linha da espiral (eixo horizontal em y = hinge), com perspectiva: a borda de
// baixo vem na direção de quem olha e passa por cima da espiral. 0° = deitada; 180° = virada por cima.
QTransform pageFlip(double degrees, double hingeY, double centerX, double depth)
{
    const double a = degrees * kPi / 180.0;
    const double s = std::sin(a) / depth, c = std::cos(a);
    // x' = (x - cx*(y-h)*s) / w ; y' = (h - h*(y-h)*s + (y-h)*c) / w ; w = 1 - (y-h)*s
    return QTransform(1.0, 0.0, 0.0,                                    // m11 m12 m13
                      -centerX * s, c - hingeY * s, -s,                 // m21 m22 m23
                      centerX * hingeY * s, hingeY + hingeY * hingeY * s - hingeY * c, 1.0 + hingeY * s); // m31 m32 m33
}

// Afim que leva o triângulo (a, b, c) para (a2, b2, c2).
QTransform triangleMap(QPointF a, QPointF b, QPointF c, QPointF a2, QPointF b2, QPointF c2)
{
    const QTransform from(b.x() - a.x(), b.y() - a.y(), c.x() - a.x(), c.y() - a.y(), a.x(), a.y());
    const QTransform to(b2.x() - a2.x(), b2.y() - a2.y(), c2.x() - a2.x(), c2.y() - a2.y(), a2.x(), a2.y());
    return from.inverted() * to;
}

QRectF innerBar(const QRectF& bar)
{
    const double inset = bar.height() * 0.16;
    return bar.adjusted(inset, inset, -inset, -inset);
}

// ------------------------------------------------------------------ a geometria da logo
const ArtElement* largestOf(const SvgArt& sym, const QString& group, bool filled)
{
    const ArtElement* best = nullptr;
    double area = -1;
    for (const ArtElement& e : sym.elements()) {
        if (e.group != group || (filled && !e.hasFill()))
            continue;
        const QRectF r = e.path.boundingRect();
        if (r.width() * r.height() > area) {
            area = r.width() * r.height();
            best = &e;
        }
    }
    return best;
}

// A linha da espiral (onde as folhas viram): a altura média dos furos (pontinhos da espiral).
double hingeUnits(const SvgArt& sym)
{
    double sum = 0;
    int n = 0;
    for (const ArtElement& e : sym.elements()) {
        const QRectF r = e.path.boundingRect();
        if (e.group == QLatin1String("espiral") && r.width() < 1.0 && r.height() < 1.0) {
            sum += r.center().y();
            ++n;
        }
    }
    return n > 0 ? sum / n : sym.boundsOf(QStringLiteral("espiral")).bottom() - 8;
}

bool isEye(const ArtElement& e) { return e.group == QLatin1String("rosto") && e.hasFill() && e.fill.lightness() < 100; }

struct Tri {
    QPointF a, b, c;
};

// Os 10 triângulos da estrela da logo (5 pontas, cada uma com a metade clara e a dobrada), em px.
std::array<Tri, 10> starTriangles(const SvgArt& sym, const QTransform& toPx)
{
    std::array<Tri, 10> out{};
    const ArtElement* star = largestOf(sym, QStringLiteral("estrela"), true);
    if (!star)
        return out;
    const QPolygonF poly = star->path.toFillPolygon();
    const QPointF c = star->path.boundingRect().center();
    double tipAngle = 0, far = -1;
    for (const QPointF& p : poly) {
        const double d = std::hypot(p.x() - c.x(), p.y() - c.y());
        if (d > far) {
            far = d;
            tipAngle = std::atan2(p.y() - c.y(), p.x() - c.x());
        }
    }
    std::array<QPointF, 10> v{};
    for (int k = 0; k < 10; ++k) {
        const double want = tipAngle + k * kPi / 5;
        double best = k % 2 == 0 ? -1 : 1e9;
        QPointF pick = c + QPointF(std::cos(want), std::sin(want)) * (k % 2 == 0 ? far : far * 0.45);
        for (const QPointF& p : poly) {
            double da = std::atan2(p.y() - c.y(), p.x() - c.x()) - want;
            da = std::remainder(da, 2 * kPi);
            if (std::abs(da) > kPi / 12)
                continue;
            const double d = std::hypot(p.x() - c.x(), p.y() - c.y());
            if ((k % 2 == 0 && d > best) || (k % 2 == 1 && d < best)) {
                best = d;
                pick = p;
            }
        }
        v[size_t(k)] = toPx.map(pick);
    }
    const QPointF cp = toPx.map(c);
    for (int j = 0; j < 5; ++j) {
        const QPointF tip = v[size_t(2 * j)], prev = v[size_t((2 * j + 9) % 10)], next = v[size_t(2 * j + 1)];
        out[size_t(2 * j)] = {cp, prev, tip};
        out[size_t(2 * j + 1)] = {cp, tip, next};
    }
    return out;
}

// o triângulo de papel na própria imagem (relativo à caixa da peça)
std::array<QPointF, 3> canonicalTriangle(const QRectF& home)
{
    return {home.topLeft() + QPointF(home.width() * 0.5, home.height() * 0.08),
            home.topLeft() + QPointF(home.width() * 0.92, home.height() * 0.9),
            home.topLeft() + QPointF(home.width() * 0.08, home.height() * 0.9)};
}

// os quadros do pulinho da estrela no flipbook (dx, dy em unidades da logo; graus; escala x, y)
struct Pose {
    double dx, dy, rot, sx, sy;
};
constexpr std::array<Pose, 6> kHop = {{{0, 0, 0, 1.00, 1.00},
                                      {0, 5, -3, 1.08, 0.91},  // agacha (antecipação)
                                      {0, -24, 4, 0.93, 1.09}, // estica subindo
                                      {0, -38, 7, 1.00, 1.00}, // no alto
                                      {0, -18, -3, 0.95, 1.06},
                                      {0, 3, -5, 1.09, 0.91}}}; // aterrissa e amassa

// ------------------------------------------------------------------ pintura das peças (uma vez cada)
void paintSheetSilhouette(QPainter& p, const SvgArt& sym, const QTransform& L, double s, const QColor& fill, const QColor& edge)
{
    const ArtElement* sheet = largestOf(sym, QStringLiteral("folha"), true);
    if (!sheet)
        return;
    p.setPen(QPen(edge, sheet->strokeWidth * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(fill);
    p.drawPath(L.map(sheet->path));
}

void paintPiece(QPainter& p, int piece, const SplashLayout& l)
{
    const SvgArt sym = symbol();
    const QTransform L = sym.fitTransform(l.stage);
    const double s = l.stage.width() / std::max(1.0, sym.viewBox().width());
    const auto group = [](const char* g) { return [g](const ArtElement& e) { return e.group == QLatin1String(g); }; };
    const QRectF home = splashPieceRect(piece, l);
    switch (piece) {
    case PieceShadow: { // sombra de recorte: camadas deslocadas, sem desfoque
        const QRectF r = L.mapRect(sym.boundsOf(QStringLiteral("paginas")).united(sym.boundsOf(QStringLiteral("folha"))));
        p.setPen(Qt::NoPen);
        for (int k = 3; k >= 1; --k) {
            const double o = s * 4 * k;
            p.setBrush(QColor(90, 40, 0, 30));
            p.drawRoundedRect(r.translated(s * 14, s * 18).adjusted(-o, -o, o, o), s * 26 + o, s * 26 + o);
        }
        break;
    }
    case PiecePages:
        sym.paintFiltered(p, L, 1.0, group("paginas"));
        break;
    case PieceSheet:
        sym.paintFiltered(p, L, 1.0, [](const ArtElement& e) {
            return e.group == QLatin1String("folha") || e.group == QLatin1String("linhas");
        });
        break;
    case PieceCover:
    case PieceCoverBack: {
        paintSheetSilhouette(p, sym, L, s, piece == PieceCover ? kCover : kCoverInside, kCutInk);
        if (const ArtElement* sheet = largestOf(sym, QStringLiteral("folha"), true)) { // o painel da capa, como no vídeo
            const QRectF b = sheet->path.boundingRect();
            const QTransform inset = about(b.center(), 0, 0.84, 0.86) * L;
            p.setPen(Qt::NoPen);
            p.setBrush(piece == PieceCover ? kCoverPanel : kCoverInside.lighter(112));
            p.drawPath(inset.map(sheet->path));
        }
        break;
    }
    case PiecePageBack:
        paintSheetSilhouette(p, sym, L, s, kPageBack, kInk);
        sym.paintFaded(p, L, 0.35, [](const ArtElement& e) { // a pauta aparecendo pelo verso
            return e.group == QLatin1String("linhas") && e.stroke.hue() > 150 && e.stroke.hue() < 260;
        });
        break;
    case PieceSpiral:
        sym.paintFiltered(p, L, 1.0, group("espiral"));
        break;
    case PieceMotion:
        sym.paintFiltered(p, L, 1.0, group("movimento"));
        break;
    case PieceStar:
        sym.paintFiltered(p, L, 1.0, group("estrela"));
        break;
    case PieceFace:
        sym.paintFiltered(p, L, 1.0, group("rosto"));
        break;
    case PieceFaceHappy: { // bochechas e sorriso da logo; olhos fechados de alegria "^ ^"
        sym.paintFiltered(p, L, 1.0, [](const ArtElement& e) { return e.group == QLatin1String("rosto") && !isEye(e); });
        for (const ArtElement& e : sym.elements()) {
            if (!isEye(e))
                continue;
            const QRectF eye = L.mapRect(e.path.boundingRect());
            const double w = std::max(eye.width(), eye.height()) * 1.5;
            QPainterPath arc;
            arc.moveTo(eye.center() + QPointF(-w / 2, w * 0.2));
            arc.quadTo(eye.center() + QPointF(0, -w * 0.5), eye.center() + QPointF(w / 2, w * 0.2));
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(kInk, std::max(1.2, w * 0.26), Qt::SolidLine, Qt::RoundCap));
            p.drawPath(arc);
        }
        break;
    }
    case PieceName:
        wordmark().paint(p, l.name);
        break;
    case PieceTriangleLight:
    case PieceTriangleDark: {
        const auto tri = canonicalTriangle(home);
        p.setPen(QPen(kInk, std::max(1.0, s * 5), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(piece == PieceTriangleLight ? kStar : kStarFold);
        p.drawPolygon(QPolygonF{tri[0], tri[1], tri[2]});
        break;
    }
    case PieceStripBack: {
        const QRectF bar = l.bar;
        const double r = bar.height() / 2;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(90, 40, 0, 46));
        p.drawRoundedRect(bar.translated(bar.height() * 0.12, bar.height() * 0.18), r, r); // sombra do recorte
        p.setBrush(kCream);
        p.drawRoundedRect(bar, r, r);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(kCutInk, std::max(1.5, bar.height() * 0.13), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(bar, r, r);
        break;
    }
    case PieceStripFill: {
        const QRectF in = innerBar(l.bar);
        p.setPen(Qt::NoPen);
        p.setBrush(kStar);
        p.drawRoundedRect(in, in.height() / 2, in.height() / 2);
        break;
    }
    case PieceDot:
        p.setPen(Qt::NoPen);
        p.setBrush(kStar);
        p.drawEllipse(home);
        break;
    default: { // confete: tira, triângulo ou estrelinha, em 5 cores
        static const std::array<QColor, 5> colors = {kStar, kPink, kBlue, kGreen, kWhite};
        const int k = piece - PieceConfetti0;
        const double size = home.width() * 0.36;
        p.translate(home.center());
        p.setBrush(colors[size_t(k / 3) % colors.size()]);
        p.setPen(QPen(kCutInk, std::max(1.0, size * 0.14), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (k % 3 == 0) {
            p.drawRoundedRect(QRectF(-size * 0.9, -size * 0.35, size * 1.8, size * 0.7), size * 0.15, size * 0.15);
        } else if (k % 3 == 1) {
            p.drawPolygon(QPolygonF{QPointF(0, -size * 0.8), QPointF(size * 0.75, size * 0.55), QPointF(-size * 0.7, size * 0.5)});
        } else {
            QPainterPath star;
            for (int i = 0; i < 10; ++i) {
                const double r = i % 2 == 0 ? size * 0.85 : size * 0.4;
                const double a = (-90 + 36 * i) * kPi / 180;
                const QPointF v(r * std::cos(a), r * std::sin(a));
                i == 0 ? star.moveTo(v) : star.lineTo(v);
            }
            star.closeSubpath();
            p.drawPath(star);
        }
        break;
    }
    }
}

void background(QPainter& p, const QSizeF& size)
{
    const QRectF all(QPointF(0, 0), size);
    p.fillRect(all, QBrush(sharedTexture(QStringLiteral("papel"), kOrangePaper, kOrangePaper, 1.4)));
    QRadialGradient light(all.center(), std::max(size.width(), size.height()) * 0.72);
    light.setColorAt(0, QColor(255, 248, 230, 40)); // luz suave sobre a mesa
    light.setColorAt(1, QColor(90, 40, 0, 30));
    p.fillRect(all, light);
}

} // namespace

SplashLayout splashLayout(const QSizeF& size)
{
    const double W = size.width(), H = size.height();
    const double unit = std::min(W * 0.92, H * 0.62);
    const double side = unit * 0.74;
    const SvgArt name = wordmark();
    const double nameAspect = name.viewBox().height() > 0 ? name.viewBox().width() / name.viewBox().height() : 4.0;
    const double nameW = std::min(side * 1.15, W * 0.86);
    const double nameH = nameW / nameAspect;
    const double barH = std::max(14.0, side * 0.07);
    const double gap = side * 0.07;
    const double total = side + gap + nameH + gap * 1.3 + barH + barH * 1.6;
    const double top = (H - total) / 2;
    SplashLayout l;
    l.stage = QRectF((W - side) / 2, top, side, side);
    l.name = QRectF((W - nameW) / 2, l.stage.bottom() + gap, nameW, nameH);
    l.bar = QRectF((W - side * 0.86) / 2, l.name.bottom() + gap * 1.3, side * 0.86, barH);
    l.caption = QRectF(l.bar.left() - l.bar.width() * 0.3, l.bar.bottom() + l.bar.height() * 0.35, l.bar.width() * 1.6,
                       l.bar.height() * 1.6);
    return l;
}

namespace {
QRectF pieceRectUnaligned(int piece, const SplashLayout& l)
{
    const SvgArt sym = symbol();
    const QTransform L = sym.fitTransform(l.stage);
    const double s = l.stage.width() / std::max(1.0, sym.viewBox().width());
    const auto group = [&](const char* g) { return L.mapRect(sym.boundsOf(QLatin1String(g))).adjusted(-2, -2, 2, 2); };
    switch (piece) {
    case PieceShadow:
        return group("paginas").united(group("folha")).adjusted(-s * 14, -s * 14, s * 34, s * 38);
    case PiecePages:
        return group("paginas");
    case PieceCover:
    case PieceCoverBack:
    case PieceSheet:
    case PiecePageBack:
        return group("folha").united(group("linhas"));
    case PieceSpiral:
        return group("espiral");
    case PieceMotion:
        return group("movimento");
    case PieceStar:
        return group("estrela");
    case PieceFace:
    case PieceFaceHappy:
        return group("rosto").adjusted(-s * 8, -s * 12, s * 8, s * 4);
    case PieceName:
        return l.name.adjusted(-2, -2, 2, 2);
    case PieceTriangleLight:
    case PieceTriangleDark: {
        const double side = s * 110;
        return QRectF(l.stage.center() - QPointF(side / 2, side / 2), QSizeF(side, side));
    }
    case PieceStripBack:
        return l.bar.adjusted(-l.bar.height() * 0.2, -l.bar.height() * 0.2, l.bar.height() * 0.4, l.bar.height() * 0.45);
    case PieceStripFill:
        return innerBar(l.bar);
    case PieceDot: {
        const QRectF in = innerBar(l.bar);
        const double d = in.height() * 0.84;
        return QRectF(in.left() + (in.height() - d) / 2, in.center().y() - d / 2, d, d);
    }
    default: {
        const double side = s * 44;
        return QRectF(l.stage.center() - QPointF(side / 2, side / 2), QSizeF(side, side));
    }
    }
}
} // namespace

// em px inteiros: a imagem da peça cai exatamente nos pixels da tela (sem reamostrar as bordas)
QRectF splashPieceRect(int piece, const SplashLayout& l) { return QRectF(pieceRectUnaligned(piece, l).toAlignedRect()); }

QImage renderSplashPiece(int piece, const SplashLayout& layout, qreal dpr)
{
    const QRectF home = splashPieceRect(piece, layout);
    dpr = std::max<qreal>(0.5, dpr);
    QImage img(QSize(std::max(1, int(std::ceil(home.width() * dpr))), std::max(1, int(std::ceil(home.height() * dpr)))),
               QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    img.setDevicePixelRatio(dpr);
    if (home.width() < 1 || home.height() < 1)
        return img;
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.translate(-home.topLeft());
    paintPiece(p, piece, layout);
    return img;
}

std::vector<SplashSprite> splashSprites(const SplashLayout& l, double t, double progress, double finale)
{
    std::vector<SplashSprite> out;
    out.reserve(64);
    t = std::max(0.0, t);
    const double f = clamp01(finale);
    const SvgArt sym = symbol();
    const QTransform L = sym.fitTransform(l.stage);
    const double s = l.stage.width() / std::max(1.0, sym.viewBox().width());
    const QRectF sheetR = splashPieceRect(PieceSheet, l);
    const QRectF starR = splashPieceRect(PieceStar, l);
    const double hingeY = L.map(QPointF(0, hingeUnits(sym))).y();
    const double depth = sheetR.height() * 2.4; // distância da "câmera": perspectiva suave nas folhas que viram
    const auto flip = [&](double degrees) { return pageFlip(degrees, hingeY, sheetR.center().x(), depth); };

    // 1) o caderno fechado cai e assenta (0 – 0,52 s): tudo o que é do caderno usa D
    const double drop = easeOutBack(span(t, 0.0, 0.42));
    const double land = std::sin(kPi * span(t, 0.36, 0.52)) * 0.05;
    const double appear = span(t, 0.0, 0.06);
    const QTransform D = about(QPointF(sheetR.center().x(), sheetR.bottom()), -8 * (1 - drop), 1 + land, 1 - land, 0,
                               -0.34 * l.stage.height() * (1 - drop));
    out.push_back({PieceShadow, D, appear * (0.6 + 0.4 * drop)});

    // 2) no final, as folhas de trás saem de trás da folha (a logo se completa)
    const double pagesIn = easeOutBack(span(f, 0.05, 0.4));
    if (pagesIn > 0)
        out.push_back({PiecePages, QTransform::fromTranslate(-s * 16 * (1 - pagesIn), -s * 14 * (1 - pagesIn)) * D,
                       clamp01(pagesIn * 1.6)});

    // 3) o flipbook: folha n virando (fase u) por cima da n+1. Na entrada só a folha 0, parada.
    const double wait = t - kSplashIntro;
    int n = 0;
    double u = 0;
    if (wait > 0) {
        n = int(std::floor(wait / kSplashFlipPeriod));
        u = clamp01((wait - n * kSplashFlipPeriod) / kSplashFlipTime);
        if (u > 0 && f > 0)
            u += (1 - u) * smooth(span(f, 0.0, 0.2)); // o final termina a folha que estava virando
    }
    const double starIn = t >= kSplashIntro ? 1.0 : span(t, 1.32, 1.46);
    const double facePop = t >= kSplashIntro ? 1.0 : easeOutBack(span(t, 1.42, 1.58));
    const double jump = std::sin(kPi * span(f, 0.18, 0.55));
    const bool happy = f > 0.22 && f < 0.92;
    const double settle = smooth(span(f, 0.02, 0.3)); // no final a estrela volta à pose da logo antes de pular
    const auto star = [&](int page, const QTransform& onPage, bool top, double alpha) {
        Pose q = kHop[size_t(page % int(kHop.size()))];
        if (top && settle > 0) {
            const Pose& r = kHop[0];
            q = {q.dx + (r.dx - q.dx) * settle, q.dy + (r.dy - q.dy) * settle, q.rot + (r.rot - q.rot) * settle,
                 q.sx + (r.sx - q.sx) * settle, q.sy + (r.sy - q.sy) * settle};
        }
        const QPointF c = starR.center();
        QTransform pose = about(c, q.rot, q.sx, q.sy, q.dx * s, q.dy * s);
        if (top && jump > 0)
            pose = pose * about(c, 0, 1 + 0.14 * jump, 1 + 0.14 * jump, 0, -s * 30 * jump);
        if (starIn * alpha > 0)
            out.push_back({PieceStar, pose * onPage, starIn * alpha});
        if (facePop > 0 && alpha > 0) {
            const QTransform face = about(splashPieceRect(PieceFace, l).center(), 0, facePop, facePop);
            out.push_back({top && happy ? PieceFaceHappy : PieceFace, face * pose * onPage, std::min(1.0, facePop) * alpha});
        }
    };
    const auto page = [&](int k, const QTransform& flipped, bool top) {
        out.push_back({PieceSheet, flipped * D, appear});
        star(k, flipped * D, top, 1.0);
    };
    double pendingBack = -1; // a folha virada já passou dos 90°: o verso vai por cima da espiral
    if (u <= 0) {
        page(n, QTransform(), true);
    } else if (u >= 1) {
        page(n + 1, QTransform(), true);
    } else {
        page(n + 1, QTransform(), false);
        const double degrees = 180 * easeInOut(u);
        if (degrees < 90)
            page(n, flip(degrees), true);
        else
            pendingBack = degrees;
    }

    // 4) a capa (entrada): vira para cima por cima da espiral (0,5 – 0,95 s)
    const double cover = 180 * smooth(span(t, 0.5, 0.95));
    if (cover < 90)
        out.push_back({PieceCover, flip(cover) * D, appear});

    // 5) a espiral, sempre por cima das folhas deitadas
    out.push_back({PieceSpiral, D, appear});

    // 6) no final, as marcas de movimento entram pela esquerda
    const double swoosh = easeOut(span(f, 0.12, 0.42));
    if (swoosh > 0)
        out.push_back({PieceMotion, QTransform::fromTranslate(-s * 70 * (1 - swoosh), 0) * D, swoosh});

    // 7) o que já virou passa por cima da espiral e some
    if (cover >= 90 && cover < 180)
        out.push_back({PieceCoverBack, flip(cover) * D, 1 - span(cover, 100, 150)});
    if (pendingBack >= 90)
        out.push_back({PiecePageBack, flip(pendingBack) * D, 1 - span(pendingBack, 110, 165)});

    // 8) os triângulos de papel voam e montam a estrela (0,92 – 1,5 s)
    if (t < 1.5) {
        const auto targets = starTriangles(sym, L);
        const QRectF triHome = splashPieceRect(PieceTriangleLight, l);
        const auto canon = canonicalTriangle(triHome);
        for (int i = 0; i < 10; ++i) {
            const double start = 0.92 + 0.035 * i;
            const double alpha = span(t, start, start + 0.06) * (1 - span(t, 1.36, 1.5));
            if (alpha <= 0)
                continue;
            const double p = easeOutBack(span(t, start, start + 0.34));
            const Tri& tri = targets[size_t(i)];
            const QPointF cen = (tri.a + tri.b + tri.c) / 3;
            QPointF dir = cen - starR.center();
            const double len = std::max(1.0, std::hypot(dir.x(), dir.y()));
            dir /= len;
            const double dist = l.stage.width() * (0.55 + 0.25 * rnd(i, 1));
            const QPointF off = dir * dist + QPointF(-dir.y(), dir.x()) * l.stage.width() * 0.2 * (rnd(i, 4) - 0.5);
            const double spin = (rnd(i, 2) > 0.5 ? 1 : -1) * (120 + 160 * rnd(i, 3));
            const QTransform slot = triangleMap(canon[0], canon[1], canon[2], tri.a, tri.c, tri.b);
            const QTransform fly = about(cen, spin * (1 - p), 0.5 + 0.5 * p, 0.5 + 0.5 * p, off.x() * (1 - p), off.y() * (1 - p));
            out.push_back({i % 2 ? PieceTriangleDark : PieceTriangleLight, slot * fly * D, alpha});
        }
    }

    // 9) confete de papel no final: estoura do caderno, gira, cai um pouco e some
    if (f > 0) {
        constexpr int kPieces = 26;
        const QPointF c = starR.center();
        const QRectF home = splashPieceRect(PieceConfetti0, l);
        const double fade = 1 - span(f, 0.78, 1.0);
        for (int i = 0; i < kPieces; ++i) {
            const double start = 0.2 + 0.1 * rnd(i, 5);
            const double burst = easeOut(span(f, start, start + 0.5));
            if (burst <= 0)
                continue;
            const double ang = 2 * kPi * (i + 0.4 * rnd(i, 1)) / kPieces;
            const double dist = l.stage.width() * (0.12 + (0.48 + 0.22 * rnd(i, 2)) * burst);
            const QPointF pos = c + QPointF(std::cos(ang), std::sin(ang)) * dist + QPointF(0, l.stage.width() * 0.14 * burst * burst);
            const double spin = 360 * rnd(i, 3) + (rnd(i, 6) > 0.5 ? 1 : -1) * 420 * burst;
            const double sc = 0.8 + 0.6 * rnd(i, 4);
            out.push_back({PieceConfetti0 + i % kSplashConfettiKinds,
                           about(home.center(), spin, sc, sc, pos.x() - home.center().x(), pos.y() - home.center().y()),
                           std::min(1.0, burst * 4) * fade});
        }
    }

    // 10) o nome surge com um pulinho (1,12 – 1,45 s)
    const double named = easeOutBack(span(t, 1.12, 1.45));
    if (named > 0 || t >= 1.12) {
        const QRectF nameR = splashPieceRect(PieceName, l);
        const double k = 0.85 + 0.15 * named;
        out.push_back({PieceName, about(nameR.center(), 0, k, k, 0, s * 12 * (1 - named)), span(t, 1.12, 1.24)});
    }

    // 11) a tira de progresso: a fração MEDIDA, ou três bolinhas que passeiam sem avançar
    const double strip = splashStripOpacity(t);
    if (strip > 0) {
        out.push_back({PieceStripBack, QTransform(), strip});
        const QRectF in = innerBar(l.bar);
        if (progress >= 0) {
            const double w = clamp01(progress);
            if (w > 0.005) {
                const double minW = in.height() / std::max(1.0, in.width());
                out.push_back({PieceStripFill, about(QPointF(in.left(), in.center().y()), 0, std::max(w, minW), 1), strip});
            }
        } else {
            for (int k = 0; k < 3; ++k) {
                const double phase = std::fmod(steps(t, 10) * 0.55 + k * 0.12, 1.0);
                const double x = (in.width() - in.height()) * phase;
                out.push_back({PieceDot, QTransform::fromTranslate(x, 0), strip * (1 - std::abs(phase - 0.5))});
            }
        }
    }
    return out;
}

double splashStripOpacity(double t) { return smooth(span(t, 1.25, 1.55)); }

QString splashCaption(double progress)
{
    return progress < 0 ? QStringLiteral("Montando o ateliê…")
           : progress < 1 ? QStringLiteral("Preparando seus projetos… %1%").arg(int(std::floor(progress * 100)))
                          : QStringLiteral("Tudo pronto!");
}

void paintSplash(QPainter& painter, const QSizeF& size, double t, double progress, double finale)
{
    if (size.width() < 8 || size.height() < 8)
        return;
    const SplashLayout l = splashLayout(size);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    background(painter, size);
    const QTransform base = painter.worldTransform();
    std::array<QImage, kSplashPieceCount> images;
    for (const SplashSprite& sp : splashSprites(l, t, progress, finale)) {
        if (sp.opacity <= 0.002)
            continue;
        QImage& img = images[size_t(sp.piece)];
        if (img.isNull())
            img = renderSplashPiece(sp.piece, l, 1.0);
        painter.setWorldTransform(sp.transform * base, false);
        painter.setOpacity(clamp01(sp.opacity));
        painter.drawImage(splashPieceRect(sp.piece, l), img);
    }
    painter.setWorldTransform(base, false);
    const double strip = splashStripOpacity(t);
    if (strip > 0) { // a legenda (no aplicativo é um Text do QML, com o mesmo texto)
        QFont font = painter.font();
        font.setPixelSize(std::max(11, int(l.bar.height() * 0.95)));
        font.setBold(true);
        painter.setFont(font);
        painter.setOpacity(strip * 0.85);
        painter.setPen(kInk);
        painter.drawText(l.caption, Qt::AlignHCenter | Qt::AlignTop, splashCaption(progress));
    }
    painter.restore();
}

} // namespace flippad::brand
