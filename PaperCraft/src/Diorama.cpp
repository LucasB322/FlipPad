#include "Diorama.h"

#include <algorithm>
#include <cmath>

#include "DioramaArt.h"

namespace flippad::papercraft::diorama {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRad = kPi / 180.0;

double clamp01(double x) { return std::clamp(x, 0.0, 1.0); }
double span(double t, double a, double b) { return clamp01((t - a) / (b - a)); }
double smooth(double x) { x = clamp01(x); return x * x * (3 - 2 * x); }
double easeOut(double x) { x = 1 - clamp01(x); return 1 - x * x * x; }
double lerp(double a, double b, double t) { return a + (b - a) * t; }
Vec3 lerp(Vec3 a, Vec3 b, double t) { return a + (b - a) * t; }

// Chegar e assentar: passa um pouco do lugar e volta (papel pousando), sem quique repetido.
double settle(double x, double over = 0.10)
{
    x = clamp01(x);
    if (x < 0.72)
        return (1 + over) * easeOut(x / 0.72) ;
    return 1 + over * (1 - smooth((x - 0.72) / 0.28));
}

double rnd(int i, int salt) // 0..1, sempre o mesmo
{
    quint32 h = quint32(i) * 0x9e3779b1u ^ (quint32(salt) + 0x7f4a7c15u) * 0x85ebca6bu;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return h / 4294967296.0;
}

// A pose é trocada kPoseRate vezes por segundo, como num stop motion: entre uma e outra, a peça fica parada.
double posed(double t) { return std::floor(t * kPoseRate + 1e-6) / kPoseRate; }

} // namespace

// ------------------------------------------------------------------------------------------------- espaço
double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 unit(Vec3 a)
{
    const double l = std::sqrt(dot(a, a));
    return l > 1e-12 ? a * (1.0 / l) : Vec3{0, 1, 0};
}
Vec3 turned(Vec3 v, Vec3 axis, double degrees)
{
    const Vec3 k = unit(axis);
    const double c = std::cos(degrees * kRad), s = std::sin(degrees * kRad);
    return v * c + cross(k, v) * s + k * (dot(k, v) * (1 - c));
}

Plane Plane::turned(Vec3 pivot, Vec3 axis, double degrees) const
{
    return {pivot + diorama::turned(origin - pivot, axis, degrees), diorama::turned(right, axis, degrees), diorama::turned(down, axis, degrees)};
}
Plane Plane::scaled(double k, double u, double v) const
{
    const Vec3 c = at(u, v);
    return {c + (origin - c) * k, right * k, down * k};
}

Camera Camera::orbit(Vec3 target, double distance, double yaw, double pitch, double focal, QPointF center)
{
    Camera c;
    const double cy = std::cos(yaw * kRad), sy = std::sin(yaw * kRad), cp = std::cos(pitch * kRad), sp = std::sin(pitch * kRad);
    const Vec3 back{sy * cp, sp, cy * cp}; // do alvo para a câmera
    c.eye = target + back * distance;
    c.forward = back * -1.0;
    c.right = {cy, 0, -sy};
    c.up = cross(c.right, c.forward);
    c.focal = focal;
    c.center = center;
    return c;
}

QPointF Camera::project(Vec3 p) const
{
    const Vec3 d = p - eye;
    const double w = std::max(1e-3, dot(d, forward));
    return center + QPointF(dot(d, right), -dot(d, up)) * (focal / w);
}

QTransform Camera::map(const Plane& p) const
{
    const Vec3 o = p.origin - eye;
    const double aw = dot(o, forward), bw = dot(p.right, forward), cw = dot(p.down, forward);
    const double ax = dot(o, right), bx = dot(p.right, right), cx = dot(p.down, right);
    const double ay = -dot(o, up), by = -dot(p.right, up), cy = -dot(p.down, up);
    // tela = centro + focal * (x, y) / w, com x, y e w lineares em (u, v): uma homografia
    const double k = 1.0 / std::max(1e-6, std::abs(aw)); // deixa a origem com w = 1 (números bem comportados)
    return QTransform((focal * bx + center.x() * bw) * k, (focal * by + center.y() * bw) * k, bw * k,
                      (focal * cx + center.x() * cw) * k, (focal * cy + center.y() * cw) * k, cw * k,
                      (focal * ax + center.x() * aw) * k, (focal * ay + center.y() * aw) * k, aw * k);
}

Vec3 lightDirection()
{
    static const Vec3 d = unit({0.44, -0.74, -0.51}); // do alto, à esquerda e um pouco à frente
    return d;
}

double brightness(Vec3 n)
{
    const double k = -dot(n, lightDirection()); // 0,74 para o que está deitado, 0,51 para o que está de pé, de frente
    return clamp01(0.515 + 0.66 * std::max(0.0, k) - 0.10 * std::max(0.0, -k));
}

Plane castOnto(const Plane& p, Vec3 q, Vec3 n)
{
    const Vec3 d = lightDirection();
    const double dn = dot(d, n);
    const auto along = [&](Vec3 v) { return v - d * (dot(v, n) / dn); };
    return {p.origin + d * (dot(q - p.origin, n) / dn), along(p.right), along(p.down)};
}

// ------------------------------------------------------------------------------------------------- a cena
namespace {

using namespace art;

// As camadas do quadro, do fundo para a frente. Uma peça nova pode fazer sombra em algo desenhado bem antes dela: a sombra
// vai para a camada da superfície que a recebe, e o que está na frente dessa superfície a cobre.
enum Depth { OnTable, Rear, Slab, OnSlab, Box, OnDeck, Sky, OnSky, HillFar, OnHillFar, HillNear, OnHillNear, Behind, Book, Name, Ruler, Ahead, kDepths };

struct Scene {
    std::array<std::vector<Element>, kDepths> layers;
    Depth layer = OnTable;
    Camera camera;

    // Pedaço convexo `clip` (medidas da peça) dentro do retângulo da imagem.
    static QPolygonF clipped(QPolygonF subject, const QPolygonF& window)
    {
        double area = 0;
        for (int i = 0; i < window.size(); ++i) {
            const QPointF a = window[i], b = window[(i + 1) % window.size()];
            area += a.x() * b.y() - b.x() * a.y();
        }
        const double sign = area >= 0 ? 1 : -1;
        for (int i = 0; i < window.size() && !subject.isEmpty(); ++i) {
            const QPointF a = window[i], b = window[(i + 1) % window.size()];
            const auto side = [&](QPointF p) { return sign * ((b.x() - a.x()) * (p.y() - a.y()) - (b.y() - a.y()) * (p.x() - a.x())); };
            QPolygonF next;
            for (int k = 0; k < subject.size(); ++k) {
                const QPointF p = subject[k], q = subject[(k + 1) % subject.size()];
                const double sp = side(p), sq = side(q);
                if (sp >= 0)
                    next << p;
                if ((sp >= 0) != (sq >= 0))
                    next << p + (q - p) * (sp / (sp - sq));
            }
            subject = next;
        }
        return subject;
    }

