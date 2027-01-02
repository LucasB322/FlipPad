import QtQuick
import PaperCraft 1.0

// Modo Flipbook em tela cheia (V.3 fase 6): com a timeline escondida, o Stage ocupa a área principal e esta barra
// mantém o essencial à mão — ferramentas principais, desfazer/refazer, folhear (◀ n/N ▶), tocar e tocar do início,
// onion skin, a camada atual (toque para escolher outra) e a volta ao editor completo. Nada aqui guarda estado: é a
// mesma sessão do editor, então voltar não perde nada.
Item {
    id: root
    readonly property Theme theme: Theme {}
    property bool layersOpen: false
    implicitHeight: row.implicitHeight + 22 // em telas estreitas os botões quebram em mais de uma linha

    Item {
        id: bar
        objectName: "flipbookBar"
        anchors.fill: parent
        Slab {
            anchors.fill: parent
            color: root.theme.panel
            sideColor: root.theme.cardWall
            thickness: 7
            elevation: 5
            radius: 13
        }

        Flow {
                id: row
                x: 8
                y: 8
                width: parent.width - 16
                spacing: Math.round(4 * Access.gap)
                FlipButton { objectName: "fbPencil"; implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(44 * Access.targetScale); iconSize: 22; icon: "pencil"; active: stage.tool === "pencil"; label: qsTr("Pintar"); onClicked: stage.selectTool("pencil") }
                FlipButton { objectName: "fbEraser"; implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(44 * Access.targetScale); iconSize: 22; icon: "eraser"; active: stage.tool === "eraser"; label: qsTr("Apagar"); onClicked: stage.selectTool("eraser") }
                FlipButton { objectName: "fbSelect"; implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(44 * Access.targetScale); iconSize: 22; icon: "select"; active: stage.tool === "select"; label: qsTr("Selecionar"); onClicked: stage.selectTool("select") }
                FlipButton { objectName: "fbTransform"; implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(44 * Access.targetScale); iconSize: 22; icon: "transform"; active: stage.tool === "transform"; label: qsTr("Transformar"); onClicked: selection.beginTransform() }
                Item { width: 4; height: 44 }
                FlipButton { objectName: "fbUndo"; implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(44 * Access.targetScale); iconSize: 22; icon: "undo"; enabled: editor.canUndo; onClicked: editor.undo() }
                FlipButton { objectName: "fbRedo"; implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(44 * Access.targetScale); iconSize: 22; icon: "redo"; enabled: editor.canRedo; onClicked: editor.redo() }
                Item { width: 4; height: 44 }
                FlipButton { objectName: "fbPrevious"; implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(44 * Access.targetScale); iconSize: 22; icon: "chevronLeft"; enabled: editor.currentIndex > 0; onClicked: editor.previousFrame() }
                FlipStrip { objectName: "fbFlipStrip"; y: 2; compact: true }
                FlipButton { objectName: "fbNext"; implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(44 * Access.targetScale); iconSize: 22; icon: "chevronRight"; enabled: editor.currentIndex < editor.frameCount - 1; onClicked: editor.nextFrame() }
                FlipButton { objectName: "fbAddFrame"; implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(44 * Access.targetScale); iconSize: 22; icon: "plus"; label: qsTr("Novo quadro"); onClicked: timeline.addFrame() }
                Item { width: 4; height: 44 }
                FlipButton { objectName: "fbPlayFromStart"; implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(44 * Access.targetScale); iconSize: 22; icon: "replay"; onClicked: timeline.playFromStart() }
                FlipButton { objectName: "fbPlay"; implicitWidth: Math.round(52 * Access.targetScale); implicitHeight: Math.round(44 * Access.targetScale); iconSize: 22; primary: true; icon: editor.playing ? "pause" : "play"; onClicked: editor.togglePlayback() }
                FlipButton { objectName: "fbOnion"; implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(44 * Access.targetScale); iconSize: 22; icon: "onion"; active: editor.onionSkin; onClicked: editor.onionSkin = !editor.onionSkin }
                Item { // camada atual: tocar abre a lista
                    objectName: "fbLayerChip"
                    width: Math.min(170, layerText.implicitWidth + 50)
                    height: Math.round(44 * Access.targetScale)
                    Slab {
                        anchors.fill: parent
                        color: root.layersOpen ? root.theme.blueSoft : root.theme.paper
                        sideColor: root.layersOpen ? root.theme.blueWall : root.theme.cardWall
                        thickness: 6
                        press: root.layersOpen ? 0.42 : 0
                        radius: 10
                    }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Camada: %1").arg(timeline.currentLayerName)
                    Accessible.description: qsTr("Abre a lista de camadas")
                    Accessible.focusable: true
                    Accessible.onPressAction: root.layersOpen = !root.layersOpen
                    FlipIcon { x: 8; anchors.verticalCenter: parent.verticalCenter; anchors.verticalCenterOffset: -2; name: "layers"; size: 20; color: root.theme.ink }
                    Text {
                        id: layerText
                        Accessible.ignored: true
                        x: 34
                        width: parent.width - 42
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.verticalCenterOffset: -2
                        text: timeline.currentLayerName
                        elide: Text.ElideRight
                        font.pixelSize: Math.round(13 * Access.textScale)
                        font.bold: true
                        color: root.theme.ink
                    }
                    TapHandler { onTapped: root.layersOpen = !root.layersOpen }
                }
                FlipButton { objectName: "fbExit"; implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(44 * Access.targetScale); iconSize: 22; icon: "shrink"; label: qsTr("Voltar ao editor completo"); onClicked: stage.setFullscreen(false) }
        }
    }

    // lista de camadas (acima da barra), do topo para o fundo
    PaperMotion { target: layerSheet; open: root.layersOpen; from: "bottom" }
    Item {
        id: layerSheet
        objectName: "fbLayerList"
        visible: false
        anchors.bottom: bar.top
        anchors.bottomMargin: 6
        anchors.right: parent.right
        width: Math.min(240, root.width)
        height: Math.min(layerList.contentHeight + 24, 300)
        PaperPanel { }
        ListView {
            id: layerList
            anchors.fill: parent
            anchors.margins: 8
            anchors.rightMargin: 10
            anchors.bottomMargin: 14
            clip: true
            spacing: Math.round(4 * Access.gap)
            verticalLayoutDirection: ListView.BottomToTop // a camada do topo em cima
            model: editor.layers
            delegate: Rectangle {
                id: entry
                required property int index
                required property var layerId
                required property string layerName
                required property bool layerVisible
                readonly property bool current: entry.layerId === editor.currentLayerId
                objectName: "fbLayer" + entry.index // 0 = camada de baixo
                width: ListView.view ? ListView.view.width : 200
                height: Math.round(40 * Access.targetScale)
                radius: 10
                color: entry.current ? root.theme.blueSoft : root.theme.paper
                border.width: entry.current ? (Access.strongOutlines ? 4 : 2) : 1
                border.color: entry.current ? root.theme.blue : root.theme.panelEdge
                Accessible.role: Accessible.ListItem
                Accessible.name: qsTr("Camada: %1").arg(entry.layerName) + (entry.layerVisible ? "" : ", " + qsTr("oculta"))
                Accessible.checkable: true
                Accessible.checked: entry.current
                Accessible.focusable: true
                Accessible.onPressAction: { editor.selectLayer(entry.layerId); root.layersOpen = false }
                Text {
                    Accessible.ignored: true
                    x: 10
                    width: parent.width - 54
                    anchors.verticalCenter: parent.verticalCenter
                    text: entry.layerName
                    elide: Text.ElideRight
                    font.pixelSize: Math.round(14 * Access.textScale)
                    font.bold: entry.current
                    color: entry.layerVisible ? root.theme.ink : root.theme.inkSoft
                }
                TapHandler { onTapped: { editor.selectLayer(entry.layerId); root.layersOpen = false } }
                FlipButton {
                    anchors.right: parent.right
                    anchors.rightMargin: 4
                    anchors.verticalCenter: parent.verticalCenter
                    implicitWidth: Math.round(34 * Access.targetScale); implicitHeight: Math.round(32 * Access.targetScale); iconSize: 18
                    icon: entry.layerVisible ? "eye" : "eyeOff"
                    label: entry.layerVisible ? qsTr("Ocultar camada") : qsTr("Mostrar camada")
                    onClicked: editor.setLayerVisible(entry.layerId, !entry.layerVisible)
                }
            }
        }
    }
}
