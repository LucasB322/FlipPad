#pragma once
#include <QColor>

namespace flippad {

// Cores da vista do Stage no ATELIÊ (V.3 redesign): o quadro emoldurado fica sobre uma folha grande de papel (o
// Backstage), que fica sobre a mesa de madeira (além da área de trabalho). Funções, não globais.
inline QColor backstageColor() { return QColor(0xF1, 0xE8, 0xD2); }          // papel de rascunho do Backstage
inline QColor backstageVeilColor() { return QColor(0xF1, 0xE8, 0xD2, 150); } // véu sobre o desenho fora do quadro
inline QColor tableLightColor() { return QColor(0xD9, 0xB9, 0x8E); }         // mesa: madeira clara...
inline QColor tableDarkColor() { return QColor(0xB0, 0x82, 0x51); }          // ...e os veios
inline QColor workspaceEdgeColor() { return QColor(0x9C, 0x7E, 0x55); }      // borda do papel quando ele é maior que o quadro
inline QColor frameLightColor() { return QColor(0xEC, 0xD2, 0xA6); }         // moldura: madeira clara...
inline QColor frameDarkColor() { return QColor(0xC8, 0x9E, 0x66); }          // ...com veios
inline QColor frameEdgeColor() { return QColor(0x7A, 0x55, 0x2E); }          // filetes da moldura
inline QColor frameShadowColor() { return QColor(0x3A, 0x26, 0x10, 46); }    // sombra do quadro sobre o papel
constexpr double kFrameWidthPx = 11.0;                                       // largura da moldura na tela (não muda com o zoom)

} // namespace flippad