    void push(int image, const Plane& plane, double opacity, const QPolygonF& clip = {})
    {
        if (opacity <= 0.004)
            return;
        // atrás da câmera (ou colada nela) não se desenha
        const QRectF r = imageRect(image);
        for (const QPointF c : {r.topLeft(), r.topRight(), r.bottomLeft(), r.bottomRight()})
            if (camera.depth(plane.at(c.x(), c.y())) < 40)
                return;
        Element e;
        e.image = image;
        e.map = camera.map(plane);
        e.opacity = std::min(1.0, opacity);
        if (!clip.isEmpty()) {
            QPolygonF rect;
            rect << r.topLeft() << r.topRight() << r.bottomRight() << r.bottomLeft();
            e.clip = clipped(rect, clip);
            if (e.clip.size() < 3)
                return;
        }
        layers[size_t(layer)].push_back(std::move(e));
    }

    // Uma face: a imagem e a claridade dela (a face virada para longe da luz escurece).
    void face(int image, const Plane& plane, double opacity = 1, double extraLight = 0)
    {
        push(image, plane, opacity);
        Vec3 n = plane.normal();
        if (!camera.sees(plane))
            n = n * -1.0;
        const double dark = 1.0 - std::min(1.0, brightness(n) + extraLight);
        if (dark > 0.012)
            push(shadeOf(image), plane, dark * opacity * 0.92);
    }

    // Uma peça com espessura: fatias do contorno, de trás para a frente, e a face por cima.
    void solid(int faceImage, int edgeImage, int backImage, const Plane& plane, double thickness, double opacity = 1, int slices = 0)
    {
        const Vec3 n = plane.normal();
        const bool front = camera.sees(plane);
        // quantas fatias: uma por ponto da tela, mais ou menos (de frente para a câmera a lateral quase não aparece)
        const Vec3 mid = plane.at(imageRect(faceImage).center().x(), imageRect(faceImage).center().y());
        const double seen = QLineF(camera.project(mid), camera.project(mid - n * thickness)).length();
        const int count = slices > 0 ? slices : std::clamp(int(std::ceil(seen / 1.1)), 1, 9);
        const double light = brightness(n);
        for (int i = 0; i < count; ++i) {
            const double q = (i + 0.5) / count;
            const double depth = front ? thickness * (1 - q) : thickness * q; // da mais longe para a mais perto
            push(edgeImage, plane.moved(n * -depth), opacity);
        }
        const double dark = 1.0 - light;
        if (dark > 0.02) // a lateral acompanha a claridade da peça
            push(shadeOf(edgeImage), plane.moved(n * -(front ? thickness * 0.02 : thickness)), dark * 0.5 * opacity);
        if (front)
            face(faceImage, plane, opacity);
        else
            face(backImage, plane.moved(n * -thickness), opacity);
    }

