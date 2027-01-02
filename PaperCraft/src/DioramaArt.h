#pragma once
#include <QPointF>
#include <QRectF>
#include <QSizeF>

#include <array>

// AS PEÇAS DA MAQUETE da abertura (ver Diorama.h): o que cada uma é, quanto mede e como é pintada. As do caderno, da
// estrela e do nome vêm dos desenhos oficiais da marca (branding/logo-simbolo.svg e logo-nome.svg), nas medidas deles.
namespace flippad::papercraft::diorama::art {

enum Image : int {
    ImgSlabTop, ImgSlabFront, ImgSlabSide,           // a placa de papelão ondulado
    ImgBoxTop, ImgBoxFront, ImgBoxSide, ImgBoxBack, ImgBoxInside, ImgCutWide, ImgCutSide, ImgContactWide, // a caixa dobrada
    ImgSky, ImgSkyEdge, ImgSkyBack,                  // o fundo em arco
    ImgOffcutLeft, ImgOffcutRight, ImgOffcutLeftBack, ImgOffcutRightBack, // as sobras do recorte do arco
    ImgHillFar, ImgHillFarEdge, ImgHillNear, ImgHillNearEdge, ImgHillBack,
    ImgCloudA, ImgCloudAEdge, ImgCloudB, ImgCloudBEdge,
    ImgCover, ImgCoverEdge, ImgPageBack, ImgPageMiddle, ImgPageFront, ImgPageEdge,
    ImgRing0, ImgRing4 = ImgRing0 + 4,
    ImgMark0, ImgMark2 = ImgMark0 + 2,
    ImgStarEdge, ImgStarBack,
    ImgFacet0, ImgFacet9 = ImgFacet0 + 9,
    ImgFace0, ImgFace4 = ImgFace0 + 4,               // olhos, boca, bochechas
    ImgHappy0, ImgHappy1,                            // os olhos fechados de alegria
    ImgLetter0, ImgLetter6 = ImgLetter0 + 6,
    ImgLetterEdge0, ImgLetterEdge6 = ImgLetterEdge0 + 6,
    ImgRule, ImgRuleEdge, ImgRuleTape, ImgRuleDot,   // a régua do progresso
    ImgStrip0, ImgStrip3 = ImgStrip0 + 3,            // tiras e recortes do estouro
    ImgScrap0, ImgScrap1, ImgScrap2,
    ImgGlow,                                         // a luz da luminária na mesa
    kPieces,
};

// De cada peça saem, quando preciso: a silhueta que a escurece (face longe da luz) e as sombras, das mais nítidas às mais
// largas; a "de pé" é nítida no chão e se espalha para o alto.
inline constexpr int kShadowLevels = 3;
inline constexpr int kStandingShadow = 3;
constexpr int pieceOf(int image) { return image < 2 * kPieces ? image % kPieces : (image - 2 * kPieces) / 4; }
constexpr int shadeOf(int image) { return kPieces + image; }
constexpr int shadowOf(int image, int level) { return 2 * kPieces + image * 4 + level; }

// medidas do mundo: a placa, a caixa e os painéis do cenário
inline constexpr double kSlabW = 980, kSlabBack = -250, kSlabFront = 292, kSlabH = 20, kSlabD = kSlabFront - kSlabBack;
inline constexpr double kBoxW = 812, kBoxBack = -190, kBoxFront = 166, kBoxH = 186, kBoard = 4, kBoxD = kBoxFront - kBoxBack;
inline constexpr double kDeck = kSlabH + kBoard + kBoxH; // o tampo da caixa pronta
inline constexpr double kSkyW = 660, kSkyH = 452;

// o caderno, nas medidas do símbolo oficial
inline constexpr double kBookMiddle = 262, kBookBottom = 442;
inline constexpr double kPageLeft = 111, kPageTop = 106, kPageRight = 399, kPageBottom = 423;
inline constexpr double kStarX = 262, kStarY = 271.8;
inline constexpr std::array<double, 5> kRingX = {161, 205, 249, 293, 337};

inline constexpr double kBookScale = 1.20; // unidades do mundo por unidade da logo
// a estrela é uma pirâmide baixa: o centro mais alto que as pontas e os vales (acima da capa, em unidades do mundo)
inline constexpr double kStarTop = 45, kStarTip = 25, kStarValley = 29;
// Um triângulo da estrela: do centro até uma ponta e o vale ao lado. `length`, `foot` e `height` são as medidas verdadeiras
// dele (deitado, com o lado centro-ponta na horizontal), nas unidades da logo.
struct Facet {
    QPointF center, tip, valley;
    double length = 0, foot = 0, height = 0;
};
const std::array<Facet, 10>& starFacets();

// o nome, em cima da frente da caixa
inline constexpr double kLetterScale = 1.34;
int letterCount();
QPointF letterPosition(int k); // onde fica a origem do desenho oficial, em medidas da frente da caixa
QRectF letterBox(int k);       // a letra no desenho oficial (logo-nome.svg)

inline constexpr double kRuleW = 560, kRuleH = 50, kRuleInset = 9;

} // namespace flippad::papercraft::diorama::art
