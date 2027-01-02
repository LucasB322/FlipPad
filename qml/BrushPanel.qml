import QtQuick
import FlipPad 1.0

// Painel do pincel (substitui a antiga paleta fixa): pincel atual (abre a biblioteca), cor atual (abre o disco cromático),
// os dois controles principais — TAMANHO e OPACIDADE — da ferramenta selecionada, a intensidade da mistura, as cores
// recentes e a paleta ativa. Toda amostra pode ser arrastada até o desenho para preencher.
Rectangle {
    id: root
    property bool horizontal: false
    readonly property real sliderHeight: Math.max(120, Math.min(190, height - 300))
    property bool libraryOpen: false
    property bool colorOpen: false
    signal libraryRequested()
    signal colorRequested()
    readonly property Theme theme: Theme {}
    PaperPanel { seedKey: "BrushPanel" }
    readonly property bool smudging: brushes.activeTool === "smudge"
    readonly property var firstPalette: brushes.palettes.length > 0 ? brushes.palettes[0].colors : []

    color: "transparent" // o papel é o PaperPanel (ateliê)
    radius: theme.radius
    border.width: 0
    border.color: theme.panelEdge

    Component {
        id: header
        Row {
            spacing: 8
            Rectangle { // pincel atual
                objectName: "presetButton"
                width: root.horizontal ? 132 : 112
                height: 46
                radius: 12
                color: "transparent" // uma etiqueta de papel (as referências): o pincel atual, tocar abre a biblioteca
                PaperCard {
                    anchors.fill: parent
                    radius: 12
                    color: root.libraryOpen ? root.theme.blueSoft : root.theme.paper
                    edgeColor: root.libraryOpen ? root.theme.blue : root.theme.panelEdge
                    edgeWidth: root.libraryOpen ? 1.8 : 1.0
                    thickness: 2.5
                    press: presetTap.pressed ? 1 : 0
                    shadow: 2
                    highlight: true
                }
                Row {
                    anchors.fill: parent
                    anchors.margins: 6
                    anchors.bottomMargin: 9
                    spacing: 4
                    FlipIcon { anchors.verticalCenter: parent.verticalCenter; name: root.smudging ? "smudge" : "brushes"; size: 22; color: root.theme.iconInk }
                    Text {
                        objectName: "presetName"
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 30
                        text: brushes.activeTool === "erase" ? "Borracha\n" + brushes.presetName : brushes.presetName
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        font.pixelSize: 11
                        font.bold: true
                        color: root.theme.ink
                    }
                }
                TapHandler { id: presetTap; onTapped: root.libraryRequested() }
            }
            Swatch { // cor atual: tocar abre o disco; arrastar preenche
                objectName: "currentColor"
                size: 46
                swatchColor: brushes.color
                selected: root.colorOpen
                TapHandler { onTapped: root.colorRequested() }
            }
        }
    }

    // --- versão larga (coluna) ---------------------------------------------------------------
    Flickable {
        visible: !root.horizontal
        anchors.fill: parent
        anchors.margins: 10
        clip: true
        layer.enabled: true // recorta também os ícones vetoriais (o renderizador por software não recorta Shapes)
        contentHeight: column.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: column
            width: parent.width
            spacing: 10
            Loader { sourceComponent: header }
            Row {
                spacing: 8
                anchors.horizontalCenter: parent.horizontalCenter
                // painel baixo: réguas mais curtas, para a pasta de cores aparecer inteira (como nas referências)
                ValueSlider { objectName: "brushSizeSlider"; vertical: true; instrument: "tamanho"; inkColor: brushes.color; control: brushes.sizeControl; height: root.sliderHeight }
                ValueSlider { objectName: "brushOpacitySlider"; vertical: true; instrument: "opacidade"; inkColor: brushes.color; control: brushes.opacityControl; height: root.sliderHeight }
            }
            ValueSlider { objectName: "brushStrengthSlider"; width: parent.width; visible: root.smudging; control: brushes.strengthControl }
            Column { // Mega Update: o balde e os 3 tipos
                objectName: "bucketOptions"
                visible: stage.tool === "bucket"
                width: parent.width
                spacing: 6
                Text { text: "Balde"; font.pixelSize: 12; font.bold: true; color: root.theme.ink }
                Repeater {
                    model: brushes.fillModes
                    FlipButton {
                        objectName: "fillMode_" + modelData.id
                        width: parent.width
                        implicitHeight: 40
                        text: modelData.label
                        active: brushes.fillMode === modelData.id
                        onClicked: brushes.fillMode = modelData.id
                    }
                }
                Text {
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: brushes.fillModes[["region", "gaps", "all"].indexOf(brushes.fillMode)].note
                    font.pixelSize: 10
                    color: root.theme.inkSoft
                }
                ValueSlider { objectName: "fillToleranceSlider"; width: parent.width; control: brushes.fillToleranceControl }
                ValueSlider { objectName: "fillGapSlider"; width: parent.width; visible: brushes.fillMode === "gaps"; control: brushes.fillGapControl }
            }
            Item { // a PALETA: uma pasta de papel kraft com a aba do nome e os discos de cor (as imagens de referência)
                objectName: "paintPalette"
                width: parent.width
                height: paletteColumn.implicitHeight + 30
                PaperCard { // a aba da pasta, atrás do corpo (o nome da paleta)
                    x: 4
                    y: 0
                    width: Math.min(parent.width * 0.62, tabName.implicitWidth + 30)
                    height: 30
                    radius: 9
                    color: root.theme.tanDark
                    edgeColor: "#B89A70"
                    edgeWidth: 1
                    shadow: 0
                    Text { id: tabName; x: 12; y: 5; text: brushes.palettes.length > 0 ? brushes.palettes[0].name : "Paleta"; font.pixelSize: 12; font.weight: Font.DemiBold; color: "#5A4128" }
                }
                PaperCard {
                    y: 22
                    width: parent.width
                    height: parent.height - 22
                    radius: 12
                    textured: true
                    color: root.theme.tan
                    edgeColor: "#C9AB7F"
                    edgeWidth: 1
                    thickness: 2
                    shadow: 2.5
                    highlight: true
                }
                Column {
                    id: paletteColumn
                    x: 10
                    y: 30
                    width: parent.width - 20
                    spacing: 6
                    Text { text: "Recentes"; visible: brushes.recentColors.length > 0; font.pixelSize: 11; font.weight: Font.DemiBold; color: "#6B5134" }
                    Grid {
                        columns: 5
                        spacing: 5
                        Repeater {
                            model: brushes.recentColors.slice(0, 5) // uma linha: a paleta continua à vista
                            Swatch { size: 28; swatchColor: modelData; selected: Qt.colorEqual(brushes.color, modelData) }
                        }
                    }
                    Grid {
                        objectName: "paletteGrid"
                        columns: 5
                        spacing: 5
                        Repeater {
                            model: root.firstPalette
                            Swatch { size: 28; swatchColor: modelData; selected: Qt.colorEqual(brushes.color, modelData) }
                        }
                    }
                }
            }
        }
    }

    // --- versão compacta (linha): controles horizontais e cores que rolam -------------------------------
    Flickable {
        visible: root.horizontal
        anchors.fill: parent
        anchors.margins: 8
        clip: true
        layer.enabled: true // recorta também os ícones vetoriais (o renderizador por software não recorta Shapes)
        contentWidth: line.implicitWidth
        boundsBehavior: Flickable.StopAtBounds
        Row {
            id: line
            height: parent.height
            spacing: 10
            Loader { anchors.verticalCenter: parent.verticalCenter; sourceComponent: header }
            ValueSlider { anchors.verticalCenter: parent.verticalCenter; width: 150; instrument: "tamanho"; inkColor: brushes.color; control: brushes.sizeControl }
            ValueSlider { anchors.verticalCenter: parent.verticalCenter; width: 130; instrument: "opacidade"; inkColor: brushes.color; control: brushes.opacityControl }
            ValueSlider { anchors.verticalCenter: parent.verticalCenter; width: 130; visible: root.smudging; control: brushes.strengthControl }
            Repeater { // balde: os 3 tipos
                model: stage.tool === "bucket" ? brushes.fillModes : []
                FlipButton {
                    anchors.verticalCenter: parent.verticalCenter
                    implicitHeight: 38
                    text: modelData.label
                    active: brushes.fillMode === modelData.id
                    onClicked: brushes.fillMode = modelData.id
                }
            }
            Repeater {
                model: brushes.recentColors.length > 0 ? brushes.recentColors : root.firstPalette
                Swatch { anchors.verticalCenter: parent.verticalCenter; size: 34; swatchColor: modelData; selected: Qt.colorEqual(brushes.color, modelData) }
            }
        }
    }
}
