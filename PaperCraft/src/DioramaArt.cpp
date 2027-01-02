#include "DioramaArt.h"

#include <QHash>
#include <QMutex>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>

#include "Diorama.h"
#include "brand/SvgArt.h"
#include "materials/MaterialPainter.h"

namespace flippad::papercraft::diorama {

using namespace art;
using brand::ArtElement;
using brand::SvgArt;

namespace {

constexpr double kPi = 3.14159265358979323846;

// as cores dos papéis
const QColor kKraft(0xCF, 0xA6, 0x6E), kKraftLight(0xDD, 0xB9, 0x86), kKraftDark(0x9B, 0x70, 0x40), kHollow(0x5E, 0x40, 0x20);
const QColor kSkyBlue(0x5B, 0x9F, 0xDA), kCloud(0xFB, 0xF6, 0xEA), kHillFar(0x8D, 0xBF, 0x86), kHillNear(0x62, 0xA0, 0x72);
const QColor kInk(0x34, 0x2F, 0x31), kInkSide(0x62, 0x59, 0x54), kCream(0xFB, 0xF4, 0xE4), kCreamSide(0xCF, 0xBE, 0x9C);
const QColor kStar(0xFF, 0xCB, 0x3D), kStarSide(0xD0, 0x92, 0x22);
const QColor kShadowInk(0x32, 0x1B, 0x07);

MaterialSettings stock(const char* id, float texture, float grain, float fibers, float relief)
{
    MaterialSettings s;
    s.id = QStringLiteral("flippad.mat.%1@1").arg(QLatin1String(id));
    s.texture = texture;
    s.grain = grain;
    s.fibers = fibers;
    s.relief = relief;
    s.variation = 0;
    return s;
}
MaterialSettings kraftStock() { return stock("papelao", 0.62f, 0.55f, 0.60f, 0.55f); }
MaterialSettings cardStock() { return stock("cartolina", 0.50f, 0.55f, 0.45f, 0.60f); }
MaterialSettings sheetStock() { return stock("papel-fino", 0.55f, 0.60f, 0.42f, 0.55f); }

// O desenho de uma peça: a caixa (medidas dela), a pintura das cores e o papel de que é feita.
struct Recipe {
    QRectF rect;
    std::function<void(QPainter&)> paint;
    MaterialSettings stock;
    double rim = 0.5;   // a quina clara (alto e esquerda) e escura (baixo e direita)
    bool edge = false;  // é a lateral de outra peça: só a beirada se vê, clareada conforme a direção
};

SvgArt symbol() { return SvgArt::load(QStringLiteral(":/branding/logo-simbolo.svg")); }
SvgArt wordmark() { return SvgArt::load(QStringLiteral(":/branding/logo-nome.svg")); }

void paintElement(QPainter& p, const ArtElement& e, const QColor& fill, const QColor& stroke, double grow = 0)
{
    p.setBrush(e.hasFill() ? QBrush(fill) : QBrush(Qt::NoBrush));
    p.setPen(e.hasStroke() ? QPen(stroke, e.strokeWidth + grow, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)
                           : grow > 0 ? QPen(stroke, grow, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin) : QPen(Qt::NoPen));
    p.drawPath(e.path);
}

// O contorno cheio de um elemento, com a espessura do traço e mais `grow` para fora.
QPainterPath silhouette(const ArtElement& e, double grow)
{
    QPainterPathStroker s;
    s.setWidth((e.hasStroke() ? e.strokeWidth : 0.01) + 2 * grow);
    s.setCapStyle(Qt::RoundCap);
    s.setJoinStyle(Qt::RoundJoin);
    QPainterPath path = s.createStroke(e.path);
    if (e.hasFill())
        path = path.united(e.path);
    return path.simplified();
}

// Um retângulo cortado à mão: os lados ondulam um pouco.
QPainterPath handCut(const QRectF& r, double radius, double amplitude, int seed)
{
    QPainterPath base;
    base.addRoundedRect(r, radius, radius);
    const QPolygonF poly = base.toFillPolygon();
    QPolygonF out;
    double run = 0;
    for (int i = 0; i + 1 < poly.size(); ++i) {
        const QPointF a = poly[i], b = poly[i + 1];
        const double len = std::hypot(b.x() - a.x(), b.y() - a.y());
        const int steps = std::max(1, int(len / 14));
        const QPointF n = len > 1e-6 ? QPointF(-(b.y() - a.y()) / len, (b.x() - a.x()) / len) : QPointF();
        for (int k = 0; k < steps; ++k) {
            const double s = run + len * k / steps;
            out << a + (b - a) * (double(k) / steps) + n * amplitude * (0.65 * std::sin(s / 37.0 + seed) + 0.35 * std::sin(s / 13.7 + 2.1 * seed));
        }
        run += len;
    }
    QPainterPath path;
    path.addPolygon(out);
    path.closeSubpath();
    return path;
}

// A lateral cortada do papelão: capa, onda e capa.
void paintCut(QPainter& p, double length, double height, double period)
{
    p.fillRect(QRectF(0, 0, length, height), kHollow);
    const double liner = std::max(1.6, height * 0.17), inner = height - 2 * liner;
    QPainterPath wave;
    const double y0 = height / 2, a = inner / 2 - 0.4;
    wave.moveTo(-period, y0);
    for (double x = -period; x <= length + period; x += period / 16)
        wave.lineTo(x, y0 - a * std::sin(2 * kPi * x / period));
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(kKraftDark, std::max(2.2, height * 0.20)));
    p.drawPath(wave.translated(0, 0.9));
    p.setPen(QPen(kKraftLight, std::max(1.6, height * 0.15)));
    p.drawPath(wave);
    p.fillRect(QRectF(0, 0, length, liner), kKraftLight);
    p.fillRect(QRectF(0, height - liner, length, liner), kKraft);
    p.setPen(Qt::NoPen);
    p.fillRect(QRectF(0, liner, length, inner * 0.22), QColor(0x3A, 0x24, 0x0C, 70)); // a sombra embaixo da capa
}

QPainterPath archPath(double w, double h)
{
    const double r = w / 2; // meia-lua no alto
    QPainterPath path;
    path.moveTo(0, h);
    path.lineTo(0, r * 0.92);
    path.cubicTo(0, r * 0.38, r * 0.42, 0, r, 0);
    path.cubicTo(2 * r - r * 0.42, 0, 2 * r, r * 0.38, 2 * r, r * 0.92);
    path.lineTo(2 * r, h);
    path.closeSubpath();
    return path;
}

QPainterPath hillPath(double w, double h, int which)
{
    QPainterPath path;
    path.moveTo(0, h);
    if (which == 0) {
        path.lineTo(0, h * 0.62);
        path.cubicTo(w * 0.10, h * 0.12, w * 0.24, -h * 0.04, w * 0.36, h * 0.34);
        path.cubicTo(w * 0.44, h * 0.60, w * 0.54, h * 0.66, w * 0.62, h * 0.40);
        path.cubicTo(w * 0.72, h * 0.02, w * 0.90, h * 0.04, w, h * 0.55);
    } else {
        path.lineTo(0, h * 0.30);
        path.cubicTo(w * 0.12, -h * 0.02, w * 0.26, h * 0.06, w * 0.38, h * 0.46);
        path.cubicTo(w * 0.50, h * 0.82, w * 0.62, h * 0.72, w * 0.74, h * 0.34);
        path.cubicTo(w * 0.84, h * 0.04, w * 0.94, h * 0.06, w, h * 0.22);
    }
    path.lineTo(w, h);
    path.closeSubpath();
    return path;
}

QPainterPath cloudPath(double w, double h)
{
    QPainterPath path;
    path.addRoundedRect(QRectF(0, h * 0.52, w, h * 0.48), h * 0.24, h * 0.24);
    QPainterPath a, b, c;
    a.addEllipse(QRectF(w * 0.12, h * 0.22, h * 0.78, h * 0.78));
    b.addEllipse(QRectF(w * 0.34, 0, h * 0.98, h * 0.98));
    c.addEllipse(QRectF(w * 0.62, h * 0.28, h * 0.66, h * 0.66));
    return path.united(a).united(b).united(c).simplified();
}

// Os vértices da estrela oficial: pontas e vales, alternados, a partir da ponta de cima.
constexpr std::array<std::array<double, 2>, 10> kStarPoints = {{{245.1, 176.4}, {283.1, 229.7}, {346.7, 229.2}, {308.4, 276.3}, {327.7, 337.6},
                                                               {269.8, 316.3}, {222.9, 355.9}, {220.9, 291.2}, {169.0, 260.5}, {228.2, 240.1}}};
QPointF starPoint(int i) // sem o contorno de tinta, a estrela de papel ocupa também o lugar dele
{
    const QPointF c(kStarX, kStarY), p(kStarPoints[size_t(i % 10)][0], kStarPoints[size_t(i % 10)][1]);
    return c + (p - c) * 1.075;
}

QPainterPath starPath()
{
    QPolygonF poly;
    for (int i = 0; i < 10; ++i)
        poly << starPoint(i);
    QPainterPath path;
    path.addPolygon(poly);
    path.closeSubpath();
    return path;
}

// As letras do nome: os traços do desenho oficial que se cobrem na horizontal formam uma letra.
struct Letter {
    QVector<ArtElement> strokes;
    QRectF box;
};
const QVector<Letter>& letters()
{
    static const QVector<Letter> all = [] {
        QVector<Letter> out;
        const SvgArt art = wordmark();
        // quantos riscos tem cada letra de "FlipPad" no desenho oficial (o F encosta no l, e o a no d); se um dia ele mudar,
        // quem se encosta vira uma peça só
        constexpr std::array<int, 7> kStrokes = {3, 1, 2, 2, 2, 2, 2};
        const bool known = art.elements().size() == 14;
        int stroke = 0, letter = 0;
        for (const ArtElement& e : art.elements()) {
            const double half = e.strokeWidth / 2;
            const QRectF r = e.path.boundingRect().adjusted(-half, -half, half, half);
            bool same = !out.isEmpty() && r.left() < out.last().box.right() - 1;
            if (known) {
                same = stroke > 0;
                if (++stroke == kStrokes[size_t(letter)])
                    stroke = 0, ++letter;
            }
            if (same) {
                out.last().strokes.append(e);
                out.last().box |= r;
            } else {
                out.append({{e}, r});
            }
        }
        return out;
    }();
    return all;
}

const std::array<int, 5> kFaceParts = {25, 26, 29, 27, 28};

Recipe recipe(int image)
{
    Recipe r;
    r.stock = cardStock();
    const auto fill = [](const QPainterPath& path, const QColor& color) { return [path, color](QPainter& p) { p.fillPath(path, color); }; };
    const double slabD = kSlabD, boxW = kBoxW, boxD = kBoxD, boxH = kBoxH;
    switch (image) {
    // ---- a placa
    case ImgSlabTop:
        r.rect = QRectF(0, 0, kSlabW, slabD);
        r.stock = kraftStock();
        r.paint = fill(handCut(r.rect.adjusted(1.5, 1.5, -1.5, -1.5), 7, 1.3, 3), kKraft);
        break;
    case ImgSlabFront:
        r.rect = QRectF(0, 0, 980, 20);
        r.stock = kraftStock();
        r.paint = [](QPainter& p) { paintCut(p, 980, 20, 24); };
        r.rim = 0;
        break;
    case ImgSlabSide:
        r.rect = QRectF(0, 0, slabD, 20);
        r.stock = kraftStock();
        r.paint = [](QPainter& p) { // de lado, as ondas aparecem como riscos compridos
            p.fillRect(QRectF(0, 0, kSlabD, 20), kKraft);
            p.fillRect(QRectF(0, 0, kSlabD, 3.4), kKraftLight);
            p.fillRect(QRectF(0, 3.4, kSlabD, 3.0), QColor(0x5E, 0x40, 0x20, 150));
            p.fillRect(QRectF(0, 10.5, kSlabD, 2.0), QColor(0x5E, 0x40, 0x20, 90));
        };
        r.rim = 0;
        break;
    // ---- a caixa
    case ImgBoxTop:
        r.rect = QRectF(0, 0, boxW, boxD);
        r.stock = kraftStock();
        r.paint = [boxW, boxD](QPainter& p) { p.fillRect(QRectF(0, 0, boxW, boxD), kKraftLight); };
        break;
    case ImgBoxFront:
        r.rect = QRectF(0, 0, boxW, boxH);
        r.stock = kraftStock();
        r.paint = [boxW, boxH](QPainter& p) {
            p.fillRect(QRectF(0, 0, boxW, boxH), kKraftLight);
            p.setPen(QPen(QColor(0x9B, 0x70, 0x40, 120), 1.6, Qt::DashLine)); // o vinco e a margem riscada a lápis
            p.drawRoundedRect(QRectF(16, 15, boxW - 32, boxH - 30), 10, 10);
        };
        break;
    case ImgBoxSide:
        r.rect = QRectF(0, 0, boxD, boxH);
        r.stock = kraftStock();
        r.paint = [boxD, boxH](QPainter& p) { p.fillRect(QRectF(0, 0, boxD, boxH), kKraftLight); };
        break;
    case ImgBoxBack:
        r.rect = QRectF(0, 0, boxW, boxH);
        r.stock = kraftStock();
        r.paint = [boxW, boxH](QPainter& p) { p.fillRect(QRectF(0, 0, boxW, boxH), kKraftLight); };
        break;
    case ImgBoxInside:
        r.rect = QRectF(0, 0, boxW, boxH);
        r.stock = kraftStock();
        r.paint = [boxW, boxH](QPainter& p) { p.fillRect(QRectF(0, 0, boxW, boxH), kKraft); };
        break;
    case ImgCutWide:
        r.rect = QRectF(0, 0, boxW, 11);
        r.paint = [boxW](QPainter& p) { paintCut(p, boxW, 11, 15); };
        r.rim = 0;
        break;
    case ImgCutSide:
        r.rect = QRectF(0, 0, boxD, 11);
        r.paint = [boxD](QPainter& p) { paintCut(p, boxD, 11, 15); };
        r.rim = 0;
        break;
    case ImgContactWide: { // a sombra rente à caixa, na placa
        r.rect = QRectF(0, 0, boxW + 24, 34);
        r.paint = [boxW](QPainter& p) {
            for (int i = 0; i < 12; ++i) {
                QColor c = kShadowInk;
                c.setAlphaF(0.09f);
                p.setPen(Qt::NoPen);
                p.setBrush(c);
                p.drawRoundedRect(QRectF(10 - i * 0.8, 0, boxW + 4 + i * 1.6, 11 + i * 1.9), 6, 6);
            }
        };
        r.stock = {};
        r.rim = 0;
        break;
    }
    // ---- o cenário
    case ImgSky: case ImgSkyEdge: case ImgSkyBack: {
        r.rect = QRectF(0, 0, kSkyW, kSkyH);
        const QPainterPath path = archPath(kSkyW, kSkyH);
        r.edge = image == ImgSkyEdge;
        if (image == ImgSkyBack)
            r.stock = kraftStock();
        r.paint = image == ImgSky ? std::function<void(QPainter&)>([path](QPainter& p) {
            p.fillPath(path, kSkyBlue);
            p.setClipPath(path); // faixas de cartolina mais clara perto do horizonte
            p.fillRect(QRectF(0, 300, kSkyW, 152), QColor(0x86, 0xBE, 0xE8));
            p.fillRect(QRectF(0, 372, kSkyW, 80), QColor(0xB4, 0xD9, 0xF0));
        }) : fill(path, image == ImgSkyBack ? kKraft : QColor(0x3E, 0x74, 0xA6));
        break;
    }
    case ImgOffcutLeft: case ImgOffcutRight: case ImgOffcutLeftBack: case ImgOffcutRightBack: { // o que sobra da folha
        const bool left = image == ImgOffcutLeft || image == ImgOffcutLeftBack, back = image == ImgOffcutLeftBack || image == ImgOffcutRightBack;
        r.rect = left ? QRectF(-2, -2, kSkyW / 2, 308) : QRectF(kSkyW / 2 + 2, -2, kSkyW / 2, 308);
        QPainterPath corner;
        corner.addRect(left ? QRectF(0, 0, kSkyW / 2 - 14, 292) : QRectF(kSkyW / 2 + 14, 0, kSkyW / 2 - 14, 292));
        if (back)
            r.stock = kraftStock();
        r.paint = fill(corner.subtracted(archPath(kSkyW, kSkyH)), back ? kKraft : kSkyBlue);
        break;
    }
    case ImgHillFar: case ImgHillFarEdge:
        r.rect = QRectF(0, 0, 742, 216);
        r.edge = image == ImgHillFarEdge;
        r.paint = fill(hillPath(742, 216, 0), r.edge ? kHillFar.darker(142) : kHillFar);
        break;
    case ImgHillNear: case ImgHillNearEdge:
        r.rect = QRectF(0, 0, 700, 132);
        r.edge = image == ImgHillNearEdge;
        r.paint = fill(hillPath(700, 132, 1), r.edge ? kHillNear.darker(142) : kHillNear);
        break;
    case ImgHillBack: // as costas dos morros (só aparecem enquanto eles se levantam)
        r.rect = QRectF(0, 0, 720, 170);
        r.stock = kraftStock();
        r.paint = fill(hillPath(720, 170, 1), kKraft);
        break;
    case ImgCloudA: case ImgCloudAEdge:
        r.rect = QRectF(0, 0, 176, 84);
        r.edge = image == ImgCloudAEdge;
        r.paint = fill(cloudPath(176, 84), r.edge ? kCreamSide : kCloud);
        break;
    case ImgCloudB: case ImgCloudBEdge:
        r.rect = QRectF(0, 0, 132, 62);
        r.edge = image == ImgCloudBEdge;
        r.paint = fill(cloudPath(132, 62), r.edge ? kCreamSide : kCloud);
        break;
    // ---- o caderno
    case ImgCover: case ImgCoverEdge: {
        r.rect = QRectF(98, 92, 332, 354);
        r.edge = image == ImgCoverEdge;
        r.paint = [edge = r.edge](QPainter& p) {
            const SvgArt art = symbol();
            QPainterPath path;
            for (const int i : {0, 1, 2})
                path = path.united(silhouette(art.elements()[i], 5));
            p.fillPath(path, edge ? kInkSide : kInk);
        };
        break;
    }
    case ImgPageBack: case ImgPageMiddle: {
        const int i = image == ImgPageBack ? 0 : 1;
        r.rect = QRectF(118, 104, 306, 342);
        r.stock = sheetStock();
        r.paint = [i](QPainter& p) {
            const SvgArt art = symbol();
            paintElement(p, art.elements()[i], i ? QColor(0xF3, 0xE6, 0xCB) : QColor(0xE6, 0xD2, 0xAA), kInk);
        };
        break;
    }
    case ImgPageFront:
        r.rect = QRectF(104, 92, 302, 338);
        r.stock = sheetStock();
        r.paint = [](QPainter& p) {
            const SvgArt art = symbol();
            const QVector<ArtElement>& e = art.elements();
            paintElement(p, e[2], kCream, kInk);
            for (int i = 3; i <= 7; ++i)
                paintElement(p, e[i], Qt::transparent, QColor(0xA9, 0xCF, 0xEE));
            paintElement(p, e[8], Qt::transparent, QColor(0xEE, 0x94, 0x88));
            p.save(); // a orelha dobrada, com a sombra dela na folha
            p.translate(-3.5, -3.5);
            paintElement(p, e[9], QColor(0x8A, 0x6E, 0x48, 70), QColor(0x5A, 0x40, 0x20, 60), 3);
            p.restore();
            paintElement(p, e[9], QColor(0xF0, 0xDE, 0xBC), kInk);
            for (int i = 10; i <= 18; i += 2) // os furos
                paintElement(p, e[i], Qt::transparent, kInk);
        };
        break;
    case ImgPageEdge:
        r.rect = QRectF(104, 92, 302, 338);
        r.edge = true;
        r.paint = [](QPainter& p) { p.fillPath(silhouette(symbol().elements()[2], 0), kInkSide); };
        break;
    case ImgStarEdge: case ImgStarBack: {
        const QRectF b = starPath().boundingRect();
        r.rect = b.adjusted(-3, -3, 3, 3);
        r.edge = image == ImgStarEdge;
        r.paint = fill(starPath(), r.edge ? kStarSide : kStar);
        break;
    }
    case ImgHappy0: case ImgHappy1: { // "^": os olhos fechados de alegria, no lugar dos olhos
        const QRectF eye = symbol().elements()[image == ImgHappy0 ? 25 : 26].path.boundingRect();
        r.rect = eye.adjusted(-8, -6, 8, 6);
        r.paint = [eye](QPainter& p) {
            QPainterPath path(QPointF(eye.left() - 2.5, eye.center().y() + 4.5));
            path.quadTo(QPointF(eye.center().x(), eye.top() - 6), QPointF(eye.right() + 2.5, eye.center().y() + 4.5));
            p.setPen(QPen(kInk, 5.4, Qt::SolidLine, Qt::RoundCap));
            p.drawPath(path);
        };
        break;
    }
    // ---- a régua do progresso
    case ImgRule: case ImgRuleEdge: {
        r.rect = QRectF(0, 0, kRuleW, kRuleH);
        r.edge = image == ImgRuleEdge;
        const QPainterPath path = handCut(r.rect.adjusted(1, 1, -1, -1), 13, 0.6, 5);
        r.paint = r.edge ? fill(path, kInkSide) : std::function<void(QPainter&)>([path](QPainter& p) {
            p.fillPath(path, kInk);
            const QRectF in = QRectF(0, 0, kRuleW, kRuleH).adjusted(kRuleInset, kRuleInset, -kRuleInset, -kRuleInset);
            QPainterPath well;
            well.addRoundedRect(in, 8, 8);
            p.fillPath(well, QColor(0xE9, 0xDC, 0xC0));
            p.setClipPath(well); // o fundo é rebaixado: a beirada de cima e a da esquerda fazem sombra nele
            for (int i = 0; i < 6; ++i)
                p.fillRect(QRectF(in.left(), in.top(), in.width(), 2.0 + i * 1.5), QColor(0x50, 0x36, 0x16, 26));
            for (int i = 0; i < 4; ++i)
                p.fillRect(QRectF(in.left(), in.top(), 2.0 + i * 1.4, in.height()), QColor(0x50, 0x36, 0x16, 24));
        });
        break;
    }
    case ImgRuleTape: { // a fita que avança
        r.rect = QRectF(0, 0, kRuleW, kRuleH);
        r.paint = [](QPainter& p) {
            QPainterPath path;
            path.addRoundedRect(QRectF(0, 0, kRuleW, kRuleH).adjusted(kRuleInset + 1.5, kRuleInset + 1.5, -kRuleInset - 1.5, -kRuleInset - 1.5), 7, 7);
            p.fillPath(path, kStar);
        };
        break;
    }
    case ImgRuleDot:
        r.rect = QRectF(0, 0, 18, 18);
        r.paint = [](QPainter& p) {
            p.setPen(Qt::NoPen);
            p.setBrush(kStar);
            p.drawEllipse(QRectF(1, 1, 16, 16));
        };
        break;
    case ImgGlow: // clara no meio, escura nos cantos (medidas da tela: de 0 a 1)
        r.rect = QRectF(0, 0, 1, 1);
        r.stock = {};
        r.rim = 0;
        r.paint = [](QPainter& p) {
            QRadialGradient warm(QPointF(0.47, 0.44), 0.62);
            warm.setColorAt(0.0, QColor(0xFF, 0xF2, 0xCE, 70));
            warm.setColorAt(0.45, QColor(0xFF, 0xEE, 0xC4, 34));
            warm.setColorAt(1.0, QColor(0xFF, 0xEE, 0xC4, 0));
            p.fillRect(QRectF(0, 0, 1, 1), warm);
            QRadialGradient dim(QPointF(0.47, 0.45), 0.78);
            dim.setColorAt(0.0, QColor(0x5A, 0x2C, 0x06, 0));
            dim.setColorAt(0.55, QColor(0x5A, 0x2C, 0x06, 0));
            dim.setColorAt(1.0, QColor(0x5A, 0x2C, 0x06, 84));
            p.fillRect(QRectF(0, 0, 1, 1), dim);
        };
        break;
    default:
        break;
    }
    if (image >= ImgRing0 && image <= ImgRing4) {
        const int e = 11 + 2 * (image - ImgRing0);
        r.rect = symbol().elements()[e].path.boundingRect().adjusted(-8, -8, 8, 8);
        r.paint = [e](QPainter& p) { paintElement(p, symbol().elements()[e], Qt::transparent, kInk); };
        r.rim = 1.0;
    } else if (image >= ImgMark0 && image <= ImgMark2) {
        const int e = 20 + image - ImgMark0;
        r.rect = symbol().elements()[e].path.boundingRect().adjusted(-9, -9, 9, 9);
        r.paint = [e](QPainter& p) { paintElement(p, symbol().elements()[e], Qt::transparent, kInk); };
        r.rim = 0.9;
    } else if (image >= ImgFacet0 && image <= ImgFacet9) {
        const Facet& f = starFacets()[size_t(image - ImgFacet0)];
        r.rect = QRectF(-3, -3, f.length + 6, f.height + 6);
        QPolygonF tri; // com 0,8 de sobra em volta, para não abrir fresta entre dois
        tri << QPointF(0, 0) << QPointF(f.length, 0) << QPointF(f.foot, f.height);
        r.paint = [tri](QPainter& p) {
            p.setPen(QPen(kStar, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(kStar);
            p.drawPolygon(tri);
        };
        r.rim = 0.0;
    } else if (image >= ImgFace0 && image <= ImgFace4) {
        const int e = kFaceParts[size_t(image - ImgFace0)];
        r.rect = symbol().elements()[e].path.boundingRect().adjusted(-6, -6, 6, 6);
        r.paint = [e](QPainter& p) { paintElement(p, symbol().elements()[e], e >= 27 && e <= 28 ? QColor(0xF4, 0x92, 0x86) : kInk, kInk); };
    } else if (image >= ImgLetter0 && image <= ImgLetterEdge6) {
        const bool edge = image >= ImgLetterEdge0;
        const int k = image - (edge ? ImgLetterEdge0 : ImgLetter0);
        const Letter letter = letters().value(k);
        constexpr double kPaper = 6.5; // a cartolina clara em volta da letra
        r.rect = letter.box.adjusted(-kPaper - 3, -kPaper - 3, kPaper + 3, kPaper + 3);
        r.edge = edge;
        r.paint = [letter, edge](QPainter& p) {
            for (const ArtElement& e : letter.strokes)
                paintElement(p, e, Qt::transparent, edge ? kCreamSide : kCream, 2 * kPaper);
            if (edge)
                return;
            p.save(); // a letra é outra camada, colada por cima: faz uma sombra curta na clara
            p.translate(1.5, 2.0);
            for (const ArtElement& e : letter.strokes)
                paintElement(p, e, Qt::transparent, QColor(0x6B, 0x55, 0x36, 120), 1.0);
            p.restore();
            for (const ArtElement& e : letter.strokes)
                paintElement(p, e, Qt::transparent, kInk);
        };
    } else if (image >= ImgStrip0 && image <= ImgStrip3) { // tiras do estouro: mais largas na ponta de fora
        static const std::array<QColor, 4> colors = {QColor(0xFF, 0xCF, 0x4B), QColor(0xF2, 0x8A, 0x3C), kCream, QColor(0x5B, 0x9F, 0xDA)};
        r.rect = QRectF(0, 0, 84, 26);
        QPolygonF strip;
        strip << QPointF(2, 10) << QPointF(80, 2) << QPointF(83, 23) << QPointF(3, 16);
        QPainterPath path;
        path.addPolygon(strip);
        path.closeSubpath();
        r.paint = fill(path, colors[size_t(image - ImgStrip0)]);
    } else if (image >= ImgScrap0 && image <= ImgScrap2) {
        r.rect = QRectF(0, 0, 40, 40);
        QPainterPath path;
        QColor color = kStar;
        if (image == ImgScrap0) { // estrelinha
            QPolygonF s;
            for (int i = 0; i < 10; ++i) {
                const double a = -kPi / 2 + i * kPi / 5, d = i % 2 ? 8.5 : 18.5;
                s << QPointF(20 + std::cos(a) * d, 20 + std::sin(a) * d);
            }
            path.addPolygon(s);
            path.closeSubpath();
        } else if (image == ImgScrap1) {
            path.addEllipse(QRectF(9, 9, 22, 22));
            color = QColor(0xF4, 0x92, 0x86);
        } else {
            QPolygonF s;
            s << QPointF(5, 33) << QPointF(20, 5) << QPointF(36, 31);
            path.addPolygon(s);
            path.closeSubpath();
            color = QColor(0x7F, 0xC0, 0x8C);
        }
        r.paint = fill(path, color);
    }
    return r;
}

// O acabamento: o papel do material por cima das cores e a quina iluminada em volta.
void finish(QImage& img, const Recipe& r, double density, int seed)
{
    const int w = img.width(), h = img.height();
    const bool papered = r.stock.active() && !r.edge;
    MaterialSettings s = r.stock;
    s.seed = quint32(seed) * 7919u + 17u;
    const materials::Surface surface(papered ? s : MaterialSettings{}, Qt::white);
    std::vector<uchar> alpha(size_t(w) * h);
    for (int y = 0; y < h; ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < w; ++x)
            alpha[size_t(y) * w + x] = uchar(qAlpha(row[x]));
    }
    const auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? 0 : int(alpha[size_t(y) * w + x]); };
    const int reach = std::max(1, int(std::lround(density * (r.edge ? 2.2 : 1.3))));
    const double tile = 1.05 / density; // o grão tem o mesmo tamanho em qualquer tela
    for (int y = 0; y < h; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const int a = qAlpha(row[x]);
            if (a == 0)
                continue;
            const float k = 255.f / float(a);
            materials::Shade c{qRed(row[x]) * k, qGreen(row[x]) * k, qBlue(row[x]) * k};
            if (surface.isValid()) {
                // média de quatro pontos do papel: o grão mais fino que o ponto da tela não pode cintilar com a câmera
                materials::Shade sum;
                for (const auto& [ox, oy] : {std::pair{0.25, 0.25}, {0.75, 0.25}, {0.25, 0.75}, {0.75, 0.75}}) {
                    const materials::Shade q = surface.tint(c, (x + ox) * tile, (y + oy) * tile);
                    sum.r += q.r, sum.g += q.g, sum.b += q.b;
                }
                c = {sum.r / 4, sum.g / 4, sum.b / 4};
            }
            if (r.rim > 0) {
                // quanto a peça "acaba" para cada lado: positivo do lado de onde vem a luz
                const float lit = float(at(x + reach, y + reach) - at(x - reach, y - reach)) / 255.f;
                const float side = float(at(x, y + reach) - at(x, y - reach)) / 255.f;
                const float v = r.edge ? 0.45f * lit + 0.30f * side : float(r.rim) * (0.26f * lit + 0.14f * side);
                c = materials::Surface::lit(c, v);
            }
            const float m = float(a) / 255.f;
            row[x] = qRgba(std::min(a, int(c.r * m + 0.5f)), std::min(a, int(c.g * m + 0.5f)), std::min(a, int(c.b * m + 0.5f)), a);
        }
    }
}

