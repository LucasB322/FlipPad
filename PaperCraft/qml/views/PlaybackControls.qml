import QtQuick
import QtQuick.Layouts
import PaperCraft 1.0

// REPRODUÇÃO (PaperCraft): voltar ao início, tocar/pausar, tocar do início, navegar entre quadros, o bloquinho "n / N"
// (arrastar vira as páginas) e o FPS. No computador, os botões ficam em dois suportes de papelão apoiados na folha do
// caderno (`holders`); em telas estreitas, direto sobre a base, com o FPS numa segunda linha.
Item {
    id: root
    readonly property Theme theme: Theme {}
    // Definido por quem usa (largura da JANELA): se dependesse da largura deste próprio layout, ele
    // poderia ficar preso no modo estreito, pois um layout de uma coluna não consegue crescer.
    property bool narrow: false
    property bool tight: false   // celular pequeno deitado: uma linha só, com os botões mais juntos
    // "Controles maiores" e os nomes nos ícones alargam os botões até onde a largura deixa: nada sai da tela
    readonly property real stepWish: Math.round((narrow ? 44 : (tight ? 41 : (holders ? 42 : 52))) * Access.targetScale) + (Access.iconLabels ? 14 : 0)
    readonly property real playWish: Math.round((narrow || tight ? 56 : 66) * Access.targetScale)
    readonly property real smallWish: Math.round((narrow ? 34 : Math.min(tight ? 32 : 40, buttonHeight)) * (narrow ? Access.targetScale : 1)) + (modes.named ? 11 : 0)
    readonly property bool canRewind: !root.narrow && !(root.tight && root.width < 600)
    readonly property real squeeze: {
        const firstRow = root.width - 2 * root.pad - strip.implicitWidth - 5 * transport.spacing - (root.holders ? 14 : 4)
        const inOneRow = root.narrow ? 0 : Math.round(58 * Access.textScale) + 14 + grid.columnSpacing + 4 * modes.spacing
        const wish = root.playWish + (root.canRewind ? 4 : 3) * root.stepWish + (root.narrow ? 0 : 5 * root.smallWish)
        return Math.max(0.6, Math.min(1, (firstRow - inOneRow) / wish))
    }
    readonly property real step: Math.floor(root.squeeze * root.stepWish) // a largura dos botões de navegação
    property int buttonHeight: 52 // celular deitado: botões mais baixos (o Stage precisa da altura)
    property bool holders: false
    readonly property real pad: holders ? 7 : 0
    readonly property real below: holders ? 5 : 0 // a parede dos suportes
    implicitWidth: grid.implicitWidth + 2 * pad
    implicitHeight: grid.implicitHeight + (holders ? 5 + below : 0)

    Repeater { // os suportes de papelão, atrás dos botões
        model: root.holders ? [transport, modes] : []
        Slab {
            required property Item modelData
            readonly property Item last: modelData === transport ? nextButton : null
            x: grid.x + modelData.x - root.pad
            y: 0
            width: (last ? last.x + last.width : modelData.width) + 2 * root.pad + 2
            height: root.height
            material: "papelao"
            color: root.theme.kraft
            sideColor: root.theme.kraftWall
            thickness: 6
            radius: 11
        }
    }
    GridLayout {
        id: grid
        x: root.pad
        y: root.holders ? 3 : 0
        width: root.width - 2 * root.pad - (root.holders ? 2 : 0)
        columns: root.narrow ? 1 : 2
        rowSpacing: 6
        columnSpacing: 10

        RowLayout {
            id: transport
            Layout.fillWidth: true
            spacing: Math.round((root.holders || root.tight ? 5 : 8) * Access.gap)

            FlipButton { implicitHeight: root.buttonHeight; objectName: "rewindButton"; visible: root.canRewind; implicitWidth: root.holders ? root.step + 4 : root.step; iconSize: 23; icon: "rewind"; onClicked: editor.rewind() }
            FlipButton {
                implicitHeight: root.buttonHeight
                objectName: "playButton"
                primary: true
                icon: editor.playing ? "pause" : "play"
                iconSize: 23
                implicitWidth: Math.floor(root.squeeze * root.playWish)
                onClicked: editor.togglePlayback()
            }
            FlipButton { implicitHeight: root.buttonHeight; objectName: "playFromStartButton"; implicitWidth: root.holders ? root.step + 4 : root.step; iconSize: 23; icon: "replay"; onClicked: timeline.playFromStart() }
            FlipButton {
                implicitHeight: root.buttonHeight
                objectName: "previousFrameButton"
                implicitWidth: root.step
                icon: "chevronLeft"
                iconSize: 23
                enabled: editor.currentIndex > 0
                onClicked: editor.previousFrame()
            }
            FlipStrip { id: strip; objectName: "flipStrip"; compact: root.narrow; Layout.preferredHeight: Math.min(40, root.buttonHeight) }
            FlipButton {
                id: nextButton
                implicitHeight: root.buttonHeight
                objectName: "nextFrameButton"
                implicitWidth: root.step
                icon: "chevronRight"
                iconSize: 23
                enabled: editor.currentIndex < editor.frameCount - 1
                onClicked: editor.nextFrame()
            }
            Item { Layout.fillWidth: true } // sem um item que preencha, o layout não consegue crescer até a largura da tela
        }

        RowLayout {
            id: modes
            Layout.alignment: root.narrow ? Qt.AlignLeft : Qt.AlignRight
            spacing: Math.round((root.holders || root.tight ? 5 : 8) * Access.gap)

            // modo de reprodução: uma vez, repetir, ida e volta (na tela estreita, a segunda linha é mais baixa)
            readonly property bool named: Access.iconLabels && !root.narrow && !root.tight
            readonly property real small: root.narrow ? Math.max(34, Math.min(root.smallWish, Math.floor((root.width - 58 * Access.textScale - 48 * Access.gap) / 5)))
                                                      : Math.min(Math.min(root.tight ? 32 : 40, root.buttonHeight), Math.max(28, Math.floor(root.squeeze * root.smallWish)))
            Row {
                Layout.rightMargin: 4
                spacing: Math.round(3 * Access.gap)
                FlipButton { objectName: "playModeOneShot"; implicitWidth: modes.small + (modes.named ? 18 : 0); implicitHeight: modes.named ? root.buttonHeight : modes.small; iconSize: root.narrow ? 19 : 21; icon: "oneshot"; choice: true; active: timeline.playbackMode === "oneshot"; onClicked: timeline.playbackMode = "oneshot" }
                FlipButton { objectName: "playModeLoop"; implicitWidth: modes.small + (modes.named ? 18 : 0); implicitHeight: modes.named ? root.buttonHeight : modes.small; iconSize: root.narrow ? 19 : 21; icon: "loop"; choice: true; active: timeline.playbackMode === "loop"; onClicked: timeline.playbackMode = "loop" }
                FlipButton { objectName: "playModePingPong"; implicitWidth: modes.small + (modes.named ? 18 : 0); implicitHeight: modes.named ? root.buttonHeight : modes.small; iconSize: root.narrow ? 19 : 21; icon: "pingpong"; choice: true; active: timeline.playbackMode === "pingpong"; onClicked: timeline.playbackMode = "pingpong" }
            }
            FlipButton { objectName: "fpsMinusButton"; icon: "minus"; label: qsTr("Menos quadros por segundo"); hint: qsTr("Agora: %1").arg(editor.fps); iconSize: 20; implicitWidth: modes.small + (root.narrow ? 2 : 0); implicitHeight: modes.small + (root.narrow ? 2 : 0); onClicked: editor.fps = editor.fps - 1 }
            Item { // o ritmo, numa etiqueta de papel
                Layout.preferredWidth: Math.round((root.tight ? 50 : 58) * Access.textScale)
                Layout.preferredHeight: Math.round(28 * Math.min(1.3, Access.textScale))
                Rectangle { anchors.fill: parent; radius: 5; color: root.theme.night ? root.theme.paper : "#F7EEDB"; border.width: 1; border.color: "#40503A1C"; visible: root.holders }
                Text {
                    anchors.centerIn: parent
                    text: editor.fps + " fps"
                    font.pixelSize: Math.round((root.narrow || root.tight ? 14 : 15) * Access.textScale)
                    font.bold: true
                    color: root.theme.ink
                }
            }
            FlipButton { objectName: "fpsPlusButton"; icon: "plus"; label: qsTr("Mais quadros por segundo"); hint: qsTr("Agora: %1").arg(editor.fps); iconSize: 20; implicitWidth: modes.small + (root.narrow ? 2 : 0); implicitHeight: modes.small + (root.narrow ? 2 : 0); onClicked: editor.fps = editor.fps + 1 }
        }
    }
}
