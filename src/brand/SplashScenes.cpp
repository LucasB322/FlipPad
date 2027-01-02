#include "brand/SplashScenes.h"

#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QRadialGradient>

#include <algorithm>
#include <array>
#include <cmath>

#include "brand/SvgArt.h"
#include "brand/Textures.h"
#include "domain/Language.h"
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
const QColor kCover(0x38, 0x31, 0x2C);        // capa do caderno fechado: cartão preto-marrom (o do vídeo)
const QColor kCoverPanel(0x4A, 0x41, 0x39);
const QColor kCoverInside(0x6C, 0x60, 0x53);
const QColor kPageBack(0xF0, 0xE7, 0xD0);
const QColor kCardInk(0x2C, 0x28, 0x26);      // o "preto" de papel do vídeo: cartão preto quente, não tinta azulada
const QColor kShadow(0x3A, 0x1E, 0x06);       // sombra sobre papel (marrom bem escuro; a opacidade vem do desfoque)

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

// A orelha da folha (px): a dobra (a, b), a ponta dobrada e onde o canto estava (a ponta refletida na dobra).
struct CornerGeo {
    QPointF a, b, tip, corner;
};

CornerGeo cornerGeo(const SvgArt& sym, const QTransform& L)
{
    CornerGeo g;
    const ArtElement* sheet = largestOf(sym, QStringLiteral("folha"), true);
    QPolygonF pts;
    for (const ArtElement& e : sym.elements())
        if (e.group == QLatin1String("folha") && &e != sheet)
            pts += e.path.toFillPolygon();
    if (pts.isEmpty())
        return g;
    double lo = 1e9, hi = -1e9;
    for (const QPointF& p : pts) {
        const double d = p.x() - p.y(); // ao longo da diagonal da orelha
        if (d < lo) {
            lo = d;
            g.a = p;
        }
        if (d > hi) {
            hi = d;
            g.b = p;
        }
    }
    QPointF u = g.b - g.a;
    u /= std::max(1e-6, std::hypot(u.x(), u.y()));
    double far = -1;
    for (const QPointF& p : pts) {
        const QPointF v = p - g.a;
        const double d = std::abs(v.x() * u.y() - v.y() * u.x());
        if (d > far) {
            far = d;
            g.tip = p;
        }
    }
    const QPointF v = g.tip - g.a;
    const double along = v.x() * u.x() + v.y() * u.y();
    g.corner = g.a + 2 * along * u - v;
    g.a = L.map(g.a);
    g.b = L.map(g.b);
    g.tip = L.map(g.tip);
    g.corner = L.map(g.corner);
    return g;
}

// O canto enrolando (px), no tamanho máximo (o vídeo): a dobra a 2,4x a distância da orelha até o canto e o verso
// rolado, bem mais curto que uma dobra lisa (o papel faz um rolo). A ponta aponta para o meio da folha.
struct Curl {
    QPointF p1, p2, tip, hinge;
};
constexpr double kCurlScale = 2.4;

Curl curlAt(const CornerGeo& g)
{
    Curl k;
    const QPointF c = g.corner;
    k.p1 = c + (g.a - c) * kCurlScale;
    k.p2 = c + (g.b - c) * kCurlScale;
    k.hinge = (k.p1 + k.p2) / 2;
    QPointF n = k.hinge - c; // para dentro da folha, perpendicular à dobra
    const double d = std::max(1e-6, std::hypot(n.x(), n.y()));
    n /= d;
    k.tip = k.hinge + n * d * 0.5;
    return k;
}

QPainterPath curlPath(const CornerGeo& g)
{
    // o rolo visto de cima: uma faixa ao longo da dobra, com a borda do rolo quase paralela a ela e as pontas finas
    const Curl k = curlAt(g);
    const QPointF out = (k.tip - k.hinge) * 1.36;
    QPainterPath path(k.p1);
    path.cubicTo(k.p1 + out + (k.p2 - k.p1) * 0.12, k.p2 + out + (k.p1 - k.p2) * 0.12, k.p2);
    path.quadTo(k.hinge + (g.corner - k.hinge) * 0.12, k.p1); // a dobra, um pouco curva (o papel rola)
    path.closeSubpath();
    return path;
}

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