// Desfoque de caixa em três passadas (quase um gaussiano), só no alfa.
void blur(std::vector<float>& a, int w, int h, int radius)
{
    if (radius < 1)
        return;
    std::vector<float> line(size_t(std::max(w, h)));
    const float share = 1.f / float(2 * radius + 1);
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < h; ++y) {
            float* row = &a[size_t(y) * w];
            float sum = 0;
            for (int x = -radius; x <= radius; ++x)
                sum += x >= 0 && x < w ? row[x] : 0.f;
            for (int x = 0; x < w; ++x) {
                line[size_t(x)] = sum * share;
                sum += (x + radius + 1 < w ? row[x + radius + 1] : 0.f) - (x - radius >= 0 ? row[x - radius] : 0.f);
            }
            std::copy(line.begin(), line.begin() + w, row);
        }
        for (int x = 0; x < w; ++x) {
            float sum = 0;
            for (int y = -radius; y <= radius; ++y)
                sum += y >= 0 && y < h ? a[size_t(y) * w + x] : 0.f;
            for (int y = 0; y < h; ++y) {
                line[size_t(y)] = sum * share;
                sum += (y + radius + 1 < h ? a[size_t(y + radius + 1) * w + x] : 0.f) - (y - radius >= 0 ? a[size_t(y - radius) * w + x] : 0.f);
            }
            for (int y = 0; y < h; ++y)
                a[size_t(y) * w + x] = line[size_t(y)];
        }
    }
}

