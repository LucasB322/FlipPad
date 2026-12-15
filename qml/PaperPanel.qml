import QtQuick
import FlipPad 1.0

// Fundo dos painéis no ateliê: uma folha de papel com fibras leves, contorno a lápis e sombra curta sobre a mesa.
// Fica atrás do conteúdo (z: -1) e ocupa o painel inteiro.
PaperCard {
    readonly property Theme theme: Theme {}
    anchors.fill: parent
    z: -1
    color: theme.panel
    edgeColor: theme.panelEdge
    edgeWidth: 1.8
    radius: 16
    wobble: 1.0
    shadow: 2.5
    textured: true
}