// A caixa de uma peça SEM a margem da sombra (px inteiros): onde o desenho dela fica.
QRectF pieceRectUnaligned(int piece, const SplashLayout& l);
QRectF bareRect(int piece, const SplashLayout& l) { return QRectF(pieceRectUnaligned(piece, l).toAlignedRect()); }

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
    const QRectF home = bareRect(piece, l);
    switch (piece) {
    case PieceShadow: { // a sombra do caderno na mesa: a silhueta (folhas de trás + folha), deslocada; o desfoque vem depois
        QPainterPath silhouette;
        for (const ArtElement& e : sym.elements())
            if (e.hasFill() && (e.group == QLatin1String("paginas") || e.group == QLatin1String("folha")))
                silhouette.addPath(L.map(e.path));
        p.setPen(QPen(kShadow, s * 13, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(kShadow);
        p.drawPath(silhouette.translated(s * 9, s * 13));
        break;
    }
    case PiecePages:
        sym.paintFiltered(p, L, 1.0, group("paginas"));
        break;
    case PieceSheet: { // a folha pautada SEM a orelha (a orelha é uma peça: ela levanta e dobra)
        const ArtElement* sheet = largestOf(sym, QStringLiteral("folha"), true);
        sym.paintFiltered(p, L, 1.0, [sheet](const ArtElement& e) {
            return (e.group == QLatin1String("folha") && &e == sheet) || e.group == QLatin1String("linhas");
        });
        break;
    }
    case PieceCorner: { // a orelha: os elementos da folha que não são a folha
        const ArtElement* sheet = largestOf(sym, QStringLiteral("folha"), true);
        sym.paintFiltered(p, L, 1.0, [sheet](const ArtElement& e) { return e.group == QLatin1String("folha") && &e != sheet; });
        break;
    }
    case PieceStarBack: // o verso da estrela: o mesmo recorte, sem rosto e sem o brilho
        if (const ArtElement* star = largestOf(sym, QStringLiteral("estrela"), true)) {
            p.setPen(QPen(kInk, star->strokeWidth * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(kStarFold.lighter(108));
            p.drawPath(L.map(star->path));
        }
        break;
    case PieceGlint: { // um raio do brilho: uma agulha creme-dourada (a ponta de fora mais fina)
        const QPointF a(home.center().x(), home.bottom()), b(home.center().x(), home.top());
        const double w = home.width() * 0.5;
        QPainterPath ray;
        ray.moveTo(a + QPointF(-w * 0.35, 0));
        ray.quadTo(a + QPointF(-w, (b.y() - a.y()) * 0.4), b);
        ray.quadTo(a + QPointF(w, (b.y() - a.y()) * 0.4), a + QPointF(w * 0.35, 0));
        ray.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xFF, 0xF6, 0xC8));
        p.drawPath(ray);
        break;
    }
    case PieceCurl: { // o verso do canto enrolando: sombreado perto da dobra, claro na ponta
        const CornerGeo g = cornerGeo(sym, L);
        const QPainterPath curl = curlPath(g);
        const Curl k = curlAt(g);
        QLinearGradient shade(k.hinge, k.tip);
        shade.setColorAt(0.0, QColor(0xCF, 0xC0, 0xA0));
        shade.setColorAt(0.3, QColor(0xEE, 0xE3, 0xCA));
        shade.setColorAt(0.75, QColor(0xFC, 0xF6, 0xE8));
        shade.setColorAt(1.0, QColor(0xF2, 0xE8, 0xD2));
        p.setPen(QPen(QColor(0x8C, 0x7B, 0x60), s * 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); // o verso não tem borda preta
        p.setBrush(shade);
        p.drawPath(curl);
        break;
    }
    case PieceSparkle: { // brilhinho de quatro pontas, de papel branco
        const QPointF c = home.center();
        const double r = home.width() * 0.48, k = r * 0.22;
        QPainterPath star;
        star.moveTo(c + QPointF(0, -r));
        star.quadTo(c + QPointF(k, -k), c + QPointF(r, 0));
        star.quadTo(c + QPointF(k, k), c + QPointF(0, r));
        star.quadTo(c + QPointF(-k, k), c + QPointF(-r, 0));
        star.quadTo(c + QPointF(-k, -k), c + QPointF(0, -r));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xFF, 0xFD, 0xF2));
        p.drawPath(star);
        break;
    }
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
    case PieceSlab: { // de trás para a frente: a capa de trás escura e duas folhas creme (as bordas que aparecem)
        const QColor edges[] = {kCover.darker(125), kPageBack.darker(108), kPageBack};
        const double offsets[] = {14, 9.5, 5};
        for (int k = 0; k < 3; ++k) {
            const double o = s * offsets[k];
            paintSheetSilhouette(p, sym, L * QTransform::fromTranslate(o, o * 1.15), s, edges[k], kCutInk);
        }
        break;
    }
    case PieceRay0:
    case PieceRay0 + 1:
    case PieceRay0 + 2: { // uma tira de papel do estouro (deitada; a coreografia gira e afasta): pontas arredondadas
        static const std::array<QColor, kSplashRayKinds> colors = {kStar, QColor(0xF6, 0x9A, 0x3E), kWhite};
        const double h = home.height(), cy = home.center().y();
        QPainterPath wedge; // a ponta de dentro (esquerda) fina, a de fora larga: um corte de tesoura
        wedge.moveTo(home.left() + h * 0.2, cy - h * 0.06);
        wedge.lineTo(home.right() - h * 0.25, cy - h * 0.3);
        wedge.quadTo(home.right() - h * 0.08, cy, home.right() - h * 0.25, cy + h * 0.3);
        wedge.lineTo(home.left() + h * 0.2, cy + h * 0.06);
        wedge.closeSubpath();
        p.setPen(QPen(colors[size_t(piece - PieceRay0)].darker(112), std::max(0.6, s * 0.8), Qt::SolidLine, Qt::RoundCap,
                      Qt::RoundJoin));
        p.setBrush(colors[size_t(piece - PieceRay0)]);
        p.drawPath(wedge);
        break;
    }
    default: { // confete: tira, triângulo ou estrelinha, em 5 cores
        static const std::array<QColor, 5> colors = {kStar, kPink, kBlue, kGreen, kWhite};
        const int k = piece - PieceConfetti0;
        const double size = home.width() * 0.36;
        p.translate(home.center());
        p.setBrush(colors[size_t(k / 3) % colors.size()]);
        p.setPen(QPen(colors[size_t(k / 3) % colors.size()].darker(118), std::max(0.8, size * 0.06), Qt::SolidLine,
                      Qt::RoundCap, Qt::RoundJoin));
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
    case PieceSlab:
        return group("folha").united(group("linhas")).adjusted(-s * 2, -s * 2, s * 18, s * 21);
    case PieceCorner: {
        const ArtElement* sheet = largestOf(sym, QStringLiteral("folha"), true);
        QRectF r;
        for (const ArtElement& e : sym.elements())
            if (e.group == QLatin1String("folha") && &e != sheet)
                r = r.united(e.path.boundingRect().adjusted(-e.strokeWidth, -e.strokeWidth, e.strokeWidth, e.strokeWidth));
        return L.mapRect(r).adjusted(-2, -2, 2, 2);
    }
    case PieceStarBack:
        return group("estrela");
    case PieceCurl:
        return curlPath(cornerGeo(sym, L)).boundingRect().adjusted(-s * 7, -s * 7, s * 7, s * 7);
    case PieceGlint: { // a base fica no centro da estrela; a coreografia gira e afasta
        const QPointF c = group("estrela").center();
        const double w = s * 18, len = s * 74;
        return QRectF(c.x() - w / 2, c.y() - len, w, len);
    }
    case PieceSparkle: {
        const QPointF c = group("estrela").center();
        const double d = s * 46;
        return QRectF(c.x() - d / 2, c.y() - d / 2, d, d);
    }
    case PieceRay0:
    case PieceRay0 + 1:
    case PieceRay0 + 2: { // uma tira deitada, centrada na estrela (a coreografia gira e afasta)
        const QPointF c = group("estrela").center();
        const double len = l.stage.width() * 0.17, h = len * 0.24;
        return QRectF(c.x() - len / 2, c.y() - h / 2, len, h);
    }
    default: {
        const double side = s * 44;
        return QRectF(l.stage.center() - QPointF(side / 2, side / 2), QSizeF(side, side));
    }
    }
}
} // namespace

namespace {
// As peças de papel trazem a própria sombra macia (pintada junto, uma vez): a imagem tem uma margem para ela.
bool hasPaperShadow(int piece)
{
    switch (piece) {
    case PieceSheet: case PieceCorner: case PieceSpiral: case PieceMotion: case PieceStar: case PieceStarBack:
    case PieceCover: case PieceCoverBack: case PiecePageBack: case PieceTriangleLight: case PieceTriangleDark: case PieceName:
    case PieceGlint: case PieceSparkle: case PieceCurl:
        return true;
    default:
        return piece >= PieceRay0; // tiras e confete
    }
}

double unitScale(const SplashLayout& l)
{
    static const double width = std::max(1.0, symbol().viewBox().width());
    return l.stage.width() / width;
}
} // namespace

// em px inteiros: a imagem da peça cai exatamente nos pixels da tela (sem reamostrar as bordas)
QRectF splashPieceRect(int piece, const SplashLayout& l)
{
    const double pad = hasPaperShadow(piece) ? std::ceil(unitScale(l) * 18) : 0.0;
    return QRectF(pieceRectUnaligned(piece, l).adjusted(-pad, -pad, pad, pad).toAlignedRect());
}

