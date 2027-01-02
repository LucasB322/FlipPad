import QtQuick

// O FUNDO SÓLIDO de uma peça (janela, menu, barra): segura os toques, a roda e o cursor que caem nos espaços vazios dela.
// Sem isto eles passariam para o que está embaixo: um toque no vão entre dois botões desenhava no Stage. Fica atrás dos
// botões da peça (o que é tocado de verdade recebe primeiro).
MouseArea {
    acceptedButtons: Qt.AllButtons
    hoverEnabled: true
    cursorShape: Qt.ArrowCursor
    onWheel: (wheel) => { wheel.accepted = true }
}
