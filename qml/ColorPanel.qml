import QtQuick
import QtQuick.Layouts
import FlipPad

// Cores: disco cromático (matiz no anel, saturação × brilho no quadrado), controles de saturação e brilho, código
// hexadecimal, cor anterior × atual, conta-gotas, cores recentes e paletas personalizadas. Arraste qualquer amostra até
// o desenho para preencher.
Rectangle {
    id: root
    signal closeRequested()
    readonly property Theme theme: Theme {}
    PaperPanel { seedKey: "ColorPanel" }

    radius: theme.radius
    color: "transparent" // o papel é o PaperPanel (ateliê)
    border.width: 0
    border.color: theme.panelEdge

    Item { // recorte com fundo opaco (o disco é pintado à parte; a camada precisa de fundo próprio)
        anchors.fill: parent
        anchors.margins: 12
        layer.enabled: true // recorta também os ícones vetoriais (o renderizador por software não recorta Shapes)
        Rectangle { anchors.fill: parent; color: root.theme.panel }
    Flickable {
        anchors.fill: parent
        clip: true
        contentHeight: content.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        ColumnLayout {
            id: content
            width: parent.width
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                FlipIcon { name: "palette"; size: 22; color: root.theme.ink }
                Text { Layout.fillWidth: true; text: qsTr("Cores"); font.pixelSize: 17; font.bold: true; color: root.theme.ink }
                FlipButton {
                    objectName: "eyedropperButton"
                    implicitWidth: 40; implicitHeight: 40; iconSize: 20
                    icon: "eyedropper"
                    onClicked: { brushes.startEyedropper(); root.closeRequested() }
                }
                FlipButton { implicitWidth: 36; implicitHeight: 36; iconSize: 18; icon: "close"; onClicked: root.closeRequested() }
            }
            ColorWheel {
                id: wheelItem
                objectName: "colorWheel"
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: Math.min(240, content.width)
                Layout.preferredHeight: Layout.preferredWidth
                hue: brushes.hue
                saturation: brushes.saturation
                value: brushes.brightness
                onEdited: brushes.setHsv(wheelItem.hue, wheelItem.saturation, wheelItem.value)
            }
            ValueSlider { objectName: "saturationSlider"; Layout.fillWidth: true; control: brushes.saturationControl }
            ValueSlider { objectName: "brightnessSlider"; Layout.fillWidth: true; control: brushes.brightnessControl }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Rectangle { // anterior | atual (tocar na anterior volta para ela)
                    width: 76
                    height: 36
                    radius: 10
                    clip: true
                    border.width: 1
                    border.color: root.theme.panelEdge
                    Row {
                        anchors.fill: parent
                        anchors.margins: 1
                        Rectangle { objectName: "previousColor"; Accessible.role: Accessible.Button; Accessible.name: qsTr("Voltar à cor anterior"); Accessible.focusable: true; Accessible.onPressAction: brushes.color = brushes.previousColor; width: parent.width / 2; height: parent.height; color: brushes.previousColor; TapHandler { onTapped: brushes.color = brushes.previousColor } }
                        Rectangle { width: parent.width / 2; height: parent.height; color: brushes.color }
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 36
                    radius: 10
                    color: "white"
                    border.width: 1
                    border.color: hexInput.acceptableInput || hexInput.activeFocus ? root.theme.panelEdge : root.theme.danger
                    TextInput {
                        id: hexInput
                        objectName: "hexInput"
                        Accessible.role: Accessible.EditableText
                        Accessible.name: qsTr("Código da cor")
                        anchors.fill: parent
                        anchors.margins: 8
                        verticalAlignment: TextInput.AlignVCenter
                        text: brushes.hex
                        font.pixelSize: 14
                        font.family: "monospace"
                        color: root.theme.ink
                        validator: RegularExpressionValidator { regularExpression: /#?([0-9A-Fa-f]{6}|[0-9A-Fa-f]{8})/ }
                        onEditingFinished: brushes.setHex(text) // Enter ou sair do campo; inválido = borda vermelha
                    }
                }
            }

            Text { visible: brushes.recentColors.length > 0; text: qsTr("Recentes"); font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
            Flow {
                Layout.fillWidth: true
                spacing: 5
                Repeater {
                    model: brushes.recentColors
                    Swatch { size: 30; swatchColor: modelData; selected: Qt.colorEqual(brushes.color, modelData) }
                }
            }

            Repeater { // paletas
                model: brushes.palettes
                ColumnLayout {
                    id: paletteBlock
                    property int paletteIndex: index
                    Layout.fillWidth: true
                    spacing: 4
                    RowLayout {
                        Layout.fillWidth: true
                        Text { Layout.fillWidth: true; text: modelData.name; elide: Text.ElideRight; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
                        FlipButton { objectName: "addToPalette" + paletteBlock.paletteIndex; implicitWidth: 32; implicitHeight: 32; iconSize: 16; icon: "plus"; label: qsTr("Guardar a cor atual em %1").arg(modelData.name); onClicked: brushes.addColorToPalette(paletteBlock.paletteIndex) }
                        FlipButton { implicitWidth: 32; implicitHeight: 32; iconSize: 16; icon: "trash"; label: qsTr("Apagar a paleta %1").arg(modelData.name); danger: true; visible: brushes.palettes.length > 1; onClicked: brushes.deletePalette(paletteBlock.paletteIndex) }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 5
                        Repeater {
                            model: modelData.colors
                            Swatch {
                                size: 30
                                swatchColor: modelData
                                selected: Qt.colorEqual(brushes.color, modelData)
                                onRemoveRequested: brushes.removeColorFromPalette(paletteBlock.paletteIndex, index)
                            }
                        }
                    }
                }
            }
            FlipButton { objectName: "newPaletteButton"; icon: "plus"; text: qsTr("Nova paleta"); onClicked: brushes.createPalette("") }
            Text { Layout.fillWidth: true; text: qsTr("Dica: arraste uma cor até o desenho para preencher. Segure uma cor da paleta para removê-la."); wrapMode: Text.Wrap; font.pixelSize: 11; color: root.theme.inkSoft }
        }
    }
    }
}
