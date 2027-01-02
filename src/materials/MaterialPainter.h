#pragma once
#include <algorithm>
#include <memory>
#include <vector>

#include <QColor>
#include <QHash>
#include <QImage>
#include <QPoint>
#include <QPointF>
#include <QPolygonF>
#include <QRect>

#include "domain/MaterialSettings.h"
#include "materials/Material.h"

namespace flippad::materials {

struct Shade {
    float r = 0, g = 0, b = 0; // 0..255
};

// A SUPERFÍCIE de um material com uma cor e uns ajustes: dá a cor de cada ponto. As coordenadas são relativas ao começo da
// peça (a textura anda junto com ela).
class Surface {
public:
    Surface(const MaterialSettings& settings, const QColor& color);
    bool isValid() const { return tile_ != nullptr; }
    const Material& material() const { return *material_; }
    const MaterialSettings& settings() const { return s_; }
    Shade base() const { return base_; }
    Shade at(double x, double y) const { return tint(base_, x, y); }
    Shade tint(const Shade& color, double x, double y) const; // a mesma superfície sobre outra cor (peças de várias cores)
    Shade pixel(int x, int y) const;                          // = at(x, y), sem contas de vírgula quando dá
    // clareia (v > 0) ou escurece uma cor como a luz faz no papel: o preto também ganha brilho
    static Shade lit(const Shade& c, float v);
    static Shade mix(const Shade& a, const Shade& b, float t);

private:
    Shade shaded(const Shade& color, float tone, float grain, float fiber, float sx, float sy, float cx, float cy) const;
    MaterialSettings s_;
    const Material* material_ = nullptr;
    std::shared_ptr<const Tile> tile_;
    Shade base_;
    double cos_ = 1, sin_ = 0, inv_ = 1, ox_ = 0, oy_ = 0;
    bool straight_ = true; // sem giro nem escala: lê o ladrilho direto
};

// Uma folha inteira do material (amostras da biblioteca, peças da abertura).
QImage sheet(const MaterialSettings& settings, const QColor& color, QSize size, QPointF from = {});

// O CAMPO de um traço: em cada ponto, a distância até a borda (positiva dentro, negativa fora). Dele saem a borda (lisa,
// rasgada, em camadas), a quina, a lateral e a sombra, sem desfocar nem procurar contornos: tudo é consulta a pontos
// vizinhos. Os carimbos ficam com o MAIOR valor: a ordem e os pedaços em que o traço chega não mudam nada.
class StrokeField {
public:
    static constexpr int kTile = 128;               // guardado em ladrilhos, criados só onde o traço passa
    static constexpr float kDepthUnit = 1.f / 64.f; // px (até 512: o pincel vai a 1000 px de espessura)
    static constexpr float kAlongUnit = 1.f / 8.f;
    static constexpr qint16 kEmpty = -32768;
    // Por onde o traço passou: só a lateral do papelão (que corre ao longo dele) precisa saber.
    struct Trail {
        quint16 along = 0;  // caminho percorrido até aqui (dá a volta)
        qint16 across = 0;  // desvio para o lado do caminho
        quint16 radius = 0; // raio do carimbo que venceu
    };
    explicit StrokeField(bool withTrail = false) : trail_(withTrail) {}

