#pragma once
#include <QImage>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QTransform>

#include <vector>

class QPainter;

namespace flippad::brand {

// A ABERTURA "Montando o ateliê" (dez/2026, a partir dos quatro vídeos de referência), em papel recortado:
//
//  entrada (kSplashIntro)  o caderno fechado, de capa escura, cai na mesa de papel laranja e assenta; a capa vira para
//                          cima por cima da espiral; triângulos de papel amarelo voam e montam a estrela (origami); o
//                          rosto aparece; o nome "FlipPad 3D" e a tira de progresso surgem embaixo.
//  espera                  o caderno vira um FLIPBOOK: a cada kSplashFlipPeriod uma folha vira para cima e a de baixo
//                          traz a estrela no quadro seguinte de um pulinho (squash & stretch). A tira mostra o progresso
//                          REAL: três bolinhas que não avançam enquanto não há o que medir, ou a fração medida.
//  final (kSplashFinale)   só quando o aplicativo está pronto: a folha que estava virando termina, a estrela pula e aperta
//                          os olhos "^ ^", as folhas de trás e as marcas de movimento completam a logo, o confete estoura
//                          (o QML vira a abertura inteira como uma página, revelando o Teatro).
//
// Cada peça é pintada UMA vez (as partes da logo oficial, branding/logo-simbolo.svg, e os recortes novos); a animação só
// move as peças (transformações e opacidade). No aplicativo isso vira a cena gráfica (GPU), sem redesenhar nada a cada
// quadro: a abertura antiga pintava a tela inteira com QPainter a cada quadro e, no Android, isso deixava a interface
// sem tempo para montar. A mesma entrada (t, progress, finale) dá sempre a mesma imagem, em qualquer tela.
inline constexpr double kSplashIntro = 1.6;
inline constexpr double kSplashFinale = 1.2;
inline constexpr double kSplashFlipPeriod = 0.55; // esperando: uma folha vira a cada 0,55 s...
inline constexpr double kSplashFlipTime = 0.42;   // ...e leva 0,42 s para virar

// As peças (índices das imagens). Confete: kSplashConfettiKinds peças a partir de Confetti0.
enum SplashPiece : int {
    PieceShadow,
    PiecePages,      // as folhas de trás (grupo "paginas")
    PieceCover,      // a capa escura do caderno fechado (silhueta da folha)
    PieceCoverBack,  // o lado de dentro da capa (quando ela passa por cima da espiral)
    PieceSheet,      // a folha pautada (grupos "folha" + "linhas")
    PiecePageBack,   // o verso de uma folha virada
    PieceSpiral,
    PieceMotion,     // as marcas de movimento
    PieceStar,       // a estrela (grupo "estrela")
    PieceFace,       // o rosto (grupo "rosto")
    PieceFaceHappy,  // o rosto de olhos fechados "^ ^" (final)
    PieceName,       // o nome (logo-nome.svg)
    PieceTriangleLight,
    PieceTriangleDark,
    PieceStripBack,
    PieceStripFill,
    PieceDot,
    PieceConfetti0,
};
inline constexpr int kSplashConfettiKinds = 15; // 3 formatos x 5 cores
inline constexpr int kSplashPieceCount = PieceConfetti0 + kSplashConfettiKinds;

// Onde ficam as partes fixas em qualquer tela: o caderno (`stage`), o nome, a tira de progresso e a legenda.
struct SplashLayout {
    QRectF stage;
    QRectF name;
    QRectF bar;
    QRectF caption;
};
SplashLayout splashLayout(const QSizeF& size);

// A posição de repouso de uma peça (px da tela) e a imagem dela, pintada uma vez (com a densidade de pixels da tela).
QRectF splashPieceRect(int piece, const SplashLayout& layout);
QImage renderSplashPiece(int piece, const SplashLayout& layout, qreal devicePixelRatio = 1.0);

// Um quadro da abertura: as peças visíveis, de trás para a frente. `transform` leva a peça da posição de repouso para a
// tela (pode ter perspectiva: as folhas que viram).
struct SplashSprite {
    int piece = 0;
    QTransform transform;
    double opacity = 1.0;
};
std::vector<SplashSprite> splashSprites(const SplashLayout& layout, double t, double progress, double finale);

// A legenda embaixo da tira: o que está acontecendo, com o número quando ele existe; aparece junto com a tira.
QString splashCaption(double progress);
double splashStripOpacity(double t);

// Um quadro inteiro com QPainter (fundo, peças e legenda): ferramentas, testes e a folha de contatos da marca.
void paintSplash(QPainter& painter, const QSizeF& size, double t, double progress, double finale);

} // namespace flippad::brand
