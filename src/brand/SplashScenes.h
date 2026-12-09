#pragma once
#include <QRectF>
#include <QSizeF>
#include <QString>

class QPainter;

namespace flippad::brand {

// As CINCO aberturas do FlipPad 3D (V.3): pequenas cenas 2D desenhadas à mão, todas com a logo oficial (os SVGs de
// branding/), o nome "FlipPad 3D" embaixo dela e um indicador de progresso no estilo da cena.
//
// São desenhadas por código a cada quadro (nada de vídeo ou imagens pesadas): a cena é uma função do TEMPO, então o
// mesmo t sempre dá a mesma imagem (testável), e qualquer tamanho/proporção de tela funciona.
//
// progress: 0..1 quando o carregamento é MEDIDO (avança de verdade); valor negativo = não dá para medir, e o
// indicador mostra uma animação indeterminada (nunca finge que avança).
inline constexpr int kSplashSceneCount = 5;

struct SplashSceneInfo {
    const char* id;     // "estrela", "flipbook", "espaco", "paleta", "pixel"
    const char* name;   // nome em português
    double duration;    // segundos (no máximo 5)
};
const SplashSceneInfo& splashSceneInfo(int scene);

void paintSplash(QPainter& painter, const QSizeF& size, int scene, double t, double progress);

// Onde ficam as partes fixas em qualquer tela: a cena e o símbolo (`stage`), o nome embaixo e o indicador de progresso.
struct SplashLayout {
    QRectF stage;
    QRectF name;
    QRectF bar;
};
SplashLayout splashLayout(const QSizeF& size);

// Sorteio da abertura: qualquer uma das cinco, menos a da última vez (quando há mais de uma).
int pickSplashScene(int last, quint32 random);

} // namespace flippad::brand
