import QtQuick
import FlipPad 1.0

// O DISCO DA TELA LIMPA (ateliê papercraft 3D, dez/2026): na tela limpa só o desenho fica à vista; as ferramentas moram
// num disco de papelão na borda. Um toque no disco DESDOBRA as peças (cada uma vira de lado, como uma aba de papel
// girando na dobra); escolher uma ferramenta dobra tudo de volta. "Sair" volta ao modo de antes, sem perder nada.
Item {
    id: root
    signal brushesRequested()
    signal colorsRequested()
    property bool open: false
    readonly property Theme theme: Theme {}
    readonly property bool animated: !gestures.reduceMotion
    readonly property var tools: [
        { id: "pencil", icon: "pencil", name: "Pintar" },
        { id: "eraser", icon: "eraser", name: "Apagar" },
        { id: "smudge", icon: "smudge", name: "Misturar" },
        { id: "brushes", icon: "brushes", name: "Pincéis" },
        { id: "colors", icon: "palette", name: "Cores" },
        { id: "undo", icon: "undo", name: "Desfazer" },
        { id: "redo", icon: "redo", name: "Refazer" },
        { id: "exit", icon: "shrink", name: "Sair da tela limpa" }
    ]
    width: 98
    height: disc.height + 6 + grid.height
    onVisibleChanged: if (!visible) root.open = false

    Item { // o disco: papelão grosso com a ferramenta atual
        id: disc
        objectName: "cleanPuckDisc"
        readonly property string spokenName: root.open ? "Fechar as ferramentas" : "Abrir as ferramentas"
        Accessible.role: Accessible.Button
        Accessible.name: spokenName
        Accessible.onPressAction: root.open = !root.open
        width: 58
        height: 58
        PaperCard {
            anchors.fill: parent
            radius: 29
            color: root.open ? "#FFD86B" : "#FFF4C9"
            edgeColor: "#231F20"
            edgeWidth: 2
            wobble: 0.8
            thickness: 5
            press: discTap.pressed ? 1 : (root.open ? 0.5 : 0)
            Behavior on press { enabled: root.animated; NumberAnimation { duration: discTap.pressed ? 50 : 180; easing.type: Easing.OutBack } }
            shadow: 2.6
            highlight: true
            seedKey: "discoTelaLimpa"
            FlipIcon {
                x: (parent.width - width) / 2
                y: (parent.height - 5 - parent.shadow - height) / 2 + parent.press * 5
                name: stage.tool === "eraser" ? "eraser" : stage.tool === "smudge" ? "smudge" : "pencil"
                size: 26
                color: root.theme.iconInk
                rotation: root.open ? -20 : 0
                Behavior on rotation { enabled: root.animated; NumberAnimation { duration: 220; easing.type: Easing.OutBack } }
            }
        }
        TapHandler { id: discTap; onTapped: root.open = !root.open }
    }
    Grid { // as peças: viram de lado na dobra (de cima para baixo), uma depois da outra
        id: grid
        y: disc.height + 6
        columns: 2
        spacing: 6
        Repeater {
            model: root.tools
            FlipButton {
                id: piece
                objectName: "clean_" + modelData.id
                implicitWidth: 44
                implicitHeight: 44
                iconSize: 20
                icon: modelData.icon
                label: modelData.name
                active: stage.tool === modelData.id
                visible: root.open || flip.running
                transform: Rotation { id: hinge; origin.x: piece.width / 2; origin.y: 0; axis { x: 1; y: 0; z: 0 } angle: 0 }
                SequentialAnimation {
                    id: flip
                    PauseAnimation { duration: 30 * index }
                    NumberAnimation { target: hinge; property: "angle"; from: -90; to: 0; duration: 220; easing.type: Easing.OutBack; easing.overshoot: 1.6 }
                }
                readonly property bool shown: root.open
                onShownChanged: if (piece.shown && root.animated) flip.restart()
                onClicked: {
                    if (modelData.id === "undo")
                        editor.undo()
                    else if (modelData.id === "redo")
                        editor.redo()
                    else if (modelData.id === "brushes")
                        root.brushesRequested()
                    else if (modelData.id === "colors")
                        root.colorsRequested()
                    else if (modelData.id === "exit")
                        stage.setFullscreen(false)
                    else
                        stage.selectTool(modelData.id)
                    if (modelData.id !== "undo" && modelData.id !== "redo")
                        root.open = false
                }
            }
        }
    }
}
