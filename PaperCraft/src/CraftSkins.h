#pragma once
#include <QColor>
#include <QImage>
#include <QMargins>
#include <QPainter>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <memory>

// AS PEÇAS DE PAPERCRAFT POR MOLDES (versão PaperCraft, dez/2026).
//
// O protótipo pintava cada peça inteira a cada mudança de tamanho: a capa do caderno custava 99 ms no computador e 357 ms
// na densidade de um celular — arrastar a divisão entre o Stage e a timeline travaria. Aqui cada estilo de peça (material,
// cor, espessura, raio, altura...) é pintado UMA vez num molde pequeno, guardado, e a peça de qualquer tamanho é montada
// com ele: cantos fixos e bordas repetidas sem emenda (o recorte irregular e a onda do papelão são periódicos), com a
// textura do material por baixo. Mudar de tamanho ou apertar um botão é só copiar pedaços.
//
// A convenção de câmera e luz é a do protótipo aprovado: a câmera olha de cima e um pouco da frente e da direita (1 px de
// espessura aparece como 0,3 px para a direita e 0,85 px para baixo) e a luz vem do alto à esquerda.
namespace flippad::papercraft {

inline constexpr double kWallX = 0.30, kWallY = 0.85;   // a parede, na tela, por px de espessura
inline constexpr double kThrowX = 0.30, kThrowY = 0.45; // a sombra, na tela, por px de altura

enum class Material { Kraft, Card, Sheet, Wood }; // papelão ondulado, cartolina, folhas empilhadas, madeira clara

struct SlabStyle {
    Material material = Material::Card;
    QColor face;              // inválida = a do material
    QColor side;              // a parede (inválida = derivada da face)
    QColor floor;             // bandeja: o fundo rebaixado (inválida ou transparente = moldura aberta)
    QColor accent;            // fio colorido na borda da face (seleção); inválida = sem
    double accentWidth = 0;
    double thickness = 4;     // px
    double elevation = 0;     // px acima do que está embaixo (sombra mais longe e mais macia)
    double radius = 10;
    double roughness = -1;    // irregularidade do recorte (-1 = a do material)
    double recess = 0;        // > 0: bandeja ou moldura, com paredes de dentro
    double rim = 10;          // largura da borda da bandeja
    double shadow = 1.0;      // força da sombra (0 = nenhuma)
    int sheets = 3;           // folhas na pilha (Material::Sheet)
    int variant = 0;          // desenho do recorte e fase da textura (peças vizinhas não ficam iguais)
    bool shadowOnly = false; // só a sombra (a peça erguida: o QML move e esmaece esta sombra na GPU)
};

// Quanto a parede e a sombra saem para fora da face (px lógicos): a face fica exatamente no lugar do layout.
QMarginsF slabMargins(const SlabStyle& style);

// Pinta a peça com a face em `face` (coordenadas do pintor). `press` 0..1: a face afunda ao longo da parede.
// `scale` = densidade da tela (px do aparelho por px lógico); o pintor deve ter só escala e deslocamento.
void paintSlab(QPainter* painter, const QRectF& face, const SlabStyle& style, double press, double scale);

// Até onde vão os cantos da peça (px do aparelho): dali em diante as bordas são iguais e o meio pode esticar.
int slabCorner(const SlabStyle& style, double scale);

// Prepara em segundo plano o molde (e as texturas) que uma peça com esta face vai usar. Os painéis fechados e o editor
// atrás da abertura pedem os seus assim que têm tamanho: quando aparecem, é só montar. Volta na hora; pedir de novo o que
// já existe ou já está na fila não faz nada.
void warmSlab(QSizeF face, const SlabStyle& style, double scale);
void finishWarming(); // espera a fila acabar (testes e medições)

// Quanto a face anda ao ser apertada (o conteúdo da peça acompanha).
QPointF pressOffset(const SlabStyle& style, double press);

// A cor da face que vale para este estilo (a do material quando não foi escolhida).
QColor faceColor(const SlabStyle& style);
Material materialFromName(const QString& name); // "papelao", "cartolina", "folha", "madeira"

// A textura do material tingida com `color`, repetível sem emenda, na densidade pedida (guardada).
QImage materialTexture(Material material, const QColor& color, double scale);

// Moldes guardados (testes e medições).
int cachedSkins();
void clearSkins();

} // namespace flippad::papercraft
