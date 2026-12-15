import QtQuick
import QtQuick.Layouts
import FlipPad 1.0

// Painel de camadas: do topo (cima) para o fundo (baixo). Cada linha tem visibilidade, miniatura
// do quadro atual, nome (duplo clique renomeia) e bloqueio. A camada selecionada recebe o desenho.
Rectangle {
    id: root
    property bool blendOpen: false
    property bool editing: false // true enquanto um nome está sendo digitado (desliga atalhos de teclado)
    readonly property Theme theme: Theme {}
    PaperPanel { seedKey: "LayerPanel" }

    color: "transparent" // o papel é o PaperPanel (ateliê)
    radius: theme.radius
    border.width: 0
    border.color: theme.panelEdge

    Component {
        id: layerDelegate
        Rectangle {
            id: row
            required property int index
            required property var layerId
            required property string layerName
            required property bool layerVisible
            required property real layerOpacity
            required property bool layerLocked
            required property var contentId
            required property string layerContent // "drawing", "image" ou "video"
            required property int layerEffects    // efeitos ligados (Parte 3: "fx" na linha)
            readonly property bool selected: row.layerId === editor.currentLayerId

            width: ListView.view ? ListView.view.width : 200
            height: 46
            radius: 12
            color: "transparent" // a linha é um recorte de papel (PaperCard abaixo), como o resto do ateliê
            PaperCard {
                anchors.fill: parent
                z: -1
                radius: 12
                seedKey: "camada" + row.index
                color: row.selected ? root.theme.blueSoft : root.theme.paper
                edgeColor: row.selected ? root.theme.blue : root.theme.panelEdge
                edgeWidth: row.selected ? 2.2 : 1.4
                wobble: 0.6
                shadow: row.selected ? 2.2 : 1.2
            }
            // escolher a camada: a folha "levanta" e assenta (o mesmo carimbo dos botões)
            onSelectedChanged: if (selected && visible && !gestures.reduceMotion) pick.restart()
            SequentialAnimation {
                id: pick
                ParallelAnimation {
                    NumberAnimation { target: row; property: "scale"; to: 1.035; duration: 90; easing.type: Easing.OutQuad }
                    NumberAnimation { target: row; property: "rotation"; to: -1.2; duration: 90 }
                }
                ParallelAnimation {
                    NumberAnimation { target: row; property: "scale"; to: 1; duration: 200; easing.type: Easing.OutBack }
                    NumberAnimation { target: row; property: "rotation"; to: 0; duration: 200; easing.type: Easing.OutBack }
                }
            }

            MouseArea { anchors.fill: parent; onClicked: editor.selectLayer(row.layerId) }

            RowLayout {
                anchors.fill: parent
                anchors.margins: 6
                spacing: 6
                opacity: row.layerVisible ? 1.0 : 0.55

                FlipButton {
                    objectName: "layerVisibleButton"
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    iconSize: 19
                    cornerRadius: 9
                    icon: row.layerVisible ? "eye" : "eyeOff"
                    active: row.layerVisible
                    onClicked: editor.setLayerVisible(row.layerId, !row.layerVisible)
                }
                Item { // vaga fixa (52 × 34): 16:9, 21:9, 1:1 e 9:16 cabem inteiros, sem estourar a linha
                    objectName: "layerThumbSlot"
                    Layout.preferredWidth: 52
                    Layout.preferredHeight: 34
                    readonly property real aspect: editor.canvasWidth / Math.max(1, editor.canvasHeight)
                    Rectangle {
                        objectName: "layerThumb"
                        anchors.centerIn: parent
                        width: Math.round(Math.min(parent.width, parent.height * parent.aspect))
                        height: Math.round(Math.min(parent.height, parent.width / parent.aspect))
                        color: root.theme.paper
                        border.width: 1
                        border.color: root.theme.panelEdge
                        ThumbnailItem {
                            anchors.fill: parent
                            renderer: editor.renderer
                            frameId: editor.currentFrameId
                            layerId: row.layerId
                            revision: row.contentId
                        }
                    }
                    Rectangle { // camada de imagem/vídeo: o tipo no canto da miniatura
                        visible: row.layerContent !== "drawing"
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        width: 16
                        height: 16
                        radius: 8
                        color: row.layerContent === "video" ? root.theme.mediaVideo : root.theme.mediaImage
                        border.width: 1
                        border.color: root.theme.ink
                        FlipIcon { anchors.centerIn: parent; name: row.layerContent === "video" ? "play" : "image"; size: 10; color: root.theme.ink }
                    }
                }
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width
                        Text {
                            id: nameText
                            visible: !nameEdit.visible
                            width: parent.width
                            text: row.layerName
                            elide: Text.ElideRight
                            font.pixelSize: 14
                            font.bold: row.selected
                            color: root.theme.ink
                        }
                        TextInput {
                            id: nameEdit
                            visible: false
                            width: parent.width
                            font.pixelSize: 14
                            color: root.theme.ink
                            selectByMouse: true
                            clip: true
                            onAccepted: {
                                editor.renameLayer(row.layerId, text)
                                visible = false
                                root.editing = false
                            }
                            onActiveFocusChanged: if (!activeFocus && visible) { visible = false; root.editing = false }
                            Keys.onEscapePressed: { visible = false; root.editing = false }
                        }
                        Row {
                            spacing: 6
                            Text {
                                text: Math.round(row.layerOpacity * 100) + "%"
                                    + (row.layerContent === "image" ? " · imagem" : row.layerContent === "video" ? " · vídeo" : "")
                                font.pixelSize: 11
                                color: root.theme.inkSoft
                            }
                            Rectangle { // efeitos ligados na camada (tocar abre os efeitos)
                                objectName: "layerFxBadge"
                                visible: row.layerEffects > 0
                                width: fxText.implicitWidth + 10
                                height: 15
                                radius: 5
                                color: root.theme.kindEffects
                                Text { id: fxText; anchors.centerIn: parent; text: "fx " + row.layerEffects; font.pixelSize: 10; font.bold: true; color: root.theme.ink }
                            }
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: editor.selectLayer(row.layerId)
                        onDoubleClicked: {
                            editor.selectLayer(row.layerId)
                            nameEdit.text = row.layerName
                            nameEdit.visible = true
                            root.editing = true
                            nameEdit.forceActiveFocus()
                            nameEdit.selectAll()
                        }
                    }
                }
                FlipButton {
                    objectName: "layerLockButton"
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    iconSize: 19
                    cornerRadius: 9
                    icon: row.layerLocked ? "lock" : "unlock"
                    active: row.layerLocked
                    onClicked: editor.setLayerLocked(row.layerId, !row.layerLocked)
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            FlipIcon { name: "layers"; size: 20; color: root.theme.ink }
            Text {
                Layout.fillWidth: true
                text: "Camadas"
                font.pixelSize: 17
                font.bold: true
                color: root.theme.ink
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            ListView {
                id: list
                objectName: "layerList"
                anchors.top: parent.top
                width: parent.width
                height: Math.min(contentHeight, parent.height)
                clip: true
                spacing: 4
                verticalLayoutDirection: ListView.BottomToTop // linha 0 (fundo) embaixo, topo em cima
                model: editor.layers
                delegate: layerDelegate
                add: Transition {
                    NumberAnimation { property: "scale"; from: 0.4; to: 1; duration: root.theme.reduceMotion ? 0 : 260; easing.type: Easing.OutBack }
                }
                displaced: Transition {
                    NumberAnimation { properties: "x,y"; duration: root.theme.reduceMotion ? 0 : 220; easing.type: Easing.OutBack }
                }
                Connections {
                    target: editor
                    function onLayerStateChanged() { list.positionViewAtIndex(editor.currentLayerIndex, ListView.Contain) }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            FlipButton {
                objectName: "blendButton"
                implicitWidth: 78
                implicitHeight: 34
                cornerRadius: 10
                text: timeline.blendLabels[Math.max(0, timeline.blendModes.indexOf(timeline.currentLayerBlend))]
                active: timeline.currentLayerBlend !== "normal" || root.blendOpen
                onClicked: root.blendOpen = !root.blendOpen
            }
            FlipSlider {
                objectName: "opacitySlider"
                Layout.fillWidth: true
                value: editor.currentLayerOpacity
                onMoved: function (v) { editor.setLayerOpacity(editor.currentLayerId, v, true) }
                onReleased: editor.endLayerOpacityDrag()
            }
            Text {
                Layout.preferredWidth: 38
                text: Math.round(editor.currentLayerOpacity * 100) + "%"
                font.pixelSize: 12
                color: root.theme.inkSoft
            }
        }
        Flow {
            objectName: "blendChoices"
            visible: root.blendOpen
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: timeline.blendModes
                Rectangle {
                    required property int index
                    required property string modelData
                    objectName: "blend_" + modelData
                    width: label.implicitWidth + 16
                    height: 30
                    radius: 15
                    color: timeline.currentLayerBlend === modelData ? root.theme.blue : "white"
                    border.width: 1
                    border.color: root.theme.panelEdge
                    Text { id: label; anchors.centerIn: parent; text: timeline.blendLabels[parent.index]; font.pixelSize: 12; font.bold: true; color: timeline.currentLayerBlend === parent.modelData ? "white" : root.theme.ink }
                    TapHandler { onTapped: { timeline.setLayerBlend(editor.currentLayerId, parent.modelData); root.blendOpen = false } }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            FlipButton { objectName: "addLayerButton"; implicitWidth: 36; implicitHeight: 36; iconSize: 20; primary: true; icon: "plus"; onClicked: editor.addLayer() }
            FlipButton { objectName: "duplicateLayerButton"; implicitWidth: 36; implicitHeight: 36; iconSize: 20; icon: "duplicate"; onClicked: timeline.duplicateLayer(editor.currentLayerId) }
            FlipButton { objectName: "mergeLayerButton"; implicitWidth: 36; implicitHeight: 36; iconSize: 20; icon: "merge"; enabled: timeline.canMergeDown; onClicked: timeline.mergeLayerDown(editor.currentLayerId) }
            FlipButton { objectName: "deleteLayerButton"; implicitWidth: 36; implicitHeight: 36; iconSize: 20; icon: "trash"; danger: true; enabled: editor.canDeleteLayer; onClicked: editor.deleteLayer(editor.currentLayerId) }
            Item { Layout.fillWidth: true }
            FlipButton { objectName: "moveLayerUpButton"; implicitWidth: 36; implicitHeight: 36; iconSize: 20; icon: "chevronUp"; enabled: editor.currentLayerIndex < editor.layerCount - 1; onClicked: editor.moveLayerBy(editor.currentLayerId, 1) }
            FlipButton { objectName: "moveLayerDownButton"; implicitWidth: 36; implicitHeight: 36; iconSize: 20; icon: "chevronDown"; enabled: editor.currentLayerIndex > 0; onClicked: editor.moveLayerBy(editor.currentLayerId, -1) }
        }
    }
}
