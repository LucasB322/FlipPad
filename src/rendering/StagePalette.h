#pragma once
#include <QColor>

namespace flippad {

// Cores da vista do Stage no ATELIÊ: o quadro emoldurado fica sobre uma folha grande de papel (o Backstage), que fica
// sobre o papelão kraft da mesa (além da área de trabalho). Dez/2026, as imagens de referência: a moldura é PAPELÃO
// GROSSO (kraft, com fibras e o corte em bisel), não madeira com filetes escuros. Funções, não globais.
inline QColor backstageColor() { return QColor(0xF3, 0xE8, 0xD3); }          // papel creme do Backstage
inline QColor backstageVeilColor() { return QColor(0xF3, 0xE8, 0xD3, 150); } // véu sobre o desenho fora do quadro
inline QColor tableLightColor() { return QColor(0xD8, 0xBC, 0x93); }         // mesa: papelão kraft
inline QColor tableDarkColor() { return QColor(0xBD, 0x9A, 0x6D); }          // (fibras)
inline QColor workspaceEdgeColor() { return QColor(0xA8, 0x8A, 0x63); }      // borda do papel quando ele é maior que o quadro
inline QColor frameLightColor() { return QColor(0xCD, 0xA8, 0x7D); }         // moldura: papelão kraft...
inline QColor frameDarkColor() { return QColor(0xB8, 0x92, 0x66); }          // ...e as fibras
inline QColor frameEdgeColor() { return QColor(0x8F, 0x6D, 0x48); }          // o corte do papelão (bisel por dentro)
inline QColor frameShadowColor() { return QColor(0x3A, 0x26, 0x10, 46); }    // sombra do quadro sobre o papel
constexpr double kFrameWidthPx = 13.0;                                       // largura da moldura na tela (não muda com o zoom)

} // namespace flippad