constexpr std::array<double, 4> kBlurUnits = {3.0, 10.0, 30.0, 22.0}; // por nível; o último é o da sombra de pé, no alto
double shadowMargin(int level) { return kBlurUnits[size_t(level)] * 2.6 + 2; }

QImage paintPiece(int image, double density)
{
    const Recipe r = recipe(image);
    if (!r.paint)
        return {};
    const QSize size(std::max(1, int(std::ceil(r.rect.width() * density))), std::max(1, int(std::ceil(r.rect.height() * density))));
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.scale(size.width() / r.rect.width(), size.height() / r.rect.height());
        p.translate(-r.rect.topLeft());
        r.paint(p);
    }
    finish(img, r, density, image);
    return img;
}

QImage paintShade(int image, double density)
{
    QImage img = paintPiece(image, density);
    for (int y = 0; y < img.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const int a = qAlpha(row[x]);
            row[x] = qRgba(0x24 * a / 255, 0x14 * a / 255, 0x08 * a / 255, a); // a sombra própria é quente, não cinza
        }
    }
    return img;
}

QImage paintShadow(int image, int level, double density)
{
    const Recipe r = recipe(image);
    if (!r.paint)
        return {};
    // a sombra é macia: não precisa da densidade da peça
    density = std::min(density, level == 0 || level == kStandingShadow ? 0.55 : level == 1 ? 0.34 : 0.16);
    const double m = shadowMargin(level);
    const QRectF rect = r.rect.adjusted(-m, -m, m, m);
    const QSize size(std::max(4, int(std::ceil(rect.width() * density))), std::max(4, int(std::ceil(rect.height() * density))));
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.scale(size.width() / rect.width(), size.height() / rect.height());
        p.translate(-rect.topLeft());
        r.paint(p);
    }
    const int w = size.width(), h = size.height();
    std::vector<float> a(size_t(w) * h);
    for (int y = 0; y < h; ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < w; ++x)
            a[size_t(y) * w + x] = float(qAlpha(row[x])) / 255.f;
    }
    if (level == kStandingShadow) { // nítida no pé, larga no alto: mistura três desfoques conforme a altura
        std::vector<float> soft = a, wide = a;
        blur(a, w, h, std::max(1, int(std::lround(2.2 * density / 1.7))));
        blur(soft, w, h, std::max(1, int(std::lround(9 * density / 1.7))));
        blur(wide, w, h, std::max(1, int(std::lround(kBlurUnits[3] * density / 1.7))));
        const double y0 = m * density, y1 = h - m * density;
        for (int y = 0; y < h; ++y) {
            const float up = float(std::clamp((y1 - y) / std::max(1.0, y1 - y0), 0.0, 1.0));
            const float first = std::min(1.f, up / 0.35f), second = std::clamp((up - 0.35f) / 0.65f, 0.f, 1.f);
            for (int x = 0; x < w; ++x) {
                const size_t i = size_t(y) * w + x;
                const float near = a[i] + (soft[i] - a[i]) * first;
                a[i] = (near + (wide[i] - near) * second) * (1.f - 0.45f * up);
            }
        }
    } else {
        blur(a, w, h, std::max(1, int(std::lround(kBlurUnits[size_t(level)] * density / 1.7))));
    }
    for (int y = 0; y < h; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const float v = std::clamp(a[size_t(y) * w + x], 0.f, 1.f);
            const int q = int(v * 255.f + 0.5f);
            row[x] = qRgba(kShadowInk.red() * q / 255, kShadowInk.green() * q / 255, kShadowInk.blue() * q / 255, q);
        }
    }
    return img;
}