namespace {
// O acabamento de PAPEL (dez/2026, o vídeo 1000508599): a tinta da logo vira cartão preto quente, com a luz pegando na
// borda de cima do recorte (a espessura do cartão); o papel claro ganha fibras (uma variação leve de brilho).
bool isPaperPiece(int piece)
{
    switch (piece) {
    case PiecePages: case PieceSheet: case PieceCorner: case PieceSpiral: case PieceMotion: case PieceStar:
    case PieceStarBack: case PieceFace: case PieceFaceHappy: case PieceName: case PieceCover: case PieceCoverBack:
    case PiecePageBack: case PieceTriangleLight: case PieceTriangleDark: case PieceStripBack: case PieceSlab:
    case PieceCurl:
        return true;
    default:
        return false;
    }
}

void paperFinish(QImage& img, double unitPx, int inkLevel)
{
    const int w = img.width(), h = img.height();
    if (w < 2 || h < 2)
        return;
    // as fibras: um fator de brilho por ponto de uma textura de 128 px (1024 = 1,0), calculado uma vez
    static const std::vector<int> fiber = [] {
        const QImage grain = paperTexture(128, QColor(128, 128, 128), 5, 1.8).convertToFormat(QImage::Format_RGB32);
        std::vector<int> f(size_t(128) * 128);
        for (int y = 0; y < 128; ++y)
            for (int x = 0; x < 128; ++x)
                f[size_t(y) * 128 + size_t(x)] = 1024 + int(std::lround((qGray(grain.pixel(x, y)) - 128) * 0.004 * 1024));
        return f;
    }();
    std::vector<quint8> ink(size_t(w) * size_t(h), 0);
    for (int y = 0; y < h; ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        quint8* mask = &ink[size_t(y) * size_t(w)];
        for (int x = 0; x < w; ++x) {
            const int a = qAlpha(line[x]);
            mask[x] = a >= 60 && (qRed(line[x]) + qGreen(line[x]) + qBlue(line[x])) * 255 < 3 * inkLevel * a; // a tinta
        }
    }
    const int lift = std::max(1, int(std::lround(unitPx * 2.6))); // a luz pega nos primeiros px da borda de cima
    for (int y = 0; y < h; ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        const int* fr = &fiber[size_t(y & 127) * 128];
        const quint8* mask = &ink[size_t(y) * size_t(w)];
        for (int x = 0; x < w; ++x) {
            const QRgb px = line[x];
            const int a = qAlpha(px);
            if (a == 0)
                continue;
            if (!mask[x]) { // papel: as fibras (escalar o pré-multiplicado dá o mesmo que escalar a cor)
                const int f = fr[x & 127];
                line[x] = qRgba(std::min(a, (qRed(px) * f) >> 10), std::min(a, (qGreen(px) * f) >> 10),
                                std::min(a, (qBlue(px) * f) >> 10), a);
                continue;
            }
            // tinta: vira cartão preto quente; a luz pega na borda de cima (gradual nos primeiros `lift` px)
            const float af = float(a) / 255.0f;
            const float avg = float(qRed(px) + qGreen(px) + qBlue(px)) / (3.0f * af);
            const float k = std::clamp((float(inkLevel) - avg) / 36.0f, 0.0f, 1.0f); // a tinta inteira; a borda, em parte
            int edge = 0;
            while (edge < lift && y - edge - 1 >= 0 && ink[size_t(y - edge - 1) * size_t(w) + size_t(x)])
                ++edge;
            const float light = edge < lift ? 26.0f * (1.0f - float(edge) / float(lift)) * af : 0.0f;
            const auto mix = [&](int c, int target, float extra) {
                return std::clamp(int(float(c) * (1 - k) + float(target) * af * k + extra + 0.5f), 0, a);
            };
            line[x] = qRgba(mix(qRed(px), kCardInk.red(), light), mix(qGreen(px), kCardInk.green(), light),
                            mix(qBlue(px), kCardInk.blue(), light * 0.9f), a);
        }
    }
}

// O alfa da imagem desfocado: três caixas seguidas (quase uma gaussiana de desvio ~ radius), em px da imagem.
std::vector<int> blurredAlpha(const QImage& img, int radius)
{
    const int w = img.width(), h = img.height();
    std::vector<int> a(size_t(w) * size_t(h)), tmp(size_t(w) * size_t(h));
    for (int y = 0; y < h; ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < w; ++x)
            a[size_t(y) * size_t(w) + size_t(x)] = qAlpha(line[x]);
    }
    const int r = std::max(1, radius);
    const long inv = (1L << 20) / (2 * r + 1); // dividir pela janela = multiplicar (ponto fixo): bem mais barato
    std::vector<long> col(static_cast<size_t>(w), 0L);
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < h; ++y) { // horizontal
            const int* row = &a[size_t(y) * size_t(w)];
            int* out = &tmp[size_t(y) * size_t(w)];
            long sum = 0;
            for (int x = 0; x <= r && x < w; ++x)
                sum += row[x];
            for (int x = 0; x < w; ++x) {
                out[x] = int((sum * inv) >> 20);
                if (x + r + 1 < w)
                    sum += row[x + r + 1];
                if (x - r >= 0)
                    sum -= row[x - r];
            }
        }
        std::fill(col.begin(), col.end(), 0L); // vertical, linha a linha (amigo da memória)
        for (int y = 0; y <= r && y < h; ++y)
            for (int x = 0; x < w; ++x)
                col[size_t(x)] += tmp[size_t(y) * size_t(w) + size_t(x)];
        for (int y = 0; y < h; ++y) {
            int* out = &a[size_t(y) * size_t(w)];
            for (int x = 0; x < w; ++x)
                out[x] = int((col[size_t(x)] * inv) >> 20);
            if (y + r + 1 < h) {
                const int* add = &tmp[size_t(y + r + 1) * size_t(w)];
                for (int x = 0; x < w; ++x)
                    col[size_t(x)] += add[x];
            }
            if (y - r >= 0) {
                const int* rem = &tmp[size_t(y - r) * size_t(w)];
                for (int x = 0; x < w; ++x)
                    col[size_t(x)] -= rem[x];
            }
        }
    }
    return a;
}