    // A sombra da peça numa superfície plana (`q` um ponto dela, `n` para onde ela aponta), só dentro de `floor` (os cantos
    // da superfície, em 3D). Quanto mais alta a peça, mais longe, mais larga e mais clara a sombra.
    void shadow(Depth on, int image, const Plane& plane, Vec3 q, Vec3 n, const std::vector<Vec3>& floor, double strength = 1, bool standing = false)
    {
        const Depth before = layer;
        layer = on;
        cast(image, plane, q, n, floor, strength, standing);
        layer = before;
    }
    void cast(int image, const Plane& plane, Vec3 q, Vec3 n, const std::vector<Vec3>& floor, double strength, bool standing)
    {
        const QRectF r = imageRect(image);
        const double height = std::max(0.0, dot(plane.at(r.center().x(), r.center().y()) - q, n));
        const Plane cast = castOnto(plane, q, n);
        QPolygonF clip;
        if (!floor.empty()) {
            const Vec3 m = cross(cast.right, cast.down);
            const double mm = dot(m, m);
            if (mm < 1e-9)
                return;
            for (const Vec3& w : floor) {
                const Vec3 d = w - cast.origin;
                clip << QPointF(dot(cross(d, cast.down), m) / mm, dot(cross(cast.right, d), m) / mm);
            }
        }
        const double fade = 1.0 / (1.0 + height / 330.0);
        if (standing) {
            push(shadowOf(image, kStandingShadow), cast, 0.46 * strength, clip);
            return;
        }
        // dois desfoques vizinhos, misturados
        const double level = std::clamp(std::log2(1 + height / 16.0) * 0.62, 0.0, double(kShadowLevels - 1));
        const int k = std::min(kShadowLevels - 2, int(level));
        const double mix = level - k;
        const double a = 0.50 * fade * strength;
        push(shadowOf(image, k), cast, a * (1 - mix), clip);
        push(shadowOf(image, k + 1), cast, a * mix, clip);
    }
};

const Vec3 kUp{0, 1, 0}, kRight{1, 0, 0}, kToward{0, 0, 1};
constexpr double kBookLean = 10; // graus para trás
constexpr double kPageAt = 21;   // a folha da frente, acima do plano do caderno

// O plano do caderno: (u, v) são as medidas do símbolo oficial (branding/logo-simbolo.svg).
Plane bookPlane()
{
    const Vec3 up{0, std::cos(kBookLean * kRad), -std::sin(kBookLean * kRad)};
    return {Vec3{0, kDeck + 2, -34} + up * (kBookBottom * kBookScale) + kRight * (-kBookMiddle * kBookScale), kRight * kBookScale, up * -kBookScale};
}

Plane lying(double x, double y, double z) { return {{x, y, z}, kRight, kToward}; } // deitada, com a face para cima

std::vector<Vec3> rectOn(const Plane& p, double w, double h) { return {p.at(0, 0), p.at(w, 0), p.at(w, h), p.at(0, h)}; }

// A mão que ajeita: de vez em quando uma peça pousada muda um nada de lugar, como acontece entre duas fotos.
double nudge(int piece, double time, int salt) { return 2 * rnd(piece * 97 + int(std::floor(time * 5)), salt) - 1; }

// A maquete num instante. `t` já vem em poses (stop motion); `live` é o tempo contínuo, para o que respira.
void build(Scene& s, double t, double live, double progress, double f)
{
    const double wait = std::max(0.0, live - kIntro);
    const double touch = f > 0 ? 0 : smooth(span(wait, 0, 0.8)); // esperando: a mão que ajeita

    // ------------------------------------------------------------------ 1. a placa de papelão ondulado cai na mesa
    const double fall = span(t, 0.0, 0.42);
    const double drop = 1 - easeOut(fall);
    const double rock = 1.2 * std::sin(kPi * span(t, 0.34, 0.56)); // um canto encosta primeiro e a placa assenta
    const Vec3 lift{-140 * drop, 900 * drop, 160 * drop};
    const Vec3 corner{-kSlabW / 2, 0, kSlabFront};
    const auto ride = [&](const Plane& p) { return p.turned(corner, kToward, 16 * drop + rock).turned({0, 0, 0}, kRight, 14 * drop).moved(lift); };
    const Plane slabTop = ride(lying(-kSlabW / 2, kSlabH, kSlabBack));
    const Plane slabFront = ride({{-kSlabW / 2, kSlabH, kSlabFront}, kRight, kUp * -1.0});
    const Plane slabRight = ride({{kSlabW / 2, kSlabH, kSlabFront}, kToward * -1.0, kUp * -1.0});
    const Plane slabLeft = ride({{-kSlabW / 2, kSlabH, kSlabBack}, kToward, kUp * -1.0});
    s.shadow(OnTable, ImgSlabTop, slabTop, {0, 0, 0}, kUp, {}, 1.15);
    s.layer = OnTable;
    s.push(shadowOf(ImgSlabTop, 1), lying(-kSlabW / 2 + 5, 0, kSlabBack + 9), 0.42 * smooth(1 - drop * 1.6)); // rente à mesa, em volta
    s.push(shadowOf(ImgSlabTop, 2), lying(-kSlabW / 2 + 16, 0, kSlabBack + 22), 0.34 * smooth(1 - drop));
    s.layer = Slab;
    for (const auto& [image, plane] : {std::pair{ImgSlabSide, slabLeft}, {ImgSlabSide, slabRight}, {ImgSlabFront, slabFront}})
        if (s.camera.sees(plane))
            s.face(image, plane);
    s.face(ImgSlabTop, slabTop);
    const std::vector<Vec3> slabFloor = rectOn(slabTop, kSlabW, kSlabD);
    const Vec3 slabAt{0, kSlabH, 0};

    // ------------------------------------------------------------------ 2. a caixa: um molde plano que se dobra
    const double net = span(t, 0.26, 0.58);
    if (net <= 0)
        return;
    const double hover = 1 - easeOut(net);
    const double fold = 90 * settle(span(t, 0.56, 1.02), 0.035);
    const double sf = std::sin(fold * kRad), cf = std::cos(fold * kRad);
    const double top = kSlabH + kBoard + kBoxH * sf;
    const auto shifted = [&](Plane p) { return p.turned({0, top, 0}, kUp, -16 * hover).turned({0, top, 0}, kRight, 12 * hover).moved({620 * hover, 820 * hover, -40 * hover}); };
    const Plane boxTop = shifted(lying(-kBoxW / 2, top, kBoxBack));
    const Plane boxFront = shifted({{-kBoxW / 2, top, kBoxFront}, kRight, {0, -sf, cf}});
    const Plane boxRight = shifted({{kBoxW / 2, top, kBoxFront}, kToward * -1.0, {cf, -sf, 0}});
    const Plane boxLeft = shifted({{-kBoxW / 2, top, kBoxBack}, kToward, {-cf, -sf, 0}});
    const Plane boxBack = shifted({{kBoxW / 2, top, kBoxBack}, kRight * -1.0, {0, -sf, -cf}});
    if (fold < 60) { // ainda aberto: o molde inteiro faz sombra na placa e na mesa
        const double low = 1 - span(fold, 20, 60);
        for (const auto& [image, plane] : {std::pair{ImgBoxTop, boxTop}, {ImgBoxFront, boxFront}, {ImgBoxSide, boxRight}, {ImgBoxSide, boxLeft}, {ImgBoxBack, boxBack}}) {
            s.shadow(OnSlab, image, plane, slabAt, kUp, slabFloor, low);
            s.shadow(OnTable, image, plane, {0, 0, 0}, kUp, {}, 0.8 * low);
        }
    }
    if (fold > 20) { // de pé: a lateral direita joga a sombra do volume
        const double high = span(fold, 20, 60);
        s.shadow(OnSlab, ImgBoxSide, boxRight, slabAt, kUp, slabFloor, 1.1 * high, true);
        s.shadow(OnTable, ImgBoxSide, boxRight, {0, 0, 0}, kUp, {}, 0.9 * high, true);
    }
    s.layer = Box;
    const auto flap = [&](int image, const Plane& p, int cut) {
        const Vec3 n = p.normal();
        const Plane edge{p.at(0, kBoxH), p.right, n * -1.0}; // a beirada cortada do papelão, na ponta da aba
        const bool seen = s.camera.sees(p);
        if (!seen && fold < 80) // o avesso da aba (com a caixa fechada, ele fica do lado de dentro)
            s.face(image == ImgBoxSide ? ImgBoxSide : ImgBoxInside, p);
        if (s.camera.sees(edge) && fold < 88)
            s.face(cut, edge);
        if (seen)
            s.face(image, p);
    };
    flap(ImgBoxBack, boxBack, ImgCutWide);
    flap(ImgBoxSide, boxLeft, ImgCutSide);
    flap(ImgBoxSide, boxRight, ImgCutSide);
    s.face(ImgBoxTop, boxTop);
    flap(ImgBoxFront, boxFront, ImgCutWide);
    if (fold > 45) { // encostada na placa: a linha escura do contato
        s.layer = OnSlab;
        s.push(ImgContactWide, lying(-kBoxW / 2 - 12, kSlabH, kBoxFront - 8), 0.75 * span(fold, 45, 90));
    }
    if (fold < 85)
        return;

    // ------------------------------------------------------------------ 3. o cenário: painéis que se levantam pela dobra
    const std::vector<Vec3> deckFloor = rectOn(boxTop, kBoxW, kBoxD);
    const Vec3 deck{0, kDeck, 0};
    struct Panel {
        int face, edge, back;
        double z, width, height, from, to, lean;
        Depth at;
    };
    static constexpr std::array<Panel, 3> panels = {{{ImgSky, ImgSkyEdge, ImgSkyBack, -168, kSkyW, kSkyH, 0.90, 1.26, 1.5, Sky},
                                                     {ImgHillFar, ImgHillFarEdge, ImgHillBack, -132, 742, 216, 1.06, 1.38, 1.0, HillFar},
                                                     {ImgHillNear, ImgHillNearEdge, ImgHillBack, -98, 700, 132, 1.16, 1.48, 0.5, HillNear}}};
    std::array<Plane, 3> stands;
    std::array<double, 3> raised;
    for (size_t k = 0; k < panels.size(); ++k) {
        const Panel& p = panels[k];
        raised[k] = settle(span(t, p.from, p.to), 0.05);
        const double a = (90 + p.lean) * raised[k];
        const Vec3 up{0, std::sin(a * kRad), std::cos(a * kRad)};
        stands[k] = {Vec3{-p.width / 2, kDeck + 1, p.z} + up * p.height, kRight, up * -1.0};
    }
    for (size_t k = 0; k < panels.size(); ++k) {
        const Panel& p = panels[k];
        if (t <= p.from)
            continue;
        s.shadow(OnDeck, p.face, stands[k], deck, kUp, deckFloor, raised[k] < 0.5 ? 0.8 : 1.0, raised[k] > 0.4);
        if (k > 0 && raised[k] > 0.6) { // e a sombra de um painel no de trás
            const Plane& behind = stands[k - 1];
            s.shadow(k == 1 ? OnSky : OnHillFar, p.face, stands[k], behind.origin, behind.normal(), rectOn(behind, panels[k - 1].width, panels[k - 1].height),
                     0.8 * span(raised[k], 0.6, 1.0));
        }
        s.layer = p.at;
        s.solid(p.face, p.edge, p.back, stands[k], 9);
    }
    const Plane sky = stands[0];
    const Vec3 skyN = sky.normal();
    const std::vector<Vec3> skyFloor = rectOn(sky, kSkyW, kSkyH);
    // o recorte: o céu sobe como uma folha inteira; cortado o arco, os dois cantos se soltam, tombam e caem atrás da caixa
    for (int k = 0; k < 2 && t > panels[0].from; ++k) {
        const double side = k == 0 ? -1 : 1, cut = 1.24 + 0.09 * k, x = span(t, cut, cut + 0.46);
        if (x >= 1)
            continue;
        const int image = ImgOffcutLeft + k;
        const QPointF foot(k == 0 ? 4 : kSkyW - 4, 288); // a ponta de baixo: é por ela que o pedaço tomba
        Plane piece = sky;
        if (x > 0) {
            const Vec3 pivot = sky.at(foot.x(), foot.y());
            const double tip = x * x;
            piece = piece.turned(pivot, kToward, -side * 74 * tip).turned(pivot, kRight, -38 * tip) // para fora e para trás
                        .moved(Vec3{side * 74 * x, -640 * tip * x, -70 * x});
        }
        s.layer = Rear;
        if (s.camera.sees(piece)) {
            s.push(shadeOf(image), piece.moved(piece.normal() * -4.0), 0.55);
            s.face(image, piece);
        } else {
            s.face(ImgOffcutLeftBack + k, piece);
        }
    }
    // as nuvens: coladas no céu, uma de cada lado
    for (int k = 0; k < 2; ++k) {
        const double in = span(t, 1.36 + 0.12 * k, 1.74 + 0.12 * k);
        if (in <= 0)
            continue;
        const double put = 1 - easeOut(in), side = k == 0 ? -1 : 1;
        const double sway = 6 * std::sin(2 * kPi * (wait / 6.5 + 0.4 * k)) * touch;
        const Plane cloud = sky.shifted((k == 0 ? 34 : 480) - side * sway, k == 0 ? 100 : 56)
                                .moved(skyN * (15 + 240 * put) + kRight * (side * 820 * put) + kUp * (120 * put));
        const int image = k == 0 ? ImgCloudA : ImgCloudB, edge = k == 0 ? ImgCloudAEdge : ImgCloudBEdge;
        s.shadow(OnSky, image, cloud, sky.origin, skyN, skyFloor);
        s.layer = put > 0.3 ? Ahead : OnSky;
        s.solid(image, edge, edge, cloud, 5);
    }

    // ------------------------------------------------------------------ 4. o caderno (as medidas da logo oficial)
    constexpr double kBook = kBookScale;
    const Vec3 bookUp{0, std::cos(kBookLean * kRad), -std::sin(kBookLean * kRad)}, bookN{0, std::sin(kBookLean * kRad), std::cos(kBookLean * kRad)};
    const double hop = f > 0 ? 12 * std::sin(kPi * span(f, 0.12, 0.32)) : 0; // no final, pula com o estouro
    const Plane book = bookPlane().moved(bookUp * hop);
    const Vec3 bookFoot = book.at(kBookMiddle, kBookBottom);
    const auto layer = [&](double n) { return book.moved(bookN * n); };
    const std::vector<Vec3> pageFloor = {layer(0).at(kPageLeft, kPageTop), layer(0).at(kPageRight, kPageTop), layer(0).at(kPageRight, kPageBottom), layer(0).at(kPageLeft, kPageBottom)};
    // a capa desce de pé e encosta
    const double coverIn = span(t, 1.16, 1.54);
    if (coverIn <= 0)
        return;
    const double coverUp = 1 - easeOut(coverIn);
    const Plane cover = layer(9).moved(kUp * (980 * coverUp) + kToward * (330 * coverUp)).turned(bookFoot, kRight, 46 * coverUp);
    s.shadow(OnDeck, ImgCover, cover, deck, kUp, deckFloor, 1.0, coverIn > 0.75);
    s.shadow(OnSky, ImgCover, cover, sky.origin, skyN, skyFloor, 0.8);
    for (int k = 1; k < 3; ++k) { // nos morros, só da altura deles para baixo
        const Panel& p = panels[size_t(k)];
        const Plane& hill = stands[size_t(k)];
        const double left = p.width * 0.60, ceiling = p.height * (k == 1 ? 0.40 : 0.46);
        s.shadow(k == 1 ? OnHillFar : OnHillNear, ImgCover, cover, hill.origin, hill.normal(),
                 {hill.at(left, ceiling), hill.at(p.width * 0.86, ceiling), hill.at(p.width * 0.98, p.height), hill.at(left, p.height)}, 0.8 * raised[size_t(k)]);
    }
    // o estouro do final: tiras e recortes de papel saem de trás do caderno e voam em volta, cada um girando no seu eixo
    const double burst = span(f, 0.10, 1.0);
    if (burst > 0) {
        const Vec3 heart = layer(0).at(kStarX, kStarY + 10) + bookN * -26.0;
        constexpr int kBits = 48;
        for (int i = 0; i < kBits; ++i) {
            const double start = 0.05 * rnd(i, 5), x = clamp01((burst - start) / (1 - start));
            if (x <= 0)
                continue;
            const double angle = 2 * kPi * (i + 0.7 * rnd(i, 1)) / kBits;
            const double speed = lerp(1050, 1900, rnd(i, 2)), forward = lerp(60, 1050, rnd(i, 3));
            const double time = x * 1.1;
            const double go = (1 - std::exp(-3.0 * time)) / 3.0; // o ar freia o papel
            const Vec3 at = heart + kRight * (std::cos(angle) * speed * go) + bookUp * (std::sin(angle) * speed * go + 170 * go) + bookN * (forward * go)
                            - kUp * (620 * time * time * 0.55);
            const int image = i % 3 != 2 ? ImgStrip0 + i % 4 : ImgScrap0 + (i / 3) % 3;
            const QPointF c = imageRect(image).center();
            const Vec3 away = unit(kRight * std::cos(angle) + bookUp * std::sin(angle)); // a tira aponta para fora e tomba no ar
            Plane p{at, away, unit(cross(away, bookN))};
            p = p.turned(at, away, 420 * rnd(i, 6) * x * (rnd(i, 7) > 0.5 ? 1 : -1)).turned(at, unit({rnd(i, 8) - 0.5, rnd(i, 9) - 0.5, rnd(i, 10) - 0.5}), 220 * rnd(i, 11) * x);
            const double gone = 1 - smooth(span(x, 0.66, 0.97)); // vai embora ficando pequeno, como o que cai para longe
            if (gone < 0.03)
                continue;
            p = p.scaled(lerp(1.0, 1.65, rnd(i, 12)) * (0.35 + 0.65 * smooth(x * 5)) * gone, 0, 0);
            p = {p.at(-c.x(), -c.y()), p.right, p.down};
            s.layer = dot(at - layer(20).origin, bookN) > 30 ? Ahead : Behind;
            if (at.y < kDeck + 200)
                s.shadow(OnSlab, image, p, slabAt, kUp, slabFloor, 0.45 * gone);
            s.push(image, p, 1);
            Vec3 n = p.normal();
            if (!s.camera.sees(p))
                n = n * -1.0;
            s.push(shadeOf(image), p, 0.85 * (1 - brightness(n)));
        }
    }
    s.layer = Book;
    s.solid(ImgCover, ImgCoverEdge, ImgCover, cover, 10);

    // as folhas entram uma a uma, flexionando
    static constexpr std::array<int, 3> pages = {ImgPageBack, ImgPageMiddle, ImgPageFront};
    static constexpr std::array<double, 3> kSheetAt = {13, 17, kPageAt};
    for (int k = 0; k < 3; ++k) {
        const double in = span(t, 1.42 + 0.13 * k, 1.80 + 0.13 * k);
        if (in <= 0)
            continue;
        const double up = 1 - easeOut(in), side = k == 1 ? -1 : 1;
        const int image = pages[size_t(k)];
        const Plane rest = layer(kSheetAt[size_t(k)]);
        const Plane page = rest.moved(bookUp * (760 * up) + bookN * (330 * up) + kRight * (side * 330 * up)).turned(rest.at(kBookMiddle, kPageBottom), bookN, side * -22 * up);
        s.shadow(Book, image, page, layer(9).origin, bookN, pageFloor);
        const double bend = 40 * up; // graus, do pé ao alto da folha
        if (bend < 0.6) {
            s.solid(image, ImgPageEdge, ImgPageEdge, page, 2.2, 1, 1);
            continue;
        }
        constexpr int kBands = 9; // a folha curva: faixas planas, cada uma um pouco mais inclinada
        const QRectF r = imageRect(image);
        Vec3 foot = page.at(0, r.bottom());
        for (int b = 0; b < kBands; ++b) {
            const double v1 = r.bottom() - r.height() * b / kBands, v0 = r.bottom() - r.height() * (b + 1) / kBands;
            const Vec3 down = turned(page.down, kRight, bend * (b + 0.5) / kBands);
            const Plane band{foot - down * v1, page.right, down};
            const double lap = b + 1 < kBands ? 0.5 : 0;
            QPolygonF strip;
            strip << QPointF(r.left(), v0 - lap) << QPointF(r.right(), v0 - lap) << QPointF(r.right(), v1) << QPointF(r.left(), v1);
            s.push(image, band, 1, strip);
            Vec3 n = band.normal();
            if (!s.camera.sees(band))
                n = n * -1.0;
            s.push(shadeOf(image), band, 0.92 * (1 - brightness(n)), strip);
            foot = band.at(0, v0);
        }
    }
    // as argolas passam pelos furos
    for (int k = 0; k < 5; ++k) {
        const double in = span(t, 1.92 + 0.055 * k, 2.18 + 0.055 * k);
        if (in <= 0)
            continue;
        const double up = 1 - easeOut(in);
        const Plane rest = layer(27);
        const Plane ring = rest.moved(bookUp * (430 * up) + bookN * (120 * up)).turned(rest.at(kRingX[size_t(k)], kPageTop), kRight, -150 * up);
        s.shadow(Book, ImgRing0 + k, ring, layer(kPageAt).origin, bookN, pageFloor, 0.9);
        s.solid(ImgRing0 + k, ImgRing0 + k, ImgRing0 + k, ring, 4, 1, 2);
    }
    // os riscos de movimento, colados na beirada esquerda
    for (int k = 0; k < 3; ++k) {
        const double in = span(t, 2.18 + 0.06 * k, 2.44 + 0.06 * k);
        if (in <= 0)
            continue;
        const double out = 1 - easeOut(in);
        const Plane mark = layer(27 + 90 * out).moved(kRight * (-760 * out));
        s.shadow(Book, ImgMark0 + k, mark, layer(kPageAt).origin, bookN, pageFloor, 0.8);
        s.solid(ImgMark0 + k, ImgMark0 + k, ImgMark0 + k, mark, 3, 1, 2);
    }

    // ------------------------------------------------------------------ 5. a estrela: dez triângulos dobrados
    const double calm = 1 - smooth(span(f, 0.0, 0.10));
    const double sway = smooth(span(wait, 0, 0.6)) * calm;
    // no final: encolhe, salta para fora da página, dá uma volta inteira e pousa de olhos fechados de alegria
    const double squash = std::sin(kPi * span(f, 0.0, 0.12));
    const double leap = std::sin(kPi * span(f, 0.09, 0.52));
    const double spin = 360 * smooth(span(f, 0.11, 0.48));
    const double starGrow = 1 - 0.10 * squash + 0.18 * leap;
    const Plane page = layer(kPageAt);
    const Vec3 starAt = page.at(kStarX, kStarY);
    const auto onStar = [&](Plane p) {
        const Vec3 c = starAt + bookN * 24.0;
        p = p.turned(c, bookN, 4.0 * std::sin(2 * kPi * wait / 2.1) * sway).turned(c, bookUp, spin);
        const Vec3 o = c + (p.origin - c) * starGrow;
        return Plane{o + bookN * (170 * leap + 7 * sway * (0.5 - 0.5 * std::cos(2 * kPi * wait / 2.1))), p.right * starGrow, p.down * starGrow};
    };
    const bool whole = t >= 2.46;
    const Plane flat = onStar(page.moved(bookN * 14.0));
    const bool showsFront = s.camera.sees(flat);
    if (whole) {
        s.shadow(Book, ImgStarEdge, flat, page.origin, bookN, pageFloor, 1.05);
        if (leap > 0.05)
            s.shadow(OnDeck, ImgStarEdge, flat, deck, kUp, deckFloor, 0.6 * leap);
        const Vec3 n = flat.normal();
        for (int i = 0; i < 6; ++i) // a espessura
            s.push(ImgStarEdge, flat.moved(n * (showsFront ? 10.0 * i / 6 : 10.0 * (6 - i) / 6)), 1);
        if (!showsFront)
            s.face(ImgStarBack, flat);
    }
    const auto& facets = starFacets();
    for (int k = 0; k < 10; ++k) { // cada triângulo: do centro (mais alto) até uma ponta e um vale
        const double from = 1.98 + 0.028 * ((k * 3) % 10), in = span(t, from, from + 0.34);
        if (in <= 0 || (whole && !showsFront))
            continue;
        const Facet& facet = facets[size_t(k)];
        const auto place = [&](QPointF p, double n) { return page.at(p.x(), p.y()) + bookN * n; };
        const Vec3 a = place(facet.center, kStarTop), b = place(facet.tip, kStarTip), c = place(facet.valley, kStarValley);
        const Vec3 u = unit(b - a), v = unit((c - a) - u * dot(c - a, u));
        Plane p{a, u * kBook, v * kBook};
        if (in < 1) {
            const double out = 1 - easeOut(in);
            const QPointF mid = (facet.tip + facet.valley) / 2 - facet.center;
            const Vec3 away = unit(kRight * mid.x() - bookUp * mid.y());
            p = p.turned(p.at(facet.length / 2, facet.height / 2), unit(away + bookN * 0.4), (k % 2 ? 210 : -240) * out)
                    .moved(away * (900 * out) + bookN * (330 * out) - kUp * (40 * out));
            s.shadow(Book, ImgFacet0 + k, p, page.origin, bookN, pageFloor, 0.8);
        } else {
            p = onStar(p);
        }
        s.face(ImgFacet0 + k, p, 1, 0.10);
    }
    if (showsFront) { // o rosto
        const bool happy = f > 0.02 && f < 0.90;
        for (int k = 0; k < 5; ++k) {
            const double from = 2.48 + 0.05 * k, in = span(t, from, from + 0.20);
            if (in <= 0)
                continue;
            const double out = 1 - easeOut(in);
            const bool blink = wait > 0 && std::fmod(wait, 2.8) > 2.64;
            const int image = k < 2 && (happy || blink) ? ImgHappy0 + k : ImgFace0 + k; // feliz no final; esperando, pisca
            s.push(shadowOf(image, 0), onStar(page.moved(bookN * 44.0)).moved(kRight * 2.0 - bookUp * 2.4), 0.35 * (1 - out));
            s.face(image, onStar(page.moved(bookN * (46 + 420 * out) + bookUp * (120 * out))), 1, 0.10);
        }
    }

    // ------------------------------------------------------------------ 6. o nome na frente da caixa, letra por letra
    s.layer = Name;
    const std::vector<Vec3> wallFloor = rectOn(boxFront, kBoxW, kBoxH);
    const Vec3 wallN = boxFront.normal();
    for (int k = 0; k < letterCount(); ++k) {
        const double from = 1.44 + 0.105 * k, in = span(t, from, from + 0.40);
        if (in <= 0)
            continue;
        const double out = 1 - easeOut(in);
        const QPointF at = letterPosition(k);
        const QRectF r = imageRect(ImgLetter0 + k);
        const double bounce = f > 0 ? 14 * std::sin(kPi * span(f, 0.14 + 0.03 * k, 0.34 + 0.03 * k)) : 0; // a onda do estouro passa por elas
        Plane letter = Plane{boxFront.at(at.x(), at.y()), boxFront.right * kLetterScale, boxFront.down * kLetterScale}
                           .moved(wallN * (13 + 1050 * out + bounce) - kUp * (170 * out) + kRight * ((k - 3) * 60 * out + 0.7 * nudge(k, live, 21) * touch) + kUp * (0.6 * nudge(k, live, 22) * touch));
        const Vec3 c = letter.at(r.center().x(), r.center().y());
        letter = letter.turned(c, kUp, (k % 2 ? 95 : -105) * out).turned(c, kRight, 55 * out).turned(c, wallN, (k % 2 ? 30 : -26) * out + 0.5 * nudge(k, live, 23) * touch);
        s.shadow(Name, ImgLetter0 + k, letter, boxFront.origin, wallN, wallFloor);
        if (out > 0.02)
            s.shadow(OnSlab, ImgLetter0 + k, letter, slabAt, kUp, slabFloor, 0.6 * smooth(out * 5));
        s.solid(ImgLetter0 + k, ImgLetterEdge0 + k, ImgLetterEdge0 + k, letter, 12);
    }

    // ------------------------------------------------------------------ 7. a régua do progresso, encaixada na frente da placa
    const double rule = span(t, 2.26, 2.66);
    if (rule <= 0)
        return;
    s.layer = Ruler;
    const double out = 1 - easeOut(rule);
    const Plane tray = lying(-kRuleW / 2, kSlabH + 10, 207).moved({1250 * out, 90 * out, 90 * out}).turned({0, kSlabH, 232}, kUp, -20 * out);
    s.shadow(OnSlab, ImgRule, tray, slabAt, kUp, slabFloor);
    s.solid(ImgRule, ImgRuleEdge, ImgRuleEdge, tray, 9);
    if (progress >= 0) {
        const Plane tape = tray.moved(kUp * 2.0);
        const double w = lerp(kRuleInset + 14, kRuleW - kRuleInset, clamp01(progress));
        QPolygonF part;
        part << QPointF(0, 0) << QPointF(w, 0) << QPointF(w - 7, kRuleH) << QPointF(0, kRuleH); // a fita termina num corte enviesado
        s.push(shadowOf(ImgRuleTape, 0), tape.moved({2, 0, 2.4}), 0.35, part);
        s.push(ImgRuleTape, tape, 1, part);
    } else { // sem medida: três bolinhas de papel que passeiam sem avançar
        for (int k = 0; k < 3; ++k) {
            const double phase = std::fmod(live * 0.50 + k * 0.13, 1.0);
            const double x = lerp(kRuleInset + 14, kRuleW - kRuleInset - 14, phase);
            const double jump = std::abs(std::sin(phase * kPi * 5)) * 13;
            const Plane dot = tray.shifted(x - 9, kRuleH / 2 - 9);
            const double seen = std::min(1.0, std::min(phase, 1 - phase) * 8);
            s.push(shadowOf(ImgRuleDot, jump > 6 ? 1 : 0), dot.moved({jump * 0.5 + 1.5, 0, 1.5 - jump * 0.3}), 0.45 * seen);
            s.face(ImgRuleDot, dot.moved(kUp * (3 + jump)), seen);
        }
    }
}

} // namespace