struct Pantry { // as imagens já pintadas (o desenho por software e as ferramentas)
    QMutex mutex;
    QHash<int, Skin> skins;
    double density = 0;
};
Pantry& pantry()
{
    static Pantry p;
    return p;
}

} // namespace

namespace art {

const std::array<Facet, 10>& starFacets()
{
    static const std::array<Facet, 10> facets = [] {
        std::array<Facet, 10> out;
        const QPointF c(kStarX, kStarY);
        for (int i = 0; i < 10; ++i) {
            const int tip = (i / 2) * 2, valley = i % 2 ? (tip + 9) % 10 : tip + 1;
            Facet f;
            f.center = c;
            f.tip = starPoint(tip);
            f.valley = starPoint(valley);
            const auto raised = [&](QPointF p, double up) { return Vec3{p.x(), p.y(), up / kBookScale}; };
            const Vec3 a = raised(f.center, kStarTop), b = raised(f.tip, kStarTip) - a, v = raised(f.valley, kStarValley) - a;
            const Vec3 u = unit(b);
            f.length = std::sqrt(dot(b, b));
            f.foot = dot(v, u);
            const Vec3 side = v - u * f.foot;
            f.height = std::sqrt(dot(side, side));
            out[size_t(i)] = f;
        }
        return out;
    }();
    return facets;
}

int letterCount() { return int(std::min<qsizetype>(7, letters().size())); }

QRectF letterBox(int k) { return letters()[k].box; }

QPointF letterPosition(int)
{
    // a linha de base (134,7 no desenho) fica a 124 do alto da frente; as hastes altas passam da borda da caixa
    constexpr double middle = 231.2;
    return {406 - middle * kLetterScale, 124 - 134.7 * kLetterScale};
}

} // namespace art

