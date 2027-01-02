import QtQuick
import PaperCraft 1.0

// O DISCO DA TELA LIMPA (PaperCraft): no modo de desenho livre só o desenho fica à vista; as ferramentas moram num disco
// de cartolina grossa na borda. Um toque no disco abre a bandejinha das ferramentas (um deslize curto); escolher uma guarda
// tudo de volta. "Sair" volta ao modo de antes, sem perder nada.
Item {
    id: root
    signal brushesRequested()
    signal colorsRequested()
    property bool open: false
    readonly property Theme theme: Theme {}
    readonly property bool animated: !gestures.reduceMotion
    readonly property var tools: [
        { id: "pencil", icon: "pencil", name: qsTr("Pintar") },
        { id: "eraser", icon: "eraser", name: qsTr("Apagar") },
        { id: "smudge", icon: "smudge", name: qsTr("Misturar") },
        { id: "brushes", icon: "brushes", name: qsTr("Pincéis") },
        { id: "colors", icon: "palette", name: qsTr("Cores") },
        { id: "undo", icon: "undo", name: qsTr("Desfazer") },
        { id: "redo", icon: "redo", name: qsTr("Refazer") },
        { id: "exit", icon: "shrink", name: qsTr("Sair da tela limpa") }
    ]
    width: Math.round(98 * Access.targetScale)
    height: disc.height + 6 + grid.height
    onVisibleChanged: if (!visible) root.open = false

    Item { // o disco: papelão grosso com a ferramenta atual
        id: disc
        objectName: "cleanPuckDisc"
        readonly property string spokenName: root.open ? qsTr("Fechar as ferramentas") : qsTr("Abrir as ferramentas")
        Accessible.role: Accessible.Button
        Accessible.name: spokenName
        Accessible.focusable: true
        Accessible.onPressAction: disc.turn()
        function turn() { Sounds.play("rascunho"); root.open = !root.open }
        width: Math.round(58 * Access.targetScale)
        height: width
        Slab {
            anchors.fill: parent
            radius: 28
            color: root.theme.contrast ? (root.open ? root.theme.blueSoft : root.theme.paper) : (root.open ? "#FFD86B" : "#FFF0C2")
            sideColor: root.theme.contrast ? root.theme.cardWall : (root.open ? "#C99A2E" : "#D3B679")
            thickness: 8
            elevation: 4
            press: discTap.pressed ? 1 : (root.open ? 0.5 : 0)
            Behavior on press { enabled: root.animated; NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
            FlipIcon {
                anchors.centerIn: parent
                name: stage.tool === "eraser" ? "eraser" : stage.tool === "smudge" ? "smudge" : "pencil"
                size: 26
                color: root.theme.iconInk
            }
        }
        TapHandler { id: discTap; margin: Access.touchMargin; onTapped: disc.turn() }
    }
    PaperMotion { target: grid; open: root.open; from: "top"; backed: false }
    Grid { // as ferramentas: um grupo só, que sai de baixo do disco
        id: grid
        visible: false
        y: disc.height + 6
        columns: 2
        spacing: Math.round(6 * Access.gap)
        Repeater {
            model: root.tools
            FlipButton {
                objectName: "clean_" + modelData.id
                implicitWidth: Math.round(44 * Access.targetScale)
                implicitHeight: Math.round(44 * Access.targetScale)
                iconSize: 20
                icon: modelData.icon
                label: modelData.name
                active: stage.tool === modelData.id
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