// A sombra macia de uma silhueta: marrom-escuro com o alfa desfocado (vezes `alpha`), deslocada (dx, dy) px. Sombras
// largas são calculadas em meia resolução e ampliadas (macias como são, ficam iguais; a conta cai a um quarto).
QImage softShadow(const QImage& img, int dx, int dy, int radius, double alpha)
{
    const int w = img.width(), h = img.height();
    const int k = radius >= 6 && w >= 8 && h >= 8 ? 2 : 1;
    const QImage src = k == 1 ? img : img.scaled(w / k, h / k, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const int sw = src.width(), sh = src.height();
    const std::vector<int> a = blurredAlpha(src, std::max(1, radius / k));
    QImage shade(sw, sh, QImage::Format_ARGB32_Premultiplied);
    const int scale = int(std::lround(256 * std::clamp(alpha, 0.0, 1.0)));
    for (int y = 0; y < sh; ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(shade.scanLine(y));
        const int* row = &a[size_t(y) * size_t(sw)];
        for (int x = 0; x < sw; ++x) {
            const int v = (row[x] * scale) >> 8;
            line[x] = qRgba(kShadow.red() * v / 255, kShadow.green() * v / 255, kShadow.blue() * v / 255, v);
        }
    }
    QImage out(w, h, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawImage(QRectF(dx, dy, w, h), shade);
    return out;
}

// A peça de papel com a própria sombra por baixo (a luz vem de cima, à esquerda): sombra deslocada e, por cima, a peça.
QImage withSoftShadow(const QImage& img, int dx, int dy, int radius, double alpha)
{
    QImage out = softShadow(img, dx, dy, radius, alpha);
    QPainter p(&out);
    p.drawImage(0, 0, img);
    return out;
}
} // namespace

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
    const double unit = unitScale(layout) * dpr; // 1 unidade da logo, em px da imagem
    const auto px = [unit](double units) { return int(std::lround(units * unit)); };
    if (piece == PieceShadow) { // macia: pintada e desfocada em meia resolução (a conta cai a um quarto), depois ampliada
        const QSize full(img.width(), img.height());
        QImage half(std::max(1, full.width() / 2), std::max(1, full.height() / 2), QImage::Format_ARGB32_Premultiplied);
        half.fill(Qt::transparent);
        {
            QPainter p(&half);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.scale(half.width() / home.width(), half.height() / home.height());
            p.translate(-home.topLeft());
            paintPiece(p, piece, layout);
        }
        const QImage soft = softShadow(half, 0, 0, std::max(1, px(8) / 2), 0.4);
        img = QImage(full, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        {
            QPainter p(&img);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.drawImage(QRect(QPoint(0, 0), full), soft);
        }
        img.setDevicePixelRatio(dpr);
        return img;
    }
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.translate(-home.topLeft());
        paintPiece(p, piece, layout);
    }
    img.setDevicePixelRatio(1.0); // o acabamento trabalha em px da imagem
    {
        if (isPaperPiece(piece)) // a capa é cartão escuro de propósito: só o contorno conta como tinta
            paperFinish(img, unit, piece == PieceCover || piece == PieceCoverBack ? 40 : 96);
        if (hasPaperShadow(piece)) {
            const bool small = piece >= PieceRay0 || piece == PieceGlint || piece == PieceSparkle;
            img = small ? withSoftShadow(img, px(2.5), px(3.5), std::max(1, px(2.5)), 0.3)
                        : withSoftShadow(img, px(3), px(4.5), std::max(1, px(4.5)), piece == PieceSheet ? 0.2 : 0.27);
        }
    }
    img.setDevicePixelRatio(dpr);
    return img;
}