// ------------------------------------------------------------------------------------------------- enquadramento
namespace {
constexpr double kDistance = 2150;
const Vec3 kTarget{0, 262, 0};

struct View {
    double yaw, pitch, distance;
    Vec3 target;
};
View finalView() { return {5.0, 24.0, kDistance, kTarget}; }

Camera cameraFor(const Layout& l, const View& v)
{
    return Camera::orbit(v.target, v.distance, v.yaw, v.pitch, l.scale * kDistance, l.center);
}
} // namespace

Layout layoutFor(const QSizeF& size)
{
    Layout l;
    l.size = size;
    const double W = std::max(1.0, size.width()), H = std::max(1.0, size.height());
    // a caixa da maquete pronta com 1 px por unidade: cantos da placa e o alto do céu
    Layout one;
    one.scale = 1;
    const Camera c = cameraFor(one, finalView());
    QRectF box;
    const auto grow = [&](Vec3 p) {
        const QPointF q = c.project(p);
        box = box.isNull() ? QRectF(q, QSizeF(0.01, 0.01)) : box.united(QRectF(q, QSizeF(0.01, 0.01)));
    };
    for (const double x : {-art::kSlabW / 2, art::kSlabW / 2})
        for (const double z : {art::kSlabBack, art::kSlabFront})
            for (const double y : {0.0, art::kSlabH})
                grow({x, y, z});
    grow({0, art::kDeck + 470, -185});
    const double captionH = std::clamp(H * 0.036, 18.0, 30.0);
    const double room = H - captionH * 2.4;
    l.scale = std::min({W * 0.955 / box.width(), room * 0.82 / box.height(), 1.7}); // numa tela enorme não precisa encher tudo
    const QSizeF s = box.size() * l.scale;
    const double top = (H - s.height() - captionH * 1.9) / 2;
    const QPointF corner((W - s.width()) / 2, top);
    l.center = corner - box.topLeft() * l.scale;
    l.stage = QRectF(corner, s);
    const double half = std::min(W * 0.46, 220.0);
    l.caption = QRectF(W / 2 - half, l.stage.bottom() + captionH * 0.75, 2 * half, captionH);
    return l;
}

