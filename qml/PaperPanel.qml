import QtQuick
import FlipPad 1.0

// Fundo dos painéis no ateliê: uma placa de papel creme com fibras leves, o fio do papel na borda, luz em cima, a
// espessura embaixo e sombra macia na mesa (as imagens de referência, dez/2026). Fica atrás do conteúdo (z: -1).
PaperCard {
    readonly property Theme theme: Theme {}
    anchors.fill: parent
    z: -1
    color: theme.panel
    edgeColor: theme.panelEdge
    edgeWidth: 1.0
    radius: 14
    wobble: 0
    shadow: 4
    thickness: 3
    highlight: true
    textured: true
}