namespace {
// ------------------------------------------------------------------ as coreografias
// O que todas usam: as posições de repouso (px) e a geometria da logo.
struct Rig {
    SplashLayout l;
    SvgArt sym;
    QTransform L;
    double s = 1, W = 1;
    QRectF sheetR, starR, faceR;
    QPointF starC, mid, base; // o centro da estrela, o da folha e o meio da borda de baixo (onde o caderno pousa)
    QPointF hingeA, hingeB;   // a dobra da orelha (px)
    QPointF corner;           // onde o canto da folha estava (o canto enrolando cresce a partir dele)
    double hingeY = 0, depth = 1, tipDeg = -90, starRadius = 1;
};

Rig makeRig(const SplashLayout& l)
{
    Rig r;
    r.l = l;
    r.sym = symbol();
    r.L = r.sym.fitTransform(l.stage);
    r.s = unitScale(l);
    r.W = l.stage.width();
    r.sheetR = bareRect(PieceSheet, l);
    r.starR = bareRect(PieceStar, l);
    r.faceR = bareRect(PieceFace, l);
    r.starC = r.starR.center();
    r.mid = r.sheetR.center();
    r.base = QPointF(r.sheetR.center().x(), r.sheetR.bottom());
    r.hingeY = r.L.map(QPointF(0, hingeUnits(r.sym))).y();
    r.depth = r.sheetR.height() * 2.4;
    const CornerGeo g = cornerGeo(r.sym, r.L);
    r.hingeA = g.a;
    r.hingeB = g.b;
    r.corner = g.corner;
    const auto tris = starTriangles(r.sym, r.L); // a ponta de cima: o raio e o ângulo das pontas
    const QPointF tip = tris[0].c - r.starC;
    r.starRadius = std::max(1.0, std::hypot(tip.x(), tip.y()));
    r.tipDeg = std::atan2(tip.y(), tip.x()) * 180 / kPi;
    return r;
}

void push(std::vector<SplashSprite>& out, int piece, const QTransform& m, double alpha)
{
    if (alpha > 0.002)
        out.push_back({piece, m, std::min(1.0, alpha)});
}

// Escala nos eixos da própria peça (em volta de o), desloca nesses eixos, gira e leva o ponto o para `to`.
QTransform place(QPointF o, double sx, double sy, QPointF shift, double degrees, QPointF to)
{
    return QTransform::fromTranslate(-o.x(), -o.y()) * QTransform::fromScale(sx, sy)
           * QTransform::fromTranslate(shift.x(), shift.y()) * QTransform().rotate(degrees)
           * QTransform::fromTranslate(to.x(), to.y());
}

// A orelha da folha: a distância até a dobra vezes k (1 = deitada; < 1 levantando; > 1 o canto enrola mais).
QTransform foldCorner(const Rig& r, double k)
{
    const QPointF a = r.hingeA, b = r.hingeB;
    const double deg = std::atan2(b.y() - a.y(), b.x() - a.x()) * 180 / kPi;
    return QTransform::fromTranslate(-a.x(), -a.y()) * QTransform().rotate(-deg) * QTransform::fromScale(1, k)
           * QTransform().rotate(deg) * QTransform::fromTranslate(a.x(), a.y());
}

// O pulinho da estrela (os quadros de kHop), x de 0 a 1, com as poses emendadas.
Pose hopPose(double x)
{
    const double at = clamp01(x) * double(kHop.size());
    const size_t i = std::min(kHop.size() - 1, size_t(at));
    const Pose& a = kHop[i];
    const Pose& b = kHop[(i + 1) % kHop.size()];
    const double u = smooth(at - double(i));
    return {a.dx + (b.dx - a.dx) * u, a.dy + (b.dy - a.dy) * u, a.rot + (b.rot - a.rot) * u, a.sx + (b.sx - a.sx) * u,
            a.sy + (b.sy - a.sy) * u};
}

QTransform poseAt(const Rig& r, const Pose& q, double pop = 1.0)
{
    return about(r.starC, q.rot, q.sx * pop, q.sy * pop, q.dx * r.s, q.dy * r.s);
}

// O estouro de tiras de papel saindo de TRÁS do caderno (x: 0 = começo, 1 = fim; fora disso, nada).
void pushStrips(std::vector<SplashSprite>& out, const Rig& r, double x, int count, int salt)
{
    if (x <= 0 || x >= 1)
        return;
    const QRectF home = bareRect(PieceRay0, r.l);
    for (int i = 0; i < count; ++i) {
        const double deg = 360.0 * (i + 0.4 * (rnd(i, salt) - 0.5)) / count - 90;
        const double a = deg * kPi / 180;
        const double go = easeOut(span(x, 0.0, 0.5 + 0.25 * rnd(i, salt + 1)));
        const double radius = r.W * (0.26 + (0.3 + 0.16 * rnd(i, salt + 2)) * go);
        const double len = (0.6 + 0.55 * rnd(i, salt + 3)) * (0.45 + 0.55 * go) * (1 - 0.45 * span(x, 0.55, 1.0));
        const double alpha = span(x, 0.0, 0.06) * (1 - span(x, 0.5 + 0.25 * rnd(i, salt + 4), 0.95));
        const QPointF to = r.mid + QPointF(std::cos(a), std::sin(a)) * radius;
        push(out, PieceRay0 + (i + salt) % kSplashRayKinds,
             place(home.center(), len, 0.8 + 0.4 * rnd(i, salt + 5), QPointF(), deg, to), alpha);
    }
}

// Estrelinhas e triângulos de papel voando para fora, girando em 3D (por cima de tudo).
void pushSparks(std::vector<SplashSprite>& out, const Rig& r, double x, int count, int salt, const std::array<int, 4>& kinds)
{
    if (x <= 0 || x >= 1)
        return;
    const QRectF home = bareRect(PieceConfetti0, r.l);
    for (int i = 0; i < count; ++i) {
        const double start = 0.08 * rnd(i, salt);
        const double go = easeOut(span(x, start, start + 0.55));
        if (go <= 0)
            continue;
        const double a = 2 * kPi * (i + 0.45 * rnd(i, salt + 1)) / count;
        const double dist = r.W * (0.2 + (0.42 + 0.2 * rnd(i, salt + 2)) * go);
        const QPointF to = r.mid + QPointF(std::cos(a), std::sin(a)) * dist + QPointF(0, r.W * 0.08 * go * go);
        const double spin = 360 * rnd(i, salt + 3) + (rnd(i, salt + 6) > 0.5 ? 1 : -1) * 300 * go;
        const double sc = 0.65 + 0.55 * rnd(i, salt + 4);
        const double flutter = std::max(0.15, std::abs(std::cos(2 * kPi * rnd(i, salt + 7) + 4 * kPi * go)));
        const double alpha = std::min(1.0, go * 5) * (1 - span(x, 0.62 + 0.2 * rnd(i, salt + 5), 1.0));
        push(out, PieceConfetti0 + kinds[size_t(i) % kinds.size()],
             about(home.center(), 0, flutter, 1) * place(home.center(), sc, sc, QPointF(), spin, to), alpha);
    }
}

// O brilho da estrela (x: 0..1), por baixo dela: cunhas pequenas de papel (amarelo, laranja, creme) saindo da borda
// e, entre as pontas, agulhas de luz.
void pushGlints(std::vector<SplashSprite>& out, const Rig& r, double x)
{
    if (x <= 0 || x >= 1)
        return;
    const QRectF wedge = bareRect(PieceRay0, r.l);
    const QRectF g = bareRect(PieceGlint, r.l);
    const QPointF foot(g.center().x(), g.bottom());
    for (int i = 0; i < 14; ++i) {
        const double deg = r.tipDeg + 36 * (i % 10) + (i >= 10 ? 18 : 0) + 8 * (rnd(i, 31) - 0.5);
        const double grow = std::sin(kPi * span(x, 0.05 * (i % 4), 0.7 + 0.05 * (i % 4)));
        if (i % 2 == 1 && i < 10) { // entre as pontas: agulhas de luz, mais perto do centro
            const double rho = r.starRadius * 0.6 + r.s * 6 * x;
            push(out, PieceGlint, place(foot, 0.6 + 0.4 * grow, 0.3 + 0.6 * grow, QPointF(0, -rho), deg + 90, r.starC),
                 grow * 1.4);
            continue;
        }
        const double rho = r.starRadius * (1.0 + 0.12 * rnd(i, 32)) + r.s * 10 * x;
        const double a = deg * kPi / 180;
        const QPointF to = r.starC + QPointF(std::cos(a), std::sin(a)) * (rho + wedge.width() * 0.2 * grow);
        push(out, PieceRay0 + i % kSplashRayKinds, place(wedge.center(), 0.38 * (0.3 + 0.7 * grow), 0.55, QPointF(), deg, to),
             grow * 1.5);
    }
}

// Brilhinhos de quatro pontas piscando nas pontas da estrela (x: 0..1), por cima.
void pushSparkles(std::vector<SplashSprite>& out, const Rig& r, double x)
{
    if (x <= 0 || x >= 1)
        return;
    const QRectF home = bareRect(PieceSparkle, r.l);
    constexpr std::array<int, 3> tips = {0, 2, 4};
    for (int k = 0; k < 3; ++k) {
        const double a0 = 0.12 * k;
        const double twinkle = std::sin(kPi * span(x, a0, a0 + 0.5));
        const double a = (r.tipDeg + 72 * tips[size_t(k)] + 14) * kPi / 180;
        const QPointF to = r.starC + QPointF(std::cos(a), std::sin(a)) * r.starRadius * 0.92;
        push(out, PieceSparkle, place(home.center(), twinkle, twinkle, QPointF(), 40 * x, to), std::min(1.0, twinkle * 2));
    }
}

void pushNameAndStrip(std::vector<SplashSprite>& out, const Rig& r, double t, double progress)
{
    // o nome surge com um pulinho (1,12 – 1,45 s)
    const double named = easeOutBack(span(t, 1.12, 1.45));
    const QRectF nameR = bareRect(PieceName, r.l);
    const double k = 0.85 + 0.15 * named;
    push(out, PieceName, about(nameR.center(), 0, k, k, 0, r.s * 12 * (1 - named)), span(t, 1.12, 1.24));
    // a tira de progresso: a fração MEDIDA, ou três bolinhas que passeiam sem avançar
    const double strip = splashStripOpacity(t);
    if (strip <= 0)
        return;
    push(out, PieceStripBack, QTransform(), strip);
    const QRectF in = innerBar(r.l.bar);
    if (progress >= 0) {
        const double w = clamp01(progress);
        if (w > 0.005) {
            const double minW = in.height() / std::max(1.0, in.width());
            push(out, PieceStripFill, about(QPointF(in.left(), in.center().y()), 0, std::max(w, minW), 1), strip);
        }
    } else {
        for (int k = 0; k < 3; ++k) {
            const double phase = std::fmod(steps(t, 10) * 0.55 + k * 0.12, 1.0);
            const double x = (in.width() - in.height()) * phase;
            push(out, PieceDot, QTransform::fromTranslate(x, 0), strip * (1 - std::abs(phase - 0.5)));
        }
    }
}

// O caderno colocado na mesa (Brilho e Dobradura): desce um pouco, inclinado, e assenta (0 – 0,5 s).
QTransform placed(const Rig& r, double t, double pulse)
{
    const double put = easeOutBack(span(t, 0.0, 0.5));
    return about(r.base, -5 * (1 - put), 1 + 0.06 * (1 - put), 1 + 0.06 * (1 - put), 0, -r.W * 0.06 * (1 - put))
           * about(r.mid, 0, pulse, pulse);
}

// O caderno fechado cai INCLINADO (em perspectiva) e assenta plano na mesa (Folheando e Capa, 0 – 0,52 s).
QTransform dropped(const Rig& r, double t)
{
    const double drop = easeOutBack(span(t, 0.0, 0.42));
    const double land = std::sin(kPi * span(t, 0.36, 0.52)) * 0.05;
    return pageFlip(34 * (1 - drop), r.sheetR.bottom(), r.sheetR.center().x(), r.depth)
           * about(r.base, -8 * (1 - drop), 1 + land, 1 - land, 0, -0.34 * r.l.stage.height() * (1 - drop));
}

void pushTableShadow(std::vector<SplashSprite>& out, const Rig& r, double landed, double appear, double pulse = 1.0)
{
    const double k = (0.7 + 0.3 * landed) * pulse;
    push(out, PieceShadow, about(r.base, 0, k, k), appear * (0.3 + 0.7 * clamp01(landed)));
}

// BRILHO — o vídeo de referência.
void brilho(std::vector<SplashSprite>& out, const Rig& r, double t, double f)
{
    const double calm = 1 - smooth(span(f, 0.0, 0.22)); // no final, o balanço da espera para
    const double wait = std::max(0.0, t - kSplashIntro);
    const double appear = span(t, 0.0, 0.12);
    const double pulse = 1 + 0.04 * std::sin(kPi * span(f, 0.16, 0.42)); // o caderno pulsa com o estouro
    const QTransform D = placed(r, t, pulse);
    pushStrips(out, r, span(f, 0.16, 1.0), 16, 3); // as tiras saem de trás de tudo
    pushTableShadow(out, r, 0.7 + 0.3 * easeOutBack(span(t, 0.0, 0.5)), appear, pulse);
    push(out, PiecePages, D, appear);
    push(out, PieceSheet, D, appear);
    // a orelha levanta de vez em quando; no final o canto ENROLA (o verso da folha aparece, grande) e volta com mola
    double k = 1;
    if (t < kSplashIntro)
        k -= 0.3 * std::sin(kPi * span(t, 1.0, 1.4));
    else
        k -= 0.24 * std::sin(kPi * span(std::fmod(wait, 1.6), 0.85, 1.45)) * calm;
    const double curlIn = span(f, 0.02, 0.09), curlOut = span(f, 0.7, 0.78);
    k += 0.35 * curlIn * (1 - curlOut) - 0.25 * std::sin(kPi * span(f, 0.74, 0.92)); // passa um pouco e assenta
    push(out, PieceCorner, foldCorner(r, k) * D, appear * (1 - curlIn + curlOut));
    const double m0 = 1 / kCurlScale; // do tamanho da orelha ao tamanho do vídeo
    const double m = m0 + (1 - m0) * (easeOut(span(f, 0.02, 0.3)) - easeInOut(span(f, 0.48, 0.74)));
    push(out, PieceCurl, about(r.corner, 0, m, m) * D, curlIn * (1 - curlOut));
    // a espiral desce por cima (0,28 – 0,62 s); as marcas de movimento entram pela esquerda (0,75 – 1,05 s)
    push(out, PieceSpiral, QTransform::fromTranslate(0, -r.W * 0.14 * (1 - easeOutBack(span(t, 0.28, 0.62)))) * D,
         span(t, 0.28, 0.36));
    push(out, PieceMotion, QTransform::fromTranslate(-r.s * 60 * (1 - easeOut(span(t, 0.75, 1.05))), 0) * D,
         span(t, 0.75, 0.9));
    // a estrela brota girando (0,55 – 0,95 s); esperando, balança e flutua; no final aperta os olhos, encolhe e estoura
    const double pop = easeOutBack(span(t, 0.55, 0.95));
    const double sway = 2 * kPi * wait / 1.6;
    const double rot = -28 * (1 - pop) + 4.5 * std::sin(sway) * calm;
    const double dy = -3.5 * r.s * (0.5 - 0.5 * std::cos(sway)) * calm;
    const double squash = std::sin(kPi * span(f, 0.0, 0.16));
    const double burst = std::sin(kPi * span(f, 0.14, 0.46));
    const QTransform star = about(r.starC, rot, pop * (1 + 0.08 * squash + 0.12 * burst),
                                  pop * (1 - 0.09 * squash + 0.12 * burst), 0, dy) * D;
    pushGlints(out, r, span(f, 0.5, 0.92));
    push(out, PieceStar, star, span(t, 0.55, 0.6));
    const double face = easeOutBack(span(t, 0.85, 1.05));
    push(out, f > 0.05 && f < 0.8 ? PieceFaceHappy : PieceFace, about(r.faceR.center(), 0, face, face) * star,
         span(t, 0.85, 0.9));
    pushSparkles(out, r, span(f, 0.55, 0.97));
    pushSparks(out, r, span(f, 0.18, 1.0), 12, 7, {2, 14, 1, 13});
}

// FOLHEANDO — o flipbook: as folhas viram sem parar e a estrela pula de folha em folha.
void folheando(std::vector<SplashSprite>& out, const Rig& r, double t, double f)
{
    const auto flip = [&](double degrees) { return pageFlip(degrees, r.hingeY, r.sheetR.center().x(), r.depth); };
    const QTransform D = dropped(r, t);
    const double appear = span(t, 0.0, 0.06);
    pushTableShadow(out, r, easeOutBack(span(t, 0.0, 0.42)), appear);
    push(out, PieceSlab, D, appear * (1 - span(f, 0.5, 0.82))); // a espessura some no final (a logo não tem)
    const double pagesIn = easeOutBack(span(f, 0.05, 0.4));     // e as folhas de trás saem de trás da folha
    push(out, PiecePages, QTransform::fromTranslate(-r.s * 16 * (1 - pagesIn), -r.s * 14 * (1 - pagesIn)) * D,
         clamp01(pagesIn * 1.6));

    // o flipbook: folha n virando (fase u) por cima da n+1
    const double wait = t - kSplashIntro;
    int n = 0;
    double u = 0;
    if (wait > 0) {
        n = int(std::floor(wait / kSplashFlipPeriod));
        u = clamp01((wait - n * kSplashFlipPeriod) / kSplashFlipTime);
        if (u > 0 && f > 0)
            u += (1 - u) * smooth(span(f, 0.0, 0.2)); // o final termina a folha que estava virando
    }
    const double pop = easeOutBack(span(t, 1.0, 1.3)); // a estrela brota na folha de cima depois da folheada
    const double face = easeOutBack(span(t, 1.18, 1.36));
    const double jump = std::sin(kPi * span(f, 0.18, 0.55));
    const bool happy = f > 0.22 && f < 0.92;
    const double settle = smooth(span(f, 0.02, 0.3)); // no final a estrela volta à pose da logo antes de pular
    const auto star = [&](int page, const QTransform& onPage, bool top) {
        Pose q = kHop[size_t(page % int(kHop.size()))];
        if (top && settle > 0) {
            const Pose& o = kHop[0];
            q = {q.dx + (o.dx - q.dx) * settle, q.dy + (o.dy - q.dy) * settle, q.rot + (o.rot - q.rot) * settle,
                 q.sx + (o.sx - q.sx) * settle, q.sy + (o.sy - q.sy) * settle};
        }
        QTransform pose = poseAt(r, q, pop);
        if (top && jump > 0)
            pose = pose * about(r.starC, 0, 1 + 0.14 * jump, 1 + 0.14 * jump, 0, -r.s * 30 * jump);
        push(out, PieceStar, pose * onPage, span(t, 1.0, 1.04));
        push(out, top && happy ? PieceFaceHappy : PieceFace, about(r.faceR.center(), 0, face, face) * pose * onPage,
             span(t, 1.18, 1.22));
    };
    const auto page = [&](int k, const QTransform& flipped, bool top, bool withStar) {
        push(out, PieceSheet, flipped * D, appear);
        push(out, PieceCorner, flipped * D, appear);
        if (withStar)
            star(k, flipped * D, top);
    };
    double pendingBack = -1; // a folha virada já passou dos 90°: o verso vai por cima da espiral
    if (u <= 0) {
        page(n, QTransform(), true, true);
    } else if (u >= 1) {
        page(n + 1, QTransform(), true, true);
    } else {
        page(n + 1, QTransform(), false, true);
        const double degrees = 180 * easeInOut(u);
        if (degrees < 90)
            page(n, flip(degrees), true, true);
        else
            pendingBack = degrees;
    }
    // a folheada da entrada: duas folhas em branco viram por cima da folha da estrela (0,5 – 1,04 s)
    const std::array<double, 2> riffle = {180 * easeInOut(span(t, 0.5, 0.86)), 180 * easeInOut(span(t, 0.68, 1.04))};
    for (int i = 1; i >= 0; --i)
        if (riffle[size_t(i)] < 90)
            page(0, flip(riffle[size_t(i)]), false, false);
    push(out, PieceSpiral, D, appear); // a espiral, sempre por cima das folhas deitadas
    const double swoosh = easeOut(span(f, 0.12, 0.42)); // no final, as marcas de movimento entram pela esquerda
    push(out, PieceMotion, QTransform::fromTranslate(-r.s * 70 * (1 - swoosh), 0) * D, swoosh);
    // o que já virou passa por cima da espiral e some
    for (double degrees : riffle)
        if (degrees >= 90 && degrees < 180)
            push(out, PiecePageBack, flip(degrees) * D, 1 - span(degrees, 110, 165));
    if (pendingBack >= 90)
        push(out, PiecePageBack, flip(pendingBack) * D, 1 - span(pendingBack, 110, 165));
    pushSparks(out, r, span(f, 0.2, 1.0), 22, 5, {2, 4, 6, 12}); // confete: estrelinha, triângulo e tira
}

// CAPA — o caderno chega fechado, com capa de cartão preto, e a capa vira; no final a estrela dá um giro no ar.
void capa(std::vector<SplashSprite>& out, const Rig& r, double t, double f)
{
    const auto flip = [&](double degrees) { return pageFlip(degrees, r.hingeY, r.sheetR.center().x(), r.depth); };
    const QTransform D = dropped(r, t);
    const double appear = span(t, 0.0, 0.06);
    const double calm = 1 - smooth(span(f, 0.0, 0.2));
    pushStrips(out, r, span(f, 0.5, 1.0), 14, 9); // o estouro quando a estrela aterrissa
    pushTableShadow(out, r, easeOutBack(span(t, 0.0, 0.42)), appear);
    push(out, PieceSlab, D, appear * (1 - span(f, 0.5, 0.82)));
    const double pagesIn = easeOutBack(span(f, 0.3, 0.62));
    push(out, PiecePages, QTransform::fromTranslate(-r.s * 16 * (1 - pagesIn), -r.s * 14 * (1 - pagesIn)) * D,
         clamp01(pagesIn * 1.6));
    push(out, PieceSheet, D, appear);
    push(out, PieceCorner, D, appear);
    // a estrela já está na folha; quando a capa abre ela acorda (o rosto aparece) e dá um pulinho
    const double wait = std::max(0.0, t - kSplashIntro);
    Pose q = kHop[0];
    if (t < kSplashIntro)
        q = hopPose(span(t, 1.0, 1.5));
    else if (std::fmod(wait, 2.2) < 0.6)
        q = hopPose(std::fmod(wait, 2.2) / 0.6);
    const Pose& o = kHop[0];
    q = {o.dx + (q.dx - o.dx) * calm, o.dy + (q.dy - o.dy) * calm, o.rot + (q.rot - o.rot) * calm,
         o.sx + (q.sx - o.sx) * calm, o.sy + (q.sy - o.sy) * calm};
    const double breathe = 1 + 0.025 * std::sin(2 * kPi * wait / 1.1) * calm;
    const double air = span(f, 0.12, 0.6);
    const double jump = std::sin(kPi * air);
    const double land = std::sin(kPi * span(f, 0.58, 0.76));
    const QTransform star = poseAt(r, q) * about(r.starC, 360 * easeInOut(air), breathe * (1 + 0.1 * land),
                                                 breathe * (1 - 0.1 * land), 0, -r.s * 48 * jump) * D;
    push(out, PieceStar, star, appear);
    const double face = easeOutBack(span(t, 0.92, 1.12));
    push(out, f > 0.1 && f < 0.85 ? PieceFaceHappy : PieceFace, about(r.faceR.center(), 0, face, face) * star,
         span(t, 0.92, 0.96));
    // a capa vira para cima por cima da espiral (0,45 – 0,92 s)
    const double cover = 180 * smooth(span(t, 0.45, 0.92));
    if (cover < 90)
        push(out, PieceCover, flip(cover) * D, appear);
    push(out, PieceSpiral, D, appear);
    const double swoosh = easeOut(span(f, 0.2, 0.5));
    push(out, PieceMotion, QTransform::fromTranslate(-r.s * 70 * (1 - swoosh), 0) * D, swoosh);
    if (cover >= 90 && cover < 180)
        push(out, PieceCoverBack, flip(cover) * D, 1 - span(cover, 100, 150));
    pushSparks(out, r, span(f, 0.52, 1.0), 14, 13, {2, 5, 8, 14});
}

// DOBRADURA — a estrela é montada com triângulos de papel; esperando, ela gira em 3D; no final, dois giros e estouro.
void dobradura(std::vector<SplashSprite>& out, const Rig& r, double t, double f)
{
    const double appear = span(t, 0.0, 0.12);
    const QTransform D = placed(r, t, 1.0);
    pushStrips(out, r, span(f, 0.42, 1.0), 16, 21);
    pushTableShadow(out, r, 0.7 + 0.3 * easeOutBack(span(t, 0.0, 0.5)), appear);
    push(out, PiecePages, D, appear);
    push(out, PieceSheet, D, appear);
    push(out, PieceCorner, D, appear);
    push(out, PieceSpiral, QTransform::fromTranslate(0, -r.W * 0.14 * (1 - easeOutBack(span(t, 0.28, 0.62)))) * D,
         span(t, 0.28, 0.36));
    push(out, PieceMotion, QTransform::fromTranslate(-r.s * 60 * (1 - easeOut(span(t, 0.75, 1.05))), 0) * D,
         span(t, 0.75, 0.9));
    // os triângulos de papel voam e montam a estrela (0,6 – 1,3 s)
    if (t < 1.36) {
        const auto targets = starTriangles(r.sym, r.L);
        const QRectF triHome = bareRect(PieceTriangleLight, r.l);
        const auto canon = canonicalTriangle(triHome);
        for (int i = 0; i < 10; ++i) {
            const double start = 0.6 + 0.035 * i;
            const double alpha = span(t, start, start + 0.06) * (1 - span(t, 1.24, 1.36));
            if (alpha <= 0)
                continue;
            const double p = easeOutBack(span(t, start, start + 0.34));
            const Tri& tri = targets[size_t(i)];
            const QPointF cen = (tri.a + tri.b + tri.c) / 3;
            QPointF dir = cen - r.starC;
            dir /= std::max(1.0, std::hypot(dir.x(), dir.y()));
            const double dist = r.W * (0.55 + 0.25 * rnd(i, 1));
            const QPointF off = dir * dist + QPointF(-dir.y(), dir.x()) * r.W * 0.2 * (rnd(i, 4) - 0.5);
            const double spin = (rnd(i, 2) > 0.5 ? 1 : -1) * (120 + 160 * rnd(i, 3));
            const QTransform slot = triangleMap(canon[0], canon[1], canon[2], tri.a, tri.c, tri.b);
            const QTransform fly = about(cen, spin * (1 - p), 0.5 + 0.5 * p, 0.5 + 0.5 * p, off.x() * (1 - p), off.y() * (1 - p));
            // o papel gira em 3D no ar (um giro e meio): de lado fica fino e, de costas, mostra o verso da outra cor
            const double turn = std::cos((1 - std::min(1.0, p)) * 3 * kPi * (rnd(i, 7) > 0.5 ? 1 : -1));
            const QPointF cc = (canon[0] + canon[1] + canon[2]) / 3;
            const bool light = (i % 2 == 0) == (turn >= 0);
            push(out, light ? PieceTriangleLight : PieceTriangleDark,
                 about(cc, 0, std::max(0.06, std::abs(turn)), 1) * slot * fly * D, alpha);
        }
    }
    // a estrela: esperando, gira em 3D a cada 2,2 s; no final dá dois giros no ar e aterrissa
    const double wait = std::max(0.0, t - kSplashIntro);
    const double calm = 1 - smooth(span(f, 0.0, 0.2));
    const double turnWait = 2 * kPi * smooth(span(std::fmod(wait, 2.2), 1.3, 2.0));
    const double air = span(f, 0.0, 0.46);
    const double angle = turnWait * calm + 4 * kPi * easeInOut(air);
    const double c = std::cos(angle);
    const double lift = std::sin(kPi * air);
    const double land = std::sin(kPi * span(f, 0.44, 0.62));
    const QTransform body = about(r.starC, 0, 1 + 0.08 * land, 1 - 0.1 * land, 0, -r.s * 40 * lift) * D;
    const QTransform turned = about(r.starC, 0, std::abs(c) < 0.04 ? std::copysign(0.04, c) : c, 1) * body;
    const double starIn = span(t, 1.18, 1.3);
    push(out, c >= 0 ? PieceStar : PieceStarBack, turned, starIn);
    const double face = easeOutBack(span(t, 1.28, 1.46));
    if (c > 0)
        push(out, f > 0.08 && f < 0.85 ? PieceFaceHappy : PieceFace, about(r.faceR.center(), 0, face, face) * turned,
             span(t, 1.28, 1.32));
    pushSparks(out, r, span(f, 0.44, 1.0), 14, 17, {1, 13, 4, 10}); // triângulos de papel
}
} // namespace