double captionOpacity(double t) { return span(t, 0.55, 0.85); }

// logo-horizontal.svg (branding/fonte/desenhar.py): a folha começa em (40, 40) e tem 240 de altura; o símbolo entra com 0,56
// do tamanho, em (0, 0); o nome, que em logo-nome.svg começa em (20, 136) com 100 de altura, aqui fica em (300, 196) com 112.
constexpr double kLogoSheet = 40, kLogoHeight = 240, kSymbolIn = 0.56;

Landing Landing::onLogo(const QRectF& logo, bool horizontal)
{
    if (!horizontal) // logo-simbolo.svg é a própria caixa de 512 x 512
        return {logo, false};
    const double k = logo.height() / kLogoHeight;
    return {QRectF(logo.x() - kLogoSheet * k, logo.y() - kLogoSheet * k, 512 * kSymbolIn * k, 512 * kSymbolIn * k), true};
}

Landing Landing::inTheater(const QSizeF& window)
{
    const bool wide = window.width() >= 760; // como no TheaterView.qml
    return onLogo(wide ? QRectF(12, 18, 52 * 763.6 / kLogoHeight, 52) : QRectF(12, 12, 50, 50), wide);
}

QTransform Landing::nameMap() const
{
    const double k = symbol.width() / (512 * kSymbolIn);
    return QTransform::fromTranslate(-20, -136) * QTransform::fromScale(1.12, 1.12) * QTransform::fromTranslate(300, 196)
           * QTransform::fromScale(k, k) * QTransform::fromTranslate(symbol.x(), symbol.y());
}

