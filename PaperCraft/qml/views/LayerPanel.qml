import QtQuick
import QtQuick.Layouts
import FlipPad 1.0
import PaperCraft 1.0

// AS CAMADAS (PaperCraft): uma bandeja de papelão com uma ficha de cartolina por camada, do topo (cima) para o fundo
// (baixo). Cada ficha tem visibilidade, miniatura do quadro atual, nome (duplo clique renomeia) e o cadeado; a camada
// selecionada fica azul e recebe o desenho. Embaixo, a mesclagem e a opacidade numa ficha, e as ações.
Item {
    id: root
    property bool blendOpen: false
    property bool editing: false // true enquanto um nome está sendo digitado (desliga atalhos de teclado)
    readonly property bool roomy: Access.bigTargets || Access.iconLabels // botões maiores: as ações em duas fileiras
    readonly property Theme theme: Theme {}
    Slab {
        id: tray
        anchors.fill: parent
        material: "papelao"
        color: root.theme.kraft
        sideColor: root.theme.kraftWall
        floorColor: root.theme.kraftFloor
        thickness: root.theme.wall
        radius: 15
        recess: 9
        rim: 8
    }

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
            height: Math.round(Math.max(44 * Access.targetScale, 24 + 20 * Access.textScale))
            color: "transparent" // a linha é a ficha abaixo
            Accessible.role: Accessible.ListItem
            Accessible.name: qsTr("Camada %1").arg(row.layerName) + ", " + qsTr("%1 de %2").arg(editor.layerCount - row.index).arg(editor.layerCount)
                             + (row.layerContent === "image" ? ", " + qsTr("imagem") : row.layerContent === "video" ? ", " + qsTr("vídeo") : "")
                             + (row.layerVisible ? "" : ", " + qsTr("oculta")) + (row.layerLocked ? ", " + qsTr("bloqueada") : "")
                             + (row.layerOpacity < 0.995 ? ", " + qsTr("opacidade %1%").arg(Math.round(row.layerOpacity * 100)) : "")
            Accessible.description: row.selected ? qsTr("Aperte para renomear") : qsTr("Aperte para desenhar nesta camada")
            Accessible.checkable: true
            Accessible.checked: row.selected
            Accessible.focusable: true
            Accessible.onPressAction: row.selected ? row.startRenaming() : editor.selectLayer(row.layerId)
            function startRenaming() {
                editor.selectLayer(row.layerId)
                nameEdit.text = row.layerName
                nameEdit.visible = true
                root.editing = true
                nameEdit.forceActiveFocus()
                nameEdit.selectAll()
            }
            Slab { // a ficha: a escolhida é azul e fica um pouco mais alta que as outras
                anchors.fill: parent
                z: -1
                radius: 9
                variant: row.index
                color: row.selected ? root.theme.blueSoft : root.theme.paper
                sideColor: row.selected ? root.theme.blueWall : root.theme.cardWall
                accent: row.selected && Access.strongOutlines ? root.theme.blueDark : "transparent"
                accentWidth: row.selected && Access.strongOutlines ? 3 : 0
                thickness: 4.5
                elevation: row.selected ? 3 : 0
            }

            MouseArea { anchors.fill: parent; onClicked: editor.selectLayer(row.layerId) }

            RowLayout {
                anchors.fill: parent
                anchors.margins: 4
                anchors.rightMargin: 6
                anchors.bottomMargin: 7 // a parede da ficha
                spacing: Math.round(5 * Access.gap)
                opacity: row.layerVisible ? 1.0 : 0.55

                FlipButton {
                    objectName: "layerVisibleButton"
                    Layout.preferredWidth: Math.round(32 * Access.targetScale)
                    Layout.preferredHeight: Math.round(31 * Access.targetScale)
                    label: qsTr("%1: visível").arg(row.layerName)
                    iconSize: 18
                    cornerRadius: 8
                    icon: row.layerVisible ? "eye" : "eyeOff"
                    active: row.layerVisible
                    faceColor: root.theme.creamDark
                    onClicked: editor.setLayerVisible(row.layerId, !row.layerVisible)
                }
                Item { // vaga fixa (50 × 31): 16:9, 21:9, 1:1 e 9:16 cabem inteiros, sem estourar a linha
                    objectName: "layerThumbSlot"
                    Layout.preferredWidth: 50
                    Layout.preferredHeight: 31
                    readonly property real aspect: editor.canvasWidth / Math.max(1, editor.canvasHeight)
                    Rectangle { // a sombra da folhinha na ficha
                        anchors.fill: thumb
                        anchors.topMargin: 2
                        anchors.leftMargin: 1
                        anchors.rightMargin: -1.5
                        anchors.bottomMargin: -2
                        color: "#30402008"
                    }
                    Rectangle {
                        id: thumb
                        objectName: "layerThumb"
                        anchors.centerIn: parent
                        width: Math.round(Math.min(parent.width, parent.height * parent.aspect))
                        height: Math.round(Math.min(parent.height, parent.width / parent.aspect))
                        color: root.theme.paper
                        border.width: 1
                        border.color: root.theme.panelEdge
                        SharpThumbnail {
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
                            Accessible.ignored: true
                            visible: !nameEdit.visible
                            width: parent.width
                            text: row.layerName
                            elide: Text.ElideRight
                            fontSizeMode: Text.HorizontalFit // um nome um pouco maior que o lugar encolhe antes de ser cortado
                            minimumPixelSize: Math.min(11, Math.round(14 * Access.textScale)) // "Personagem" escolhida (em negrito) cabe
                            font.pixelSize: Math.round(14 * Access.textScale)
                            font.bold: row.selected
                            color: root.theme.ink
                        }
                        TextInput {
                            id: nameEdit
                            Accessible.role: Accessible.EditableText
                            Accessible.name: qsTr("Nome da camada")
                            visible: false
                            width: parent.width
                            font.pixelSize: Math.round(14 * Access.textScale)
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
                            spacing: Math.round(6 * Access.gap)
                            Text {
                                Accessible.ignored: true
                                text: Math.round(row.layerOpacity * 100) + "%"
                                    + (row.layerContent === "image" ? " · " + qsTr("imagem") : row.layerContent === "video" ? " · " + qsTr("vídeo") : "")
                                font.pixelSize: Math.round(11 * Access.textScale)
                                color: root.theme.inkSoft
                            }
                            Rectangle { // efeitos ligados na camada (tocar abre os efeitos)
                                objectName: "layerFxBadge"
                                visible: row.layerEffects > 0
                                width: fxText.implicitWidth + 10
                                height: 15
                                radius: 5
                                color: root.theme.kindEffects
                                Text { id: fxText; Accessible.ignored: true; anchors.centerIn: parent; text: "fx " + row.layerEffects; font.pixelSize: Math.round(10 * Access.textScale); font.bold: true; color: root.theme.ink }
                            }
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: editor.selectLayer(row.layerId)
                        onDoubleClicked: row.startRenaming()
                    }
                }
                FlipButton {
                    objectName: "layerLockButton"
                    Layout.preferredWidth: Math.round(32 * Access.targetScale)
                    Layout.preferredHeight: Math.round(31 * Access.targetScale)
                    label: qsTr("%1: bloqueada").arg(row.layerName)
                    iconSize: 18
                    cornerRadius: 8
                    icon: row.layerLocked ? "lock" : "unlock"
                    active: row.layerLocked
                    faceColor: "#E9CDA5" // o cadeado num papel bege, como nas referências
                    iconColor: "#8A5A26"
                    onClicked: editor.setLayerLocked(row.layerId, !row.layerLocked)
                }
            }
        }
    }

    Slab { // o título numa etiqueta de papel, presa na borda da bandeja
        x: 14
        y: 3
        width: title.implicitWidth + 22
        height: Math.round(26 * (0.4 + 0.6 * Access.textScale))
        thickness: 3
        radius: 6
        color: root.theme.night ? root.theme.paper : "#F7EEDB"
        Row {
            id: title
            anchors.centerIn: parent
            spacing: Math.round(6 * Access.gap)
            FlipIcon { anchors.verticalCenter: parent.verticalCenter; name: "layers"; size: 16; color: root.theme.iconSave }
            Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Camadas"); font.pixelSize: Math.round(14 * Access.textScale); font.bold: true; color: root.theme.ink }
        }
    }
    HelpButton { topic: "layers"; anchors.right: parent.right; anchors.rightMargin: 16; y: 3 }
    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 13
        anchors.rightMargin: 15
        anchors.topMargin: Math.round(32 * (0.45 + 0.55 * Math.max(Access.textScale, Access.targetScale)))
        anchors.bottomMargin: tray.wallY + 11
        spacing: Math.round(5 * Access.gap)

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
                spacing: Math.round(3 * Access.gap)
                verticalLayoutDirection: ListView.BottomToTop // linha 0 (fundo) embaixo, topo em cima
                model: editor.layers
                delegate: layerDelegate
                // uma ficha nova aparece no lugar e as outras deslizam para dar espaço (sem quique)
                add: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: root.theme.quick } }
                displaced: Transition { NumberAnimation { properties: "x,y"; duration: root.theme.normal; easing.type: Easing.OutCubic } }
                Connections {
                    target: editor
                    function onLayerStateChanged() { list.positionViewAtIndex(editor.currentLayerIndex, ListView.Contain) }
                }
            }
        }

        Slab { // a mesclagem e a opacidade da camada atual, numa ficha
            Layout.fillWidth: true
            Layout.preferredHeight: Math.round(40 * Access.targetScale)
            color: root.theme.panel
            sideColor: root.theme.cardWall
            thickness: 4
            radius: 9
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 6
                anchors.rightMargin: 6
                spacing: Math.round(6 * Access.gap)
                FlipButton {
                    objectName: "blendButton"
                    implicitWidth: Math.round(78 * Math.max(Access.targetScale, 0.4 + 0.6 * Access.textScale))
                    implicitHeight: Math.round(31 * Access.targetScale)
                    cornerRadius: 7
                    text: timeline.blendLabels[Math.max(0, timeline.blendModes.indexOf(timeline.currentLayerBlend))]
                    label: qsTr("Mesclagem da camada: %1").arg(text)
                    active: timeline.currentLayerBlend !== "normal" || root.blendOpen
                    onClicked: root.blendOpen = !root.blendOpen
                }
                FlipSlider {
                    objectName: "opacitySlider"
                    title: qsTr("Opacidade da camada")
                    Layout.fillWidth: true
                    value: editor.currentLayerOpacity
                    onMoved: function (v) { editor.setLayerOpacity(editor.currentLayerId, v, true) }
                    onReleased: editor.endLayerOpacityDrag()
                }
                Text {
                    Accessible.ignored: true
                    Layout.preferredWidth: Math.max(implicitWidth, Math.round(34 * Access.textScale)) // (as fontes largas passam de 34)
                    horizontalAlignment: Text.AlignRight
                    text: Math.round(editor.currentLayerOpacity * 100) + "%"
                    font.pixelSize: Math.round(12 * Access.textScale)
                    font.weight: Font.DemiBold
                    color: root.theme.ink
                }
            }
        }
        Flow {
            objectName: "blendChoices"
            visible: root.blendOpen
            Layout.fillWidth: true
            spacing: Math.round(4 * Access.gap)
            Repeater {
                model: timeline.blendModes
                Rectangle {
                    required property int index
                    required property string modelData
                    objectName: "blend_" + modelData
                    width: label.implicitWidth + 16
                    height: Math.round(28 * Math.max(Access.targetScale, Access.textScale * 0.9))
                    radius: 7
                    color: timeline.currentLayerBlend === modelData ? root.theme.action : root.theme.paper
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: timeline.blendLabels[index]
                    Accessible.checkable: true
                    Accessible.checked: timeline.currentLayerBlend === modelData
                    Accessible.focusable: true
                    Accessible.onPressAction: choose()
                    function choose() { Sounds.play("rascunho"); timeline.setLayerBlend(editor.currentLayerId, modelData); root.blendOpen = false }
                    border.width: 1
                    border.color: root.theme.tanDark
                    Text { id: label; Accessible.ignored: true; anchors.centerIn: parent; text: timeline.blendLabels[parent.index]; font.pixelSize: Math.round(12 * Access.textScale); font.bold: true; color: timeline.currentLayerBlend === parent.modelData ? "white" : root.theme.ink }
                    TapHandler { onTapped: parent.choose() }
                }
            }
        }

        GridLayout {
            id: actions
            Layout.fillWidth: true
            columns: root.roomy ? 3 : 7
            readonly property real spacing: Math.round(3 * Access.gap)
            columnSpacing: spacing
            rowSpacing: 5
            // cabem em qualquer largura do painel; maiores, em duas fileiras de três
            readonly property real cell: root.roomy ? Math.floor((root.width - 28 - 2 * spacing) / 3) : Math.min(35, Math.floor((root.width - 28 - 6 * spacing) / 6))
            readonly property real tall: Math.round(34 * Access.targetScale) + (Access.iconLabels ? 14 : 0)
            FlipButton { objectName: "addLayerButton"; label: qsTr("Nova camada"); caption: qsTr("Nova"); implicitWidth: actions.cell; implicitHeight: actions.tall; iconSize: 19; primary: true; icon: "plus"; onClicked: editor.addLayer() }
            FlipButton { objectName: "duplicateLayerButton"; label: qsTr("Duplicar a camada"); caption: qsTr("Duplicar"); implicitWidth: actions.cell; implicitHeight: actions.tall; iconSize: 19; icon: "duplicate"; iconColor: root.theme.iconSave; onClicked: timeline.duplicateLayer(editor.currentLayerId) }
            FlipButton { objectName: "mergeLayerButton"; label: qsTr("Combinar com a camada de baixo"); caption: qsTr("Combinar"); implicitWidth: actions.cell; implicitHeight: actions.tall; iconSize: 19; icon: "merge"; iconColor: root.theme.iconGreen; enabled: timeline.canMergeDown; onClicked: timeline.mergeLayerDown(editor.currentLayerId) }
            FlipButton { objectName: "deleteLayerButton"; label: qsTr("Excluir a camada"); caption: qsTr("Excluir"); implicitWidth: actions.cell; implicitHeight: actions.tall; iconSize: 19; icon: "trash"; danger: true; enabled: editor.canDeleteLayer; onClicked: { const id = editor.currentLayerId; Access.confirm(qsTr("Excluir a camada %1, com os desenhos de todos os quadros?").arg(timeline.currentLayerName), qsTr("Excluir"), () => editor.deleteLayer(id)) } }
            Item { visible: !root.roomy; Layout.fillWidth: true }
            FlipButton { objectName: "moveLayerUpButton"; label: qsTr("Subir a camada"); caption: qsTr("Subir"); implicitWidth: actions.cell; implicitHeight: actions.tall; iconSize: 19; icon: "chevronUp"; enabled: editor.currentLayerIndex < editor.layerCount - 1; onClicked: editor.moveLayerBy(editor.currentLayerId, 1) }
            FlipButton { objectName: "moveLayerDownButton"; label: qsTr("Descer a camada"); caption: qsTr("Descer"); implicitWidth: actions.cell; implicitHeight: actions.tall; iconSize: 19; icon: "chevronDown"; enabled: editor.currentLayerIndex > 0; onClicked: editor.moveLayerBy(editor.currentLayerId, -1) }
        }
    }
}