QString splashStyleName(int style)
{
    switch (std::clamp(style, 0, kSplashStyleCount - 1)) {
    case SplashFolheando:
        return say("Folheando");
    case SplashCapa:
        return say("Capa");
    case SplashDobradura:
        return say("Dobradura");
    default:
        return QCoreApplication::translate("SplashStyle", "Brilho");
    }
}

std::vector<SplashSprite> splashSprites(const SplashLayout& l, double t, double progress, double finale, int style)
{
    std::vector<SplashSprite> out;
    out.reserve(64);
    t = std::max(0.0, t);
    const double f = clamp01(finale);
    const Rig r = makeRig(l);
    switch (std::clamp(style, 0, kSplashStyleCount - 1)) {
    case SplashFolheando:
        folheando(out, r, t, f);
        break;
    case SplashCapa:
        capa(out, r, t, f);
        break;
    case SplashDobradura:
        dobradura(out, r, t, f);
        break;
    default:
        brilho(out, r, t, f);
        break;
    }
    pushNameAndStrip(out, r, t, progress);
    return out;
}

double splashStripOpacity(double t) { return smooth(span(t, 1.25, 1.55)); }

QString splashCaption(double progress)
{
    return progress < 0 ? say("Montando o ateliê…")
           : progress < 1 ? say("Preparando seus projetos… %1%").arg(int(std::floor(progress * 100)))
                          : say("Tudo pronto!");
}

void paintSplash(QPainter& painter, const QSizeF& size, double t, double progress, double finale, int style)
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
    for (const SplashSprite& sp : splashSprites(l, t, progress, finale, style)) {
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