std::vector<Element> frame(const Layout& layout, double t, double progress, double finale, const Landing& landing)
{
    const double f = clamp01(finale);
    // a câmera começa alta e de lado, desce enquanto a maquete sobe e fica respirando devagar
    const double go = smooth(span(t, 0.10, kIntro - 0.15));
    const double wait = std::max(0.0, t - kIntro);
    const double idle = smooth(span(wait, 0, 2.5)) * (1 - smooth(span(f, 0, 0.3)));
    View v = finalView();
    v.yaw = lerp(-24, v.yaw, go) + idle * 5.5 * std::sin(2 * kPi * wait / 11.0);
    v.pitch = lerp(52, v.pitch, go) + idle * 1.4 * std::sin(2 * kPi * wait / 8.0 + 0.7);
    v.distance = kDistance * lerp(0.93, 1.0, go) * (1 - 0.07 * smooth(span(f, 0.02, 0.45)));
    v.target = lerp(Vec3{0, 60, 20}, kTarget, smooth(span(t, 0.45, 1.35))); // sobe junto com o cenário: ele não sai da tela
    // A SAÍDA: a maquete é guardada no canto e vira a logo do cabeçalho. O caderno dela é o símbolo oficial: visto bem de
    // frente e do tamanho certo, ele encaixa no desenho que a próxima tela já mostra ali.
    const double leave = span(f, kLeaveAt, 1.0), e = smooth(leave);
    v.yaw = lerp(v.yaw, 0, smooth(leave * 1.25));
    v.pitch = lerp(v.pitch, kBookLean, smooth(leave * 1.25));
    Scene s;
    s.camera = cameraFor(layout, v);
    build(s, t < kIntro ? posed(t) : t, t, progress, f > 0 ? std::floor(f * kFinale * 24) / (kFinale * 24) : 0);

    const Landing goal = landing.symbol.isEmpty() ? Landing::inTheater(layout.size) : landing;
    QTransform away, tuck, beside;
    if (leave > 0) {
        const Plane page = bookPlane().moved(Vec3{0, std::sin(kBookLean * kRad), std::cos(kBookLean * kRad)} * kPageAt);
        const QPointF a = s.camera.project(page.at(0, 0)), b = s.camera.project(page.at(512, 512));
        const QRectF target = goal.symbol;
        const QPointF from = (a + b) / 2, to = target.center();
        const double k = std::pow(target.width() / std::max(1.0, b.x() - a.x()), e);
        const QPointF arc(0, -0.10 * layout.size.height() * std::sin(kPi * e)); // sobe um pouco no caminho
        const QPointF at = from + (to - from) * e + arc;
        away = QTransform::fromTranslate(-from.x(), -from.y()) * QTransform::fromScale(k, k) * QTransform::fromTranslate(at.x(), at.y());
        // ao lado do caderno, onde ele estiver agora: a maquete vira a logo deitada no caminho e chega inteira
        const double w = (b.x() - a.x()) * k;
        beside = Landing{QRectF(at.x() - w / 2, at.y() - w / 2, w, w), true}.nameMap();
        // a caixa, o cenário e o nome se recolhem para trás do caderno: no fim, só ele chega
        const double rest = 1 - smooth(span(leave, 0.30, 0.82));
        const QPointF heart = s.camera.project(page.at(kStarX, kStarY + 40));
        tuck = QTransform::fromTranslate(-heart.x(), -heart.y()) * QTransform::fromScale(rest, rest) * QTransform::fromTranslate(heart.x(), heart.y());
        if (rest < 0.02)
            for (size_t i = 0; i < s.layers.size(); ++i)
                if (i != Book && i != Ahead && i != Behind && !(i == Name && goal.named))
                    s.layers[i].clear();
    }
    std::vector<Element> out;
    size_t total = 1;
    for (const auto& list : s.layers)
        total += list.size();
    out.reserve(total);
    { // a luz da luminária na mesa: some no fim, porque a mesa da próxima tela não a tem
        Element glow;
        glow.image = art::ImgGlow;
        glow.map = QTransform::fromScale(layout.size.width(), layout.size.height());
        glow.opacity = smooth(span(t, 0.0, 0.35)) * (1 - e);
        if (glow.opacity > 0.004)
            out.push_back(std::move(glow));
    }
    for (size_t k = 0; k < s.layers.size(); ++k) {
        const bool book = k == Book, loose = k == Ahead || k == Behind; // o estouro continua no ar, onde está
        for (Element& el : s.layers[k]) {
            if (leave > 0 && !loose)
                el.map = book ? el.map * away : el.map * tuck * away;
            if (leave > 0 && k == Name && goal.named) { // as letras descolam da caixa e vão para o lado do caderno
                const int piece = art::pieceOf(el.image), letter = (piece - art::ImgLetter0) % 7;
                const double go = smooth(span(leave, 0.10 + 0.03 * (6 - letter), 0.52 + 0.04 * (6 - letter)));
                const QRectF r = art::letterBox(letter);
                QPolygonF from({r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()}), at;
                for (const QPointF& p : std::as_const(from))
                    at << el.map.map(p) * (1 - go) + beside.map(p) * go;
                QTransform there;
                if (go > 0 && QTransform::quadToQuad(from, at, there))
                    el.map = there;
                if (piece >= art::ImgLetterEdge0 || el.image != piece) // a cartolina de trás e as sombras ficam pelo caminho
                    el.opacity *= 1 - smooth(span(leave, 0.72, 0.95));
            }
            if (el.opacity > 0.004)
                out.push_back(std::move(el));
        }
    }
    return out;
}

