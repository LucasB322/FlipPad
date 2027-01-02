import QtQuick

// Modo Flipbook em tela cheia (V.3 fase 6): com a timeline escondida, o Stage ocupa a área principal e esta barra
// mantém o essencial à mão — ferramentas principais, desfazer/refazer, folhear (◀ n/N ▶), tocar e tocar do início,
// onion skin, a camada atual (toque para escolher outra) e a volta ao editor completo. Nada aqui guarda estado: é a
// mesma sessão do editor, então voltar não perde nada.
Item {
    id: root
    readonly property Theme theme: Theme {}
    property bool layersOpen: false
    implicitHeight: row.implicitHeight + 16 // em telas estreitas os botões quebram em mais de uma linha

    Rectangle {
        id: bar
        objectName: "flipbookBar"
        anchors.fill: parent
        radius: 16
        color: "#F2F1EAD6"
        border.width: 2
        border.color: root.theme.panelEdge

        Flow {
                id: row
                x: 8
                y: 8
                width: parent.width - 16
                spacing: 4
                FlipButton { objectName: "fbPencil"; implicitWidth: 44; implicitHeight: 44; iconSize: 22; icon: "pencil"; primary: stage.tool === "pencil"; onClicked: stage.selectTool("pencil") }
                FlipButton { objectName: "fbEraser"; implicitWidth: 44; implicitHeight: 44; iconSize: 22; icon: "eraser"; primary: stage.tool === "eraser"; onClicked: stage.selectTool("eraser") }
                FlipButton { objectName: "fbSelect"; implicitWidth: 44; implicitHeight: 44; iconSize: 22; icon: "select"; primary: stage.tool === "select"; onClicked: stage.selectTool("select") }
                FlipButton { objectName: "fbTransform"; implicitWidth: 44; implicitHeight: 44; iconSize: 22; icon: "transform"; primary: stage.tool === "transform"; onClicked: selection.beginTransform() }
                Item { width: 4; height: 44 }
                FlipButton { objectName: "fbUndo"; implicitWidth: 44; implicitHeight: 44; iconSize: 22; icon: "undo"; enabled: editor.canUndo; onClicked: editor.undo() }
                FlipButton { objectName: "fbRedo"; implicitWidth: 44; implicitHeight: 44; iconSize: 22; icon: "redo"; enabled: editor.canRedo; onClicked: editor.redo() }
                Item { width: 4; height: 44 }
                FlipButton { objectName: "fbPrevious"; implicitWidth: 44; implicitHeight: 44; iconSize: 22; icon: "chevronLeft"; enabled: editor.currentIndex > 0; onClicked: editor.previousFrame() }
                FlipStrip { objectName: "fbFlipStrip"; y: 2; compact: true }
                FlipButton { objectName: "fbNext"; implicitWidth: 44; implicitHeight: 44; iconSize: 22; icon: "chevronRight"; enabled: editor.currentIndex < editor.frameCount - 1; onClicked: editor.nextFrame() }
                FlipButton { objectName: "fbAddFrame"; implicitWidth: 44; implicitHeight: 44; iconSize: 22; icon: "plus"; label: "Novo quadro"; onClicked: timeline.addFrame() }
                Item { width: 4; height: 44 }
                FlipButton { objectName: "fbPlayFromStart"; implicitWidth: 44; implicitHeight: 44; iconSize: 22; icon: "replay"; onClicked: timeline.playFromStart() }
                FlipButton { objectName: "fbPlay"; implicitWidth: 52; implicitHeight: 44; iconSize: 22; primary: true; icon: editor.playing ? "pause" : "play"; onClicked: editor.togglePlayback() }
                FlipButton { objectName: "fbOnion"; implicitWidth: 44; implicitHeight: 44; iconSize: 22; icon: "onion"; active: editor.onionSkin; onClicked: editor.onionSkin = !editor.onionSkin }
                Rectangle { // camada atual: tocar abre a lista
                    objectName: "fbLayerChip"
                    width: Math.min(170, layerText.implicitWidth + 50)
                    height: 44
                    radius: 14
                    color: root.layersOpen ? root.theme.blueSoft : "white"
                    border.width: 2
                    border.color: root.layersOpen ? root.theme.blue : root.theme.panelEdge
                    Accessible.role: Accessible.Button
                    Accessible.name: "Camada: " + timeline.currentLayerName
                    FlipIcon { x: 8; anchors.verticalCenter: parent.verticalCenter; name: "layers"; size: 20; color: root.theme.ink }
                    Text {
                        id: layerText
                        x: 34
                        width: parent.width - 42
                        anchors.verticalCenter: parent.verticalCenter
                        text: timeline.currentLayerName
                        elide: Text.ElideRight
                        font.pixelSize: 13
                        font.bold: true
                        color: root.theme.ink
                    }
                    TapHandler { onTapped: root.layersOpen = !root.layersOpen }
                }
                FlipButton { objectName: "fbExit"; implicitWidth: 44; implicitHeight: 44; iconSize: 22; icon: "shrink"; label: "Voltar ao editor completo"; onClicked: stage.setFullscreen(false) }
        }
    }

    // lista de camadas (acima da barra), do topo para o fundo
    Rectangle {
        objectName: "fbLayerList"
        visible: root.layersOpen
        anchors.bottom: bar.top
        anchors.bottomMargin: 6
        anchors.right: parent.right
        width: Math.min(240, root.width)
        height: Math.min(layerList.contentHeight + 16, 300)
        radius: 14
        color: root.theme.panel
        border.width: 2
        border.color: root.theme.panelEdge
        ListView {
            id: layerList
            anchors.fill: parent
            anchors.margins: 8
            clip: true
            spacing: 4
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
                height: 40
                radius: 10
                color: entry.current ? root.theme.blueSoft : "white"
                border.width: entry.current ? 2 : 1
                border.color: entry.current ? root.theme.blue : root.theme.panelEdge
                Accessible.role: Accessible.Button
                Accessible.name: "Camada " + entry.layerName
                Text {
                    x: 10
                    width: parent.width - 54
                    anchors.verticalCenter: parent.verticalCenter
                    text: entry.layerName
                    elide: Text.ElideRight
                    font.pixelSize: 14
                    font.bold: entry.current
                    color: entry.layerVisible ? root.theme.ink : root.theme.inkSoft
                }
                TapHandler { onTapped: { editor.selectLayer(entry.layerId); root.layersOpen = false } }
                FlipButton {
                    anchors.right: parent.right
                    anchors.rightMargin: 4
                    anchors.verticalCenter: parent.verticalCenter
                    implicitWidth: 34; implicitHeight: 32; iconSize: 18
                    icon: entry.layerVisible ? "eye" : "eyeOff"
                    label: entry.layerVisible ? "Ocultar camada" : "Mostrar camada"
                    onClicked: editor.setLayerVisible(entry.layerId, !entry.layerVisible)
                }
            }
        }
    }
}
