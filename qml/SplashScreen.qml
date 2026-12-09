import QtQuick
import FlipPad 1.0

// ABERTURA (V.3): uma das cinco cenas, sorteada pelo AppShell sem repetir a anterior, desenhada em C++ (SplashScene).
// Aqui só o relógio da animação e o toque para pular. O indicador de progresso da cena é o carregamento REAL
// (shell.splashProgress): indeterminado enquanto a interface é montada, depois a fração de miniaturas prontas.
// "Reduzir animações" (preferências de gestos) ou a abertura desligada: mostra só o quadro final, com a logo.
Item {
    id: root
    objectName: "splashScreen"
    readonly property bool animate: shell.splashEnabled && !gestures.reduceMotion

    SplashScene {
        id: scene
        objectName: "splashScene"
        anchors.fill: parent
        scene: shell.splashScene
        progress: shell.splashProgress
        time: root.animate ? 0 : shell.splashDuration
        NumberAnimation on time {
            running: root.visible && root.animate
            from: 0
            to: shell.splashDuration
            duration: shell.splashDuration * 1000
            onFinished: shell.splashFinished()
        }
    }
    Text {
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 18
        anchors.horizontalCenter: parent.horizontalCenter
        visible: shell.interfaceReady
        text: "Toque para começar"
        font.pixelSize: 13
        color: shell.splashScene === 2 || shell.splashScene === 4 ? "#FFF9EC" : "#7A6F5E"
        opacity: 0.8
    }
    TapHandler { onTapped: shell.splashFinished() } // pula assim que a interface estiver pronta
}