const Plan& plan()
{
    static const Plan made = [] {
        // o que cada quadro usa não depende do tamanho da tela (só da câmera, que é a mesma em todas)
        const Layout layout = layoutFor(QSizeF(1180, 720));
        Plan p;
        std::vector<char> seen(size_t(imageCount()), 0);
        const auto note = [&](const std::vector<Element>& elements, double at) {
            for (const Element& e : elements) {
                if (seen[size_t(e.image)])
                    continue;
                seen[size_t(e.image)] = 1;
                p.order.push_back(e.image);
                p.firstUse.push_back(at);
            }
        };
        for (int k = 0; k <= int(std::ceil(kIntro * kPoseRate)); ++k)
            for (const double progress : {-1.0, 0.5}) // sem medida (as bolinhas) e com ela (a fita da régua)
                note(frame(layout, k / kPoseRate, progress, 0), std::max(0.0, (k - 1) / kPoseRate)); // uma pose antes: folga
        for (double t = kIntro; t < kIntro + 3; t += 0.1) // a espera (a estrela pisca)
            note(frame(layout, t, 0.5, 0), kIntro - 0.1);
        for (int k = 0; k <= 60; ++k)
            note(frame(layout, kIntro + 0.1, 1, k / 60.0), kIntro - 0.05); // tudo pronto antes de a montagem acabar
        return p;
    }();
    return made;
}

int imagesInFrame(const std::vector<Element>& elements)
{
    std::vector<int> seen;
    for (const Element& e : elements)
        if (std::find(seen.begin(), seen.end(), e.image) == seen.end())
            seen.push_back(e.image);
    return int(seen.size());
}

} // namespace flippad::papercraft::diorama
