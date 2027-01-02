#pragma once
#include <functional>
#include <memory>
#include <vector>

#include <QtGlobal>

namespace flippad::materials {

// A SUPERFÍCIE de um material (papel, papelão, cartolina...) num ladrilho de 512 x 512 px que se repete sem emenda.
//
// O ladrilho não tem cor: diz, em cada ponto, quanto a cor clareia ou escurece (tom), o grão fino, as fibras e para onde a
// superfície se inclina. A luz é calculada na hora de pintar: girar a textura gira o desenho dela, mas a luz continua
// vindo do alto à esquerda, como no resto do FlipPad.
struct Texel {
    qint8 tone = 0;   // manchas largas: -127 escurece, 127 clareia
    qint8 grain = 0;  // grão fino, ponto a ponto
    qint8 fiber = 0;  // fibras e ciscos (claros ou escuros)
    qint8 slopeX = 0; // relevo do próprio material (ondas do papelão, grão grosso)
    qint8 slopeY = 0;
    qint8 creaseX = 0; // dobras, vincos e amassados (com controle próprio)
    qint8 creaseY = 0;
    qint8 spare = 0;
};
static_assert(sizeof(Texel) == 8);

struct Tile {
    static constexpr int kSide = 512;
    static constexpr int kMask = kSide - 1;
    std::vector<Texel> texels;
    const Texel& at(int x, int y) const { return texels[size_t(y & kMask) * kSide + size_t(x & kMask)]; }
};

// Sorteio determinístico: a mesma semente dá o mesmo ladrilho em qualquer aparelho.
class Rng {
public:
    explicit Rng(quint32 seed) : state_(seed * 2654435761u + 0x9e3779b9u) {}
    quint32 next();
    double unit() { return next() / 4294967296.0; }             // 0..1
    double range(double a, double b) { return a + (b - a) * unit(); }

private:
    quint32 state_;
};

// Monta um ladrilho por camadas. Tudo aqui é PERIÓDICO: o que sai por um lado entra pelo outro.
class TileBuilder {
public:
    using Field = std::vector<float>;
    static constexpr int n = Tile::kSide;
    explicit TileBuilder(quint32 seed);

    Field tone, grain, fiber, height;    // altura: vira a inclinação do relevo
    Field creaseX, creaseY;              // inclinação direta (faces planas do papel amassado)
    Field creaseHeight;                  // e a que vem de uma altura (vincos, dobras)
    Rng rng;

    // ruído suave com manchas de ~`cell` px, somado ao campo (-1..1 x amplitude)
    void noise(Field& f, double cell, double amplitude);
    // manchas mais compridas num sentido (veios, nervuras): células de cellX por cellY px
    void noise(Field& f, double cellX, double cellY, double amplitude);
    // cristas finas e irregulares (rugas): 1 - |ruído|, afiadas por `sharp` e entortadas por `warp` px (sem isso elas
    // seguiriam a grade do ruído, só na horizontal e na vertical)
    void ridges(Field& f, double cell, double amplitude, double sharp, double warp);
    // ruído ponto a ponto
    void speckle(Field& f, double amplitude);
    // fibras: tracinhos curvos; `dark` = fração das escuras; `spread` = quanto fogem da horizontal (1 = qualquer direção)
    void fibers(Field& f, int count, double minLength, double maxLength, double width, double amplitude, double dark, double spread);
    // ondas regulares do papelão (de cima a baixo, `waves` por ladrilho)
    void flutes(Field& f, int waves, double amplitude, double wobble);
    // papel amassado: faces planas de ~`cell` px, cada uma inclinada para um lado, com a quina marcada no tom
    void facets(double cell, double slope, double edgeTone, double warp);
    // vincos: linhas marcadas (fundas se `depth` < 0), quase retas, de um lado ao outro
    void pressedLines(int count, double width, double depth, double minLength, double maxLength, double toneAlong);
    // dobras em grade: `across` colunas e `down` linhas, ora para cima, ora para baixo; o papel gasta na quina
    // `ridge`: a altura da linha da dobra em si. (números pares: a emenda fecha)
    void foldGrid(int across, int down, double slope, double softness, double wear, double ridge);

    // junta as camadas; `reliefGain` e `creaseGain` levam a diferença de altura à inclinação
    std::shared_ptr<const Tile> finish(double reliefGain, double creaseGain) const;

private:
    size_t at(int x, int y) const { return size_t(y & Tile::kMask) * n + size_t(x & Tile::kMask); }
    void stampLine(Field& f, double x0, double y0, double x1, double y1, double bend, double width, float value, bool profile);
    quint32 salt();
};

} // namespace flippad::materials
