import QtQuick
import QtQuick.Layouts

// Biblioteca de pincéis do FlipPad: categorias (com "Favoritos"), predefinições próprias, ajustes básicos do pincel atual,
// criar predefinição, exportar/importar no formato .flipbrush e restaurar os padrões. Os dados e as regras ficam no
// BrushController/BrushLibrary (C++); aqui é só apresentação.
Rectangle {
    id: root
    property string category: "Favoritos"
    signal closeRequested()
    readonly property Theme theme: Theme {}
    PaperPanel { seedKey: "BrushLibraryPanel" }
    readonly property var presets: (brushes.revision, brushes.presetId, brushes.activeTool, brushes.presetsIn(root.category))

    radius: theme.radius
    color: "transparent" // o papel é o PaperPanel (ateliê)
    border.width: 0
    border.color: theme.panelEdge

    Flickable {
        anchors.fill: parent
        anchors.margins: 12
        clip: true
        layer.enabled: true // recorta também os ícones vetoriais (o renderizador por software não recorta Shapes)
        contentHeight: content.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        ColumnLayout {
            id: content
            width: parent.width
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                FlipIcon { name: "brushes"; size: 22; color: root.theme.ink }
                Text { Layout.fillWidth: true; text: "Pincéis"; font.pixelSize: 17; font.bold: true; color: root.theme.ink }
                FlipButton { implicitWidth: 36; implicitHeight: 36; iconSize: 18; icon: "close"; onClicked: root.closeRequested() }
            }
            Flow { // categorias
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: brushes.categories
                    Rectangle {
                        objectName: "category_" + modelData
                        width: label.implicitWidth + 22
                        height: 32
                        radius: 16
                        color: root.category === modelData ? root.theme.blue : "white"
                        border.width: 1
                        border.color: root.category === modelData ? root.theme.blueDark : root.theme.panelEdge
                        Text {
                            id: label
                            anchors.centerIn: parent
                            text: modelData
                            font.pixelSize: 13
                            font.bold: true
                            color: root.category === modelData ? "white" : root.theme.ink
                        }
                        TapHandler { onTapped: root.category = modelData }
                    }
                }
            }
            Text {
                visible: root.presets.length === 0
                text: root.category === "Favoritos" ? "Toque na estrela de um pincel para favoritá-lo." : "Nenhum pincel aqui ainda."
                font.pixelSize: 13
                color: root.theme.inkSoft
            }
            GridLayout { // predefinições
                Layout.fillWidth: true
                columns: Math.max(1, Math.floor(width / 150))
                columnSpacing: 6
                rowSpacing: 6
                Repeater {
                    model: root.presets
                    Rectangle {
                        objectName: "preset_" + modelData.id
                        Layout.fillWidth: true
                        Layout.preferredHeight: 58
                        radius: 12
                        color: modelData.selected ? root.theme.blueSoft : "white"
                        opacity: modelData.usable ? 1 : 0.65
                        border.width: modelData.selected ? 2 : 1
                        border.color: modelData.selected ? root.theme.blue : root.theme.panelEdge
                        TapHandler { onTapped: Qt.callLater(brushes.selectPreset, modelData.id) } // depois do toque: a lista é refeita
                        Rectangle { // amostra do tamanho
                            anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            width: 8 + Math.sqrt(modelData.size) * 3
                            height: width
                            radius: modelData.smudge ? 4 : width / 2
                            color: modelData.smudge ? root.theme.inkSoft : root.theme.ink
                        }
                        Column {
                            anchors.left: parent.left
                            anchors.leftMargin: 44
                            anchors.right: star.left
                            anchors.verticalCenter: parent.verticalCenter
                            Text { width: parent.width; text: modelData.name; elide: Text.ElideRight; font.pixelSize: 13; font.bold: true; color: root.theme.ink }
                            Text { width: parent.width; text: modelData.category + (modelData.custom ? " · meu" : ""); elide: Text.ElideRight; font.pixelSize: 10; color: root.theme.inkSoft }
                        }
                        FlipIcon {
                            id: star
                            objectName: "star"
                            anchors.right: parent.right
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            name: modelData.favorite ? "starFilled" : "star"
                            size: 22
                            color: modelData.favorite ? root.theme.orange : root.theme.inkSoft
                            TapHandler { onTapped: Qt.callLater(brushes.toggleFavorite, modelData.id) }
                        }
                    }
                }
            }

            // criar, apagar, exportar
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 40
                    radius: 10
                    color: "white"
                    border.width: 1
                    border.color: root.theme.panelEdge
                    TextInput {
                        id: newName
                        objectName: "newPresetName"
                        anchors.fill: parent
                        anchors.margins: 10
                        verticalAlignment: TextInput.AlignVCenter
                        font.pixelSize: 13
                        color: root.theme.ink
                        maximumLength: 40
                        clip: true
                        Text { visible: newName.text === "" && !newName.activeFocus; text: "Nome do novo pincel"; font: newName.font; color: root.theme.inkSoft }
                    }
                }
                FlipButton { objectName: "savePresetButton"; text: "Criar"; primary: true; onClicked: { brushes.saveAsNewPreset(newName.text); newName.text = "" } }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                FlipButton { objectName: "deletePresetButton"; visible: brushes.presetIsCustom; text: "Apagar"; danger: true; onClicked: brushes.deletePreset(brushes.presetId) }
                FlipButton { objectName: "exportPresetButton"; icon: "export"; text: "Exportar este"; onClicked: brushes.exportCurrent() }
                FlipButton { objectName: "exportFavoritesButton"; icon: "export"; text: "Favoritos"; onClicked: brushes.exportFavorites() }
                FlipButton { objectName: "restoreBrushesButton"; icon: "restore"; text: "Padrões"; onClicked: brushes.restoreDefaults() }
            }

            // ajustes do pincel atual
            Text { text: "Ajustes de \"" + brushes.presetName + "\""; font.pixelSize: 14; font.bold: true; color: root.theme.ink }
            Repeater {
                model: brushes.paramControls
                ValueSlider { Layout.fillWidth: true; control: modelData }
            }
            RowLayout {
                visible: brushes.activeTool === "erase"
                Layout.fillWidth: true
                Text { Layout.fillWidth: true; text: "Borracha usa o formato do pincel de pintura"; wrapMode: Text.Wrap; font.pixelSize: 12; color: root.theme.ink }
                FlipButton { objectName: "eraserLinkButton"; text: brushes.eraserLinked ? "Sim" : "Não"; active: brushes.eraserLinked; onClicked: brushes.eraserLinked = !brushes.eraserLinked }
            }

            // importar: arquivos .flipbrush na pasta de troca
            Text { text: "Importar (.flipbrush em " + brushes.exchangeFolder + ")"; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere; font.pixelSize: 11; color: root.theme.inkSoft }
            Repeater {
                model: (brushes.revision, brushes.status, brushes.importableFiles())
                RowLayout {
                    Layout.fillWidth: true
                    Text { Layout.fillWidth: true; text: modelData.split("/").pop(); elide: Text.ElideMiddle; font.pixelSize: 13; color: root.theme.ink }
                    FlipButton { icon: "import"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; onClicked: Qt.callLater(brushes.importFile, modelData) }
                }
            }
            Text {
                objectName: "brushStatus"
                visible: brushes.status !== ""
                Layout.fillWidth: true
                text: brushes.status
                wrapMode: Text.Wrap
                font.pixelSize: 12
                color: root.theme.blueDark
            }
        }
    }
}