    // Um carimbo: disco (ou, achatado, uma tira de pontas redondas; ou quadrado) de raio `radius`. `reach`: até onde, fora dele, a distância interessa.
    struct Disc {
        double x = 0, y = 0;
        float radius = 1, angle = 0, roundness = 1;
        bool square = false;
        double travelled = 0, direction = 0;
    };
    QRect stamp(const Disc& disc, float reach); // área tocada
    // A forma fechada pelo caminho vira peça cheia (Recorte): a distância é medida de novo a partir da borda da união.
    // `radius`: o maior raio dos carimbos do caminho (a borda da união fica essa distância para fora do contorno).
    QRect fillShape(const QPolygonF& outline, float radius, float reach);
    // as distâncias de uma área, em linhas de `area.width()`
    void copyDepths(const QRect& area, std::vector<qint16>* out) const;
    Trail trailAt(int x, int y) const;
    QRect touched(int tx, int ty) const; // a parte do ladrilho onde algum carimbo chegou (vazia: nenhuma)
    bool isEmpty() const { return tiles_.isEmpty(); }
    void clear() { tiles_.clear(); }
    int tileCount() const { return int(tiles_.size()); }

private:
    struct Part {
        std::vector<qint16> depth;
        std::vector<Trail> trail; // vazio se ninguém precisa
        int left = kTile, top = kTile, right = -1, bottom = -1;
        void touch(int x0, int x1, int y)
        {
            left = std::min(left, x0);
            right = std::max(right, x1);
            top = std::min(top, y);
            bottom = std::max(bottom, y);
        }
    };
    Part& writable(int tx, int ty);
    QHash<quint64, Part> tiles_;
    bool trail_ = false;
};

// Tudo o que a pintura de um traço de material precisa saber, já com as contas que não mudam de ponto para ponto.
class Piece {
public:
    // `width`: a espessura do pincel; `anchor`: o primeiro ponto do traço
    Piece(const MaterialSettings& settings, const QColor& color, float width, QPointF anchor, float opacity, bool erase);
    bool isValid() const { return surface_.isValid(); }
    bool needsTrail() const { return surface_.isValid() && surface_.material().edge == EdgeKind::Section; }
    // até onde, fora da borda dos carimbos, esta peça pinta (lateral, sombra e rugosidade)
    static float reach(const MaterialSettings& settings, float width);
    float reach() const { return reach_; }
    // destino[região] = a peça por cima de fundo[região] (que pode ser o próprio destino). Só depende do campo, dos ajustes
    // e das coordenadas: ao vivo (aos poucos) e ao refazer (de uma vez) dão os mesmos pixels.
    void compose(QImage& dst, QPoint dstOrigin, const QImage& base, QPoint baseOrigin, const StrokeField& field, const QRect& region) const;

private:
    struct Metrics {
        float edge = 0, thickness = 0, lift = 0, blur = 0, shadow = 0, wide = 1;
    };
    static Metrics measure(const Material& m, const MaterialSettings& s, float width);
    struct Canvas { // de onde se lê e onde se escreve, em coordenadas do quadro
        uchar* out = nullptr;
        const uchar* in = nullptr;
        qsizetype outStride = 0, inStride = 0;
        QPoint outOrigin;
        QRect inRect;
        bool inPlace = false;
        struct Row { // uma linha, já com o x do quadro
            QRgb* out = nullptr;
            const QRgb* in = nullptr;
            int first = 0, last = -1; // onde há fundo
            QRgb under(int x) const { return x >= first && x <= last ? in[x] : 0u; }
        };
        Row row(int y) const
        {
            Row r;
            r.out = reinterpret_cast<QRgb*>(out + (y - outOrigin.y()) * outStride) - outOrigin.x();
            if (y >= inRect.top() && y <= inRect.bottom()) {
                r.in = reinterpret_cast<const QRgb*>(in + (y - inRect.top()) * inStride) - inRect.left();
                r.first = inRect.left();
                r.last = inRect.right();
            }
            return r;
        }
    };
    void composePart(const Canvas& canvas, const StrokeField& field, const QRect& area) const;
    // Um deslocamento fixo dentro da grade de distâncias: a média dos quatro vizinhos, com os pesos já prontos. A parte
    // inteira e a fração saem do deslocamento sozinho, nunca da posição: o arredondamento é o mesmo em qualquer pedaço da
    // tela, e ao vivo == refazer.
    struct Shift {
        int step = 0;
        float fx = 0, fy = 0;
        Shift() = default;
        Shift(float dx, float dy, int stride);
        float of(const float* at, int stride) const
        {
            const float *r0 = at + step, *r1 = r0 + stride;
            const float a = r0[0] + (r0[1] - r0[0]) * fx, b = r1[0] + (r1[1] - r1[0]) * fx;
            return a + (b - a) * fy;
        }
    };
    struct Look { // o que não muda de um ponto para outro, já resolvido
        const Material& mat;
        const MaterialSettings& s;
        Shade core;
        int layers = 1;
        float layerStep = 0;
        float drop = 0; // a sombra de uma camada na de baixo
        Shift dropShift;
    };
    Shade faceAt(const Look& look, const StrokeField& field, int x, int y, float e, const float* around, int stride) const;
    Surface surface_;
    std::shared_ptr<const Tile> noise_;
    Metrics m_;
    float reach_ = 0, width_ = 1, opacity_ = 1;
    QPointF anchor_;
    int noiseX_ = 0, noiseY_ = 0;
    bool erase_ = false;
};

} // namespace flippad::materials
