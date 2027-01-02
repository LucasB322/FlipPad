#pragma once
#include <QImage>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QTransform>

#include <vector>

class QPainter;

namespace flippad::brand {

// A ABERTURA "Montando o ateliê": quatro estilos (SplashStyle, abaixo), todos em PAPEL de verdade — o acabamento do vídeo
// de referência 1000508599 (dez/2026): a tinta da logo vira cartão preto com luz na borda, a folha tem fibras, cada
// peça faz uma sombra macia na de baixo e o caderno, na mesa de papel laranja.
//
//  entrada (kSplashIntro)  cada estilo monta a logo do seu jeito; o nome "FlipPad" e a tira de progresso surgem embaixo.
//  espera                  a logo fica viva (cada estilo com o seu movimento) enquanto o aplicativo carrega. A tira mostra o
//                          progresso REAL: três bolinhas que não avançam enquanto não há o que medir, ou a fração medida.
//  final (kSplashFinale)   só quando o aplicativo está pronto: o gran finale do estilo, terminando exatamente na logo (o
//                          QML vira a abertura inteira como uma página, revelando o Teatro).
//
// Cada peça é pintada UMA vez (as partes da logo oficial, branding/logo-simbolo.svg, e os recortes novos); a animação só
// move as peças (transformações e opacidade). No aplicativo isso vira a cena gráfica (GPU), sem redesenhar nada a cada
// quadro: a abertura antiga pintava a tela inteira com QPainter a cada quadro e, no Android, isso deixava a interface
// sem tempo para montar. A mesma entrada (t, progress, finale) dá sempre a mesma imagem, em qualquer tela.
inline constexpr double kSplashIntro = 1.6;
inline constexpr double kSplashFinale = 1.2;
inline constexpr double kSplashFlipPeriod = 0.55; // esperando: uma folha vira a cada 0,55 s...
inline constexpr double kSplashFlipTime = 0.42;   // ...e leva 0,42 s para virar

// As QUATRO aberturas (dez/2026), todas no acabamento de papel do vídeo de referência (1000508599): cartão preto com
// espessura, folha pautada com fibras, estrela de papel, sombras macias sobre o papel laranja. Todas terminam na logo.
//  Brilho     o vídeo: a logo respira (a estrela balança, a orelha da folha levanta); no final a estrela aperta os
//             olhos, a orelha dobra, um estouro de tiras e estrelinhas de papel sai de trás e a estrela brilha.
//  Folheando  as folhas viram sem parar, como um flipbook, e a estrela pula de folha em folha; no final ela aterrissa.
//  Capa       o caderno chega fechado (capa de cartão preto) e a capa vira em perspectiva; no final a estrela pula.
//  Dobradura  a estrela é montada com triângulos de papel que giram em 3D; esperando, ela gira; no final, estouro.
enum SplashStyle : int { SplashBrilho = 0, SplashFolheando, SplashCapa, SplashDobradura };
inline constexpr int kSplashStyleCount = 4;
QString splashStyleName(int style); // "Brilho", "Folheando", "Capa", "Dobradura"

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
    PieceSlab,       // a espessura do caderno: a capa de trás e as bordas das folhas (embaixo e à direita)
    PieceCorner,     // a orelha da folha (o canto dobrado, embaixo à direita): levanta e dobra
    PieceStarBack,   // o verso da estrela (papel amarelo sem rosto): a estrela girando em 3D
    PieceGlint,      // um raio fino do brilho da estrela
    PieceSparkle,    // um brilhinho de quatro pontas
    PieceCurl,       // o canto da folha enrolando (o verso, grande): o final do Brilho
    PieceRay0,       // as tiras de papel do estouro (amarelo, laranja e creme)
    PieceConfetti0 = PieceRay0 + 3,
};
inline constexpr int kSplashRayKinds = 3;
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
std::vector<SplashSprite> splashSprites(const SplashLayout& layout, double t, double progress, double finale,
                                        int style = SplashBrilho);

// A legenda embaixo da tira: o que está acontecendo, com o número quando ele existe; aparece junto com a tira.
QString splashCaption(double progress);
double splashStripOpacity(double t);

// Um quadro inteiro com QPainter (fundo, peças e legenda): ferramentas, testes e a folha de contatos da marca.
void paintSplash(QPainter& painter, const QSizeF& size, double t, double progress, double finale, int style = SplashBrilho);

} // namespace flippad::brand
