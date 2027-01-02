import QtQuick
import FlipPad 1.0

// "Trabalhando…" com a cara do ateliê (dez/2026): a estrela da logo dá pulinhos de papel recortado (agacha, estica,
// sobe, amassa ao cair) sobre a própria sombra. Usado onde o FlipPad espera algo de verdade: salvar/abrir, os sons
// iniciais da biblioteca, miniaturas. Não indica progresso (quem tem número mostra o número). "Reduzir animações":
// a estrela fica parada.
Item {
    id: root
    property real size: 44
    property bool running: visible
    readonly property bool animated: !gestures.reduceMotion
    property real lift: 0 // 0 = no chão, 1 = no alto do pulo
    implicitWidth: size
    implicitHeight: size * 1.3

    Rectangle { // a sombra encolhe quando a estrela sobe
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.height - height
        width: root.size * 0.62 * (1 - root.lift * 0.4)
        height: Math.max(3, root.size * 0.12)
        radius: height / 2
        color: Qt.rgba(0.35, 0.2, 0.05, 0.22 * (1 - root.lift * 0.5))
    }
    Item {
        id: star
        width: root.size
        height: root.size
        x: (root.width - width) / 2
        y: root.height - height - root.size * 0.08 - root.lift * root.size * 0.28
        transformOrigin: Item.Bottom
        FlipIcon { anchors.fill: parent; name: "starFilled"; size: root.size; color: "#FFD23F" }
        FlipIcon { anchors.fill: parent; name: "star"; size: root.size; color: "#2A2F45" }
    }

    SequentialAnimation {
        running: root.running && root.animated
        loops: Animation.Infinite
        ParallelAnimation { // agacha (antecipação)
            NumberAnimation { target: star; property: "scale"; to: 0.9; duration: 130; easing.type: Easing.OutQuad }
            NumberAnimation { target: star; property: "rotation"; to: -6; duration: 130 }
        }
        ParallelAnimation { // estica e sobe
            NumberAnimation { target: root; property: "lift"; to: 1; duration: 260; easing.type: Easing.OutQuad }
            NumberAnimation { target: star; property: "scale"; to: 1.06; duration: 160 }
            NumberAnimation { target: star; property: "rotation"; to: 8; duration: 260 }
        }
        ParallelAnimation { // cai
            NumberAnimation { target: root; property: "lift"; to: 0; duration: 240; easing.type: Easing.InQuad }
            NumberAnimation { target: star; property: "rotation"; to: 0; duration: 240 }
        }
        NumberAnimation { target: star; property: "scale"; to: 0.88; duration: 70 } // amassa ao tocar o papel
        NumberAnimation { target: star; property: "scale"; to: 1; duration: 140; easing.type: Easing.OutBack }
        PauseAnimation { duration: 160 }
    }
}