int imageCount() { return 2 * kPieces + 4 * kPieces; }

QRectF imageRect(int image)
{
    static const std::vector<QRectF> rects = [] {
        std::vector<QRectF> out;
        for (int i = 0; i < kPieces; ++i)
            out.push_back(recipe(i).rect);
        return out;
    }();
    if (image < 0 || image >= imageCount())
        return {};
    if (image < kPieces)
        return rects[size_t(image)];
    if (image < 2 * kPieces)
        return rects[size_t(image - kPieces)];
    const int k = (image - 2 * kPieces) / 4, level = (image - 2 * kPieces) % 4;
    const double m = shadowMargin(level);
    return rects[size_t(k)].adjusted(-m, -m, m, m);
}

QImage renderImage(int image, double density)
{
    if (image < 0 || image >= imageCount())
        return {};
    if (image == ImgGlow)
        density = 160; // mede 1 x 1
    if (image < kPieces)
        return paintPiece(image, density);
    if (image < 2 * kPieces)
        return paintShade(image - kPieces, std::min(density, 0.8));
    return paintShadow((image - 2 * kPieces) / 4, (image - 2 * kPieces) % 4, density);
}

double densityFor(const Layout& layout, double devicePixelRatio)
{
    // passos de 0,05: arrastar a borda da janela não pinta tudo de novo a cada ponto
    const double d = layout.scale * std::max(1.0, devicePixelRatio) * 1.12;
    return std::clamp(std::ceil(d * 20) / 20, 0.2, 2.4);
}

