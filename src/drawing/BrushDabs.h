#pragma once
#include <functional>
#include <vector>

#include <QImage>
#include <QRect>

#include "domain/Stroke.h"

namespace flippad {

// Motor de CARIMBOS (dabs). Um traço vira uma sequência de carimbos ao longo dos pontos; cada carimbo pinta uma
// MÁSCARA de cobertura (0..255) do traço, combinada por MÁXIMO; no fim a máscara é composta sobre a célula com a
// opacidade do traço. Assim:
//   - opacidade < 100% não escurece onde o traço passa duas vezes (o máximo não soma);
//   - o resultado não depende da ordem nem de onde a imagem começa: só das coordenadas absolutas do quadro;
//   - ao vivo (aos poucos, amostra por amostra) e ao refazer (tudo de uma vez) produzem os MESMOS pixels.
// Nada aqui usa aleatoriedade: a textura de papel é um ruído determinístico das coordenadas do quadro.

struct Dab {
    double x = 0, y = 0;  // centro, pixels do quadro
    float radius = 1.f;   // pixels
    float alpha = 1.f;    // 0..1 (pressão e variação na opacidade)
    float angle = 0.f;    // radianos
    // Mega Update, Parte 2: forma e textura de cada carimbo (a pressão muda as duas)
    float roundness = -1.f; // < 0 = a do pincel
    float grain = -1.f;     // < 0 = a do pincel
    // Coleção Papercraft: onde o carimbo está no caminho (a lateral do papelão corre ao longo do traço)
    double travelled = 0;   // px desde o começo
    double direction = 0;   // radianos
};

// Caminhada determinística: recebe os pontos em ordem e emite um carimbo a cada `spacing * diâmetro`. Variação,
// dispersão, alinhamento ao caminho, velocidade e afinamento das pontas são sorteados por um hash do primeiro ponto do
// traço e do número do carimbo: ao vivo e ao refazer dão os MESMOS carimbos. `totalLength` (px; < 0 = ainda não se sabe,
// ao vivo) só é usado para afinar o fim.
class DabWalker {
public:
    explicit DabWalker(const BrushSettings& brush, double totalLength = -1.0);
    void add(const StrokePoint& point, const std::function<void(const Dab&)>& out);
    Dab makeDab(double x, double y, float pressure, float tiltX, float tiltY) const;
    static double strokeLength(const QList<StrokePoint>& points);

private:
    Dab dabAt(double x, double y, float pressure, float tiltX, float tiltY, double travelled, double direction);
    BrushSettings brush_;
    bool simple_ = true;     // nenhum parâmetro da Parte 2: o caminho antigo, igual pixel a pixel
    double total_ = -1.0;
    bool hasLast_ = false;
    StrokePoint last_;
    double toNext_ = 0;      // distância até o próximo carimbo, a partir de last_
    double travelled_ = 0;   // comprimento do traço até last_
    double speed_ = -1.0;    // média móvel do comprimento dos trechos (px por amostra)
    quint32 seed_ = 0;
    quint32 index_ = 0;
};

namespace dabs {

// Retângulo de pixels que o carimbo pode tocar.
QRect dabRect(const Dab& dab, const BrushSettings& brush);
// Ruído de papel numa escala (1 = o de sempre).
float paperNoiseScaled(int x, int y, float scale);
// Cobertura (0..1) do carimbo no centro do pixel (px, py) do quadro.
float coverage(const BrushSettings& brush, const Dab& dab, int px, int py);
// Carimba na máscara (Format_Alpha8, origem `maskOrigin` no quadro) combinando por máximo. Devolve a área tocada.
QRect stamp(QImage& mask, QPoint maskOrigin, const BrushSettings& brush, const Dab& dab);
// Todos os carimbos do traço inteiro na máscara (para refazer), mais o preenchimento do Blob. Devolve a área tocada.
QRect stampStroke(QImage& mask, QPoint maskOrigin, const Stroke& stroke);
// Blob Brush: a área fechada pelos pontos vira forma cheia (máximo com o que já está na máscara).
QRect fillBlob(QImage& mask, QPoint maskOrigin, const Stroke& stroke);
// dst[região] = compor(base[região], máscara[região]). Pincel: cor por cima com cobertura * opacidade. Borracha: remove
// alfa na mesma proporção. `base` pode ser a própria `dst` (refazer, no lugar). Região em coordenadas do quadro.
void composite(QImage& dst, QPoint dstOrigin, const QImage& base, QPoint baseOrigin, const QImage& mask, QPoint maskOrigin,
               const QRect& region, const BrushSettings& brush);
// Ruído de papel determinístico (0..1), suave em ~3 px.
float paperNoise(int x, int y);

} // namespace dabs

// MISTURA (smudge): cada carimbo pinta a cor "carregada" sobre os pixels e recolhe um pouco dos pixels sob ele.
// Opera NO LUGAR, só na imagem da célula atual, e nunca fora de `clip` (a área de trabalho).
class Smudger {
public:
    explicit Smudger(const BrushSettings& brush);
    QRect apply(QImage& image, QPoint origin, const QRect& clip, const Dab& dab);

private:
    BrushSettings brush_;
    int reach_ = 1;            // metade do lado do quadrado de "tinta carregada"
    std::vector<float> carry_; // (2*reach+1)^2 x (RGBA pré-multiplicado 0..255 + 1 = posição já tem dado de verdade)
    bool loaded_ = false;
};

} // namespace flippad
