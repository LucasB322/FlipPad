import QtQuick
import QtQuick.Layouts

// Reprodução: voltar ao início, tocar/pausar, tocar do início, navegar entre quadros, tira de folhear "n / N" (arrastar
// vira as páginas) e FPS.
// Em telas estreitas o controle de FPS passa para uma segunda linha.
GridLayout {
    id: root
    readonly property Theme theme: Theme {}
    // Definido por quem usa (largura da JANELA): se dependesse da largura deste próprio layout, ele
    // poderia ficar preso no modo estreito, pois um layout de uma coluna não consegue crescer.
    property bool narrow: false
    property int buttonHeight: 52 // celular deitado: botões mais baixos (o Stage precisa da altura)

    columns: narrow ? 1 : 2
    rowSpacing: 6
    columnSpacing: 10

    RowLayout {
        Layout.fillWidth: true
        spacing: 8

        FlipButton { implicitHeight: root.buttonHeight; objectName: "rewindButton"; visible: !root.narrow; icon: "rewind"; onClicked: editor.rewind() }
        FlipButton {
            implicitHeight: root.buttonHeight
            objectName: "playButton"
            primary: true
            icon: editor.playing ? "pause" : "play"
            implicitWidth: root.narrow ? 56 : 68
            onClicked: editor.togglePlayback()
        }
        FlipButton { implicitHeight: root.buttonHeight; objectName: "playFromStartButton"; implicitWidth: root.narrow ? 44 : 52; icon: "replay"; onClicked: timeline.playFromStart() }
        FlipButton {
            implicitHeight: root.buttonHeight
            objectName: "previousFrameButton"
            implicitWidth: root.narrow ? 44 : 52
            icon: "chevronLeft"
            enabled: editor.currentIndex > 0
            onClicked: editor.previousFrame()
        }
        FlipStrip { objectName: "flipStrip"; compact: root.narrow }
        FlipButton {
            implicitHeight: root.buttonHeight
            objectName: "nextFrameButton"
            implicitWidth: root.narrow ? 44 : 52
            icon: "chevronRight"
            enabled: editor.currentIndex < editor.frameCount - 1
            onClicked: editor.nextFrame()
        }
        Item { Layout.fillWidth: true } // sem um item que preencha, o layout não consegue crescer até a largura da tela
    }

    RowLayout {
        id: modes
        Layout.alignment: root.narrow ? Qt.AlignLeft : Qt.AlignRight
        spacing: 8

        // modo de reprodução: uma vez, repetir, ida e volta (na tela estreita, a segunda linha é mais baixa: as referências)
        readonly property real small: root.narrow ? 34 : 40
        Row {
            Layout.rightMargin: 6
            spacing: 2
            FlipButton { objectName: "playModeOneShot"; implicitWidth: modes.small; implicitHeight: modes.small; iconSize: root.narrow ? 19 : 22; icon: "oneshot"; active: timeline.playbackMode === "oneshot"; onClicked: timeline.playbackMode = "oneshot" }
            FlipButton { objectName: "playModeLoop"; implicitWidth: modes.small; implicitHeight: modes.small; iconSize: root.narrow ? 19 : 22; icon: "loop"; active: timeline.playbackMode === "loop"; onClicked: timeline.playbackMode = "loop" }
            FlipButton { objectName: "playModePingPong"; implicitWidth: modes.small; implicitHeight: modes.small; iconSize: root.narrow ? 19 : 22; icon: "pingpong"; active: timeline.playbackMode === "pingpong"; onClicked: timeline.playbackMode = "pingpong" }
        }
        FlipButton { objectName: "fpsMinusButton"; icon: "minus"; implicitWidth: root.narrow ? 36 : 44; implicitHeight: root.narrow ? 36 : 44; onClicked: editor.fps = editor.fps - 1 }
        Text {
            text: editor.fps + " fps"
            font.pixelSize: root.narrow ? 14 : 15
            font.bold: true
            color: root.theme.ink
            Layout.preferredWidth: 56
            horizontalAlignment: Text.AlignHCenter
        }
        FlipButton { objectName: "fpsPlusButton"; icon: "plus"; implicitWidth: root.narrow ? 36 : 44; implicitHeight: root.narrow ? 36 : 44; onClicked: editor.fps = editor.fps + 1 }
    }
}
