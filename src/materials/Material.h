#pragma once
#include <functional>
#include <memory>

#include <QColor>
#include <QList>
#include <QString>

#include "domain/MaterialSettings.h"
#include "materials/MaterialTile.h"

namespace flippad::materials {

// O que a borda da peça mostra.
enum class EdgeKind : quint8 {
    Cut,        // recorte limpo: a quina clara e a lateral da espessura
    Torn,       // rasgado: o miolo do papel aparece numa faixa irregular
    Corrugated, // papelão: a lateral mostra capa, onda e capa
    Section,    // o traço é a própria lateral do papelão: as ondas correm ao longo dele
    Layered,    // camadas empilhadas, cada uma um pouco para dentro da de baixo
};

// Os controles de MaterialSettings que fazem sentido para um material: a interface mostra só estes.
enum Control : quint32 {
    ControlTexture = 1u << 0,
    ControlGrain = 1u << 1,
    ControlFibers = 1u << 2,
    ControlScale = 1u << 3,
    ControlAngle = 1u << 4,
    ControlEdge = 1u << 5,
    ControlCrease = 1u << 6,
    ControlRelief = 1u << 7,
    ControlShadow = 1u << 8,
    ControlVariation = 1u << 9,
    ControlLayers = 1u << 10,
};

// A RECEITA de um material. O registro abaixo é a única porta: para acrescentar madeira, tecido, couro ou argila basta
// escrever a superfície (build) e a ficha (o resto) e chamar add(). O motor de desenho, os projetos, as miniaturas, a
// biblioteca de pincéis e a exportação não mudam.
//
// O id leva a versão do desenho ("@1"): se um dia a superfície mudar, a nova ganha "@2" e a "@1" continua existindo, para
// os projetos já feitos continuarem iguais.
struct Material {
    QString id;
    QString name;        // "Papelão ondulado"
    QString family;      // "Papel", "Papelão", "Cartolina", "Papel amassado"
    QString description; // o que ele imita, numa frase
    QColor natural;      // a cor de fábrica do material (sugerida ao escolher o pincel)
    quint32 controls = 0;
    MaterialSettings defaults;
    std::function<void(TileBuilder&)> build; // desenha a superfície
    double reliefGain = 1.0;                 // altura -> inclinação
    double creaseGain = 1.0;
    // a peça
    EdgeKind edge = EdgeKind::Cut;
    double edgeReach = 1.2;  // px: quanto a borda sai do lugar com a rugosidade no máximo
    double thickness = 3.0;  // px da lateral com o relevo no máximo (pincel largo)
    double translucent = 0;  // 0..1: deixa ver um pouco do que está embaixo (papel fino)
    double wallShade = 0.68; // a lateral, em relação à cor da face
    bool thickCore = false;  // o miolo é pardo, de papelão (senão, a polpa clara do papel)
    bool solid = false;      // peça inteira: espessura e sombra não diminuem com o pincel fino (Recorte)
    // o pincel que o desenha: a predefinição da biblioteca sai daqui (brushes/BrushCollections)
    struct Handling {
        float size = 46.f;       // px
        float spacing = 0.09f;   // entre carimbos, em fração do diâmetro (a borda ondula menos de 0,1 px)
        float pressure = 0.15f;  // quanto a pressão afina
        float steady = 0.2f;     // suavização: a tesoura não treme
        bool strip = false;      // tira de pontas retas, que segue o caminho (senão, pontas redondas)
        bool closed = false;     // o que o caminho fecha vira peça cheia
    } brush;
};

// Registro global, seguro entre linhas de execução. Os materiais de papel entram sozinhos no primeiro uso.
const Material* find(const QString& id);
QList<const Material*> all();
bool add(Material material); // false: id repetido ou incompleto
// A superfície do material, desenhada na primeira vez que alguém pede e guardada.
std::shared_ptr<const Tile> tile(const Material& material);
// O ruído das bordas (um só para todos): -1..1 em cada ponto, com ondulação larga e tremor fino.
std::shared_ptr<const Tile> edgeNoise();

// Os 16 materiais de papel da coleção Papercraft (PaperMaterials.cpp).
QList<Material> paperMaterials();

} // namespace flippad::materials
