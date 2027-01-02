#pragma once
#include <QColor>
#include <QImage>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QTransform>

#include <array>
#include <functional>
#include <vector>

class QPainter;

// A ABERTURA EM 3D (PaperCraft, dez/2026): a maquete do FlipPad sendo montada, peça por peça.
//
// É uma cena tridimensional de verdade, pequena: um mundo com medidas (x para a direita, y para cima, z na direção de quem
// olha), uma câmera em perspectiva que se move, uma luz que vem do alto à esquerda, e peças de papel e papelão que são
// planos com espessura. Uma peça anda, gira e dobra no espaço; o que se vê na tela (perspectiva, lateral, claridade de cada
// face e a sombra projetada na superfície em que ela cai) sai das contas, em qualquer posição da câmera.
//
// Cada peça é pintada UMA vez, com o material dela (src/materials: papelão ondulado, cartolina, papel). A cada quadro só
// mudam as matrizes: um plano em perspectiva é uma homografia (QTransform), que a placa de vídeo aplica de graça. Assim a
// abertura custa pouco num celular e sobra tempo para montar a interface, que é o que se está esperando.
namespace flippad::papercraft::diorama {

struct Vec3 {
    double x = 0, y = 0, z = 0;
    friend Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend Vec3 operator*(Vec3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
};
double dot(Vec3 a, Vec3 b);
Vec3 cross(Vec3 a, Vec3 b);
Vec3 unit(Vec3 a);
Vec3 turned(Vec3 v, Vec3 axis, double degrees); // gira v em torno de um eixo (regra da mão direita)

// Um plano no espaço com um sistema de medidas: o ponto (u, v) da peça fica em origin + u * right + v * down.
struct Plane {
    Vec3 origin, right{1, 0, 0}, down{0, -1, 0};
    Vec3 at(double u, double v) const { return origin + right * u + down * v; }
    Vec3 normal() const { return unit(cross(down, right)); } // para o lado da face impressa
    Plane moved(Vec3 by) const { return {origin + by, right, down}; }
    Plane shifted(double u, double v) const { return {at(u, v), right, down}; }
    Plane turned(Vec3 pivot, Vec3 axis, double degrees) const;
    Plane scaled(double k, double u, double v) const; // em torno do ponto (u, v) da peça
};

struct Camera {
    Vec3 eye, right, up, forward;
    double focal = 1;
    QPointF center;
    static Camera orbit(Vec3 target, double distance, double yaw, double pitch, double focal, QPointF center);
    QPointF project(Vec3 p) const;
    double depth(Vec3 p) const { return dot(p - eye, forward); }
    QTransform map(const Plane& plane) const; // (u, v) da peça -> px da tela
    bool sees(const Plane& plane) const { return dot(plane.normal(), eye - plane.origin) > 0; } // a face, e não as costas
};

// A luz (de onde vem a claridade de cada face e para onde vão as sombras).
Vec3 lightDirection();                       // da luz para a cena
double brightness(Vec3 normal);              // 0..1, 1 = de frente para a luz
Plane castOnto(const Plane& piece, Vec3 floorPoint, Vec3 floorNormal); // a sombra da peça numa superfície plana

// Onde a maquete fica numa tela, e quanto mede.
struct Layout {
    QSizeF size;
    double scale = 1;     // px por unidade, no centro da maquete
    QPointF center;       // onde fica o centro da maquete
    QRectF stage;         // a caixa da maquete pronta, na tela
    QRectF caption;       // a legenda, embaixo
    friend bool operator==(const Layout& a, const Layout& b) { return a.size == b.size; }
};
Layout layoutFor(const QSizeF& size);

inline constexpr double kIntro = 2.9;       // a montagem, em segundos de cena
inline constexpr double kPace = 1.12;       // segundos de cena por segundo de relógio (a montagem leva 2,6 s)
inline constexpr double kFinale = 1.25;     // o final, depois de tudo pronto, em segundos de relógio
inline constexpr double kPoseRate = 20.0;   // poses por segundo das peças (stop motion); a câmera é contínua

// Um pedaço do quadro, na ordem de pintura (do fundo para a frente): uma imagem num plano.
struct Element {
    int image = -1;     // qual peça (imageCount())
    QTransform map;     // medidas da peça -> tela
    double opacity = 1;
    QPolygonF clip;     // só este pedaço (medidas da peça; convexo); vazio = inteira
};

// O quadro no instante t (segundos desde o começo), com o progresso real (< 0: sem medida) e o final (0..1).
// `landing`: a logo do cabeçalho da próxima tela; no fim, o caderno da maquete pousa no símbolo dela, e as letras, no nome.
struct Landing {
    QRectF symbol;     // a caixa de 512 x 512 do símbolo oficial, em px da tela; vazia = a do Teatro
    bool named = false; // a logo deitada, com o nome ao lado do símbolo
    static Landing onLogo(const QRectF& logo, bool horizontal); // a logo desenhada neste retângulo
    static Landing inTheater(const QSizeF& window);             // onde o cabeçalho do Teatro a desenha
    QTransform nameMap() const;                                 // medidas de logo-nome.svg -> tela
    friend bool operator==(const Landing&, const Landing&) = default;
};
std::vector<Element> frame(const Layout& layout, double t, double progress, double finale, const Landing& landing = {});
double captionOpacity(double t); // a legenda embaixo da maquete (0..1): chega cedo, para nunca faltar o aviso
inline constexpr double kLeaveAt = 0.56; // a partir daqui, no final, a maquete vai embora e a próxima tela aparece

// As peças pintadas. `density`: px da imagem por unidade do mundo.
int imageCount();
QRectF imageRect(int image);                        // o que a imagem cobre, em medidas da peça
QImage renderImage(int image, double density);
double densityFor(const Layout& layout, double devicePixelRatio);
int imagesInFrame(const std::vector<Element>& frame); // quantas peças diferentes (testes)

// A peça pronta para a placa de vídeo: a imagem com uma margem transparente em volta (é ela que alisa as bordas retas) e o
// retângulo que ela cobre, em medidas da peça.
struct Skin {
    QImage image;
    QRectF rect;
};
Skin skinFor(int image, double density);

// A ordem em que a montagem precisa das peças e quando (segundos de cena) cada uma aparece pela primeira vez.
struct Plan {
    std::vector<int> order;
    std::vector<double> firstUse; // na mesma ordem
};
const Plan& plan();

// Um quadro com QPainter: o desenho por software, as ferramentas e os testes. `skins` diz onde achar cada peça; sem ele,
// elas são pintadas na hora e ficam guardadas até clearImages().
void paint(QPainter& painter, const std::vector<Element>& elements, const std::function<Skin(int)>& skins);
void paint(QPainter& painter, const Layout& layout, double t, double progress, double finale, double devicePixelRatio = 1.0,
           const Landing& landing = {});
void clearImages();

} // namespace flippad::papercraft::diorama