Skin skinFor(int image, double density)
{
    const QImage bare = renderImage(image, density);
    if (bare.isNull())
        return {};
    const QRectF r = imageRect(image);
    if (image == ImgGlow)
        return {bare, r};
    constexpr int kMargin = 2; // px
    Skin skin;
    skin.image = QImage(bare.width() + 2 * kMargin, bare.height() + 2 * kMargin, QImage::Format_ARGB32_Premultiplied);
    skin.image.fill(Qt::transparent);
    for (int y = 0; y < bare.height(); ++y)
        std::memcpy(skin.image.scanLine(y + kMargin) + kMargin * 4, bare.constScanLine(y), size_t(bare.width()) * 4);
    const double mx = kMargin * r.width() / bare.width(), my = kMargin * r.height() / bare.height();
    skin.rect = r.adjusted(-mx, -my, mx, my);
    return skin;
}

void clearImages()
{
    Pantry& p = pantry();
    QMutexLocker lock(&p.mutex);
    p.skins.clear();
}

void paint(QPainter& painter, const std::vector<Element>& elements, const std::function<Skin(int)>& skins)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const QTransform base = painter.transform();
    for (const Element& e : elements) {
        const Skin skin = skins(e.image);
        if (skin.image.isNull())
            continue;
        painter.setTransform(e.map * base);
        painter.setOpacity(std::min(1.0, e.opacity));
        if (e.clip.isEmpty()) {
            painter.drawImage(skin.rect, skin.image);
        } else {
            QPainterPath path;
            path.addPolygon(e.clip);
            path.closeSubpath();
            painter.save();
            painter.setClipPath(path);
            painter.drawImage(skin.rect, skin.image);
            painter.restore();
        }
    }
    painter.restore();
}

void paint(QPainter& painter, const Layout& layout, double t, double progress, double finale, double devicePixelRatio, const Landing& landing)
{
    const double density = densityFor(layout, devicePixelRatio);
    Pantry& store = pantry();
    {
        QMutexLocker lock(&store.mutex);
        if (!qFuzzyCompare(store.density, density)) {
            store.skins.clear();
            store.density = density;
        }
    }
    paint(painter, frame(layout, t, progress, finale, landing), [&store, density](int image) {
        {
            QMutexLocker lock(&store.mutex);
            const auto it = store.skins.constFind(image);
            if (it != store.skins.constEnd())
                return *it;
        }
        const Skin skin = skinFor(image, density);
        QMutexLocker lock(&store.mutex);
        store.skins.insert(image, skin);
        return skin;
    });
}

} // namespace flippad::papercraft::diorama
