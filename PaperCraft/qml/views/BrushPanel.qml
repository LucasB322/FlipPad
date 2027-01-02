import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// O PINCEL (PaperCraft): uma ficha de cartolina sobre uma placa de papelão. Pincel atual (abre a biblioteca), cor atual
// (abre o disco cromático), TAMANHO e OPACIDADE da ferramenta selecionada, a intensidade da mistura, as cores recentes e a
// paleta ativa numa bandejinha de papelão. Toda amostra pode ser arrastada até o desenho para preencher.
// Os controles são os da versão atual (SliderControl e BrushController, em C++).
Item {
    id: root
    property bool horizontal: false
    readonly property bool low: !horizontal && height < 190 // celular deitado: as réguas deitam e tudo cabe sem rolar
    readonly property bool tight: horizontal && width < 540 // celular em pé: as duas réguas empilhadas, à vista sem rolar
    readonly property real sliderHeight: Math.max(98, Math.min(180, height - 236))
    property bool libraryOpen: false
    property bool colorOpen: false
    signal libraryRequested()
    signal colorRequested()
    readonly property Theme theme: Theme {}
    readonly property bool smudging: brushes.activeTool === "smudge"
    readonly property var firstPalette: brushes.palettes.length > 0 ? brushes.palettes[0].colors : []

    Slab { // a placa de papelão embaixo
        id: base
        anchors.fill: parent
        material: root.horizontal ? "cartolina" : "papelao"
        color: root.horizontal ? root.theme.panel : root.theme.kraft
        sideColor: root.horizontal ? root.theme.cardWall : root.theme.kraftWall
        thickness: root.horizontal || root.low ? 7 : root.theme.wall
        radius: root.horizontal ? 12 : 15
        Slab { // a ficha de cartolina por cima
            id: sheet
            visible: !root.horizontal
            x: root.low ? 6 : 7
            y: root.low ? 4 : 6
            width: parent.width - 2 * x + 1
            height: parent.height - 2 * y - 1
            color: root.theme.panel
            sideColor: root.theme.cardWall
            thickness: root.low ? 4 : 5
            radius: 11
        }
    }

    Component {
        id: header
        Row {
            spacing: root.horizontal ? 8 : 9
            Item { // pincel atual: uma ficha (tocar abre a biblioteca)
                objectName: "presetButton"
                width: root.horizontal && !root.tight ? 132 : 98
                height: root.horizontal ? 46 : Math.round((root.low ? 42 : 46) + (Access.textScale - 1) * 24)
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Pincel atual: %1").arg(brushes.presetName)
                Accessible.description: qsTr("Abre a biblioteca de pincéis")
                Accessible.focusable: true
                Accessible.onPressAction: ask()
                function ask() { Sounds.play("rascunho"); root.libraryRequested() }
                Slab {
                    anchors.fill: parent
                    radius: 10
                    color: root.libraryOpen ? root.theme.blueSoft : root.theme.paper
                    sideColor: root.libraryOpen ? root.theme.blueWall : root.theme.cardWall
                    thickness: 5
                    press: presetTap.pressed ? 1 : (root.libraryOpen ? 0.42 : 0)
                    Behavior on press { enabled: !gestures.reduceMotion; NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
                }
                Row {
                    anchors.fill: parent
                    anchors.margins: 6
                    anchors.bottomMargin: 9
                    spacing: Math.round(4 * Access.gap)
                    FlipIcon { anchors.verticalCenter: parent.verticalCenter; name: root.smudging ? "smudge" : "brushes"; size: 22; color: root.theme.iconInk }
                    Text {
                        objectName: "presetName"
                        Accessible.ignored: true
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 30
                        height: parent.height
                        verticalAlignment: Text.AlignVCenter
                        fontSizeMode: Text.Fit
                        minimumPixelSize: 9
                        text: brushes.activeTool === "erase" ? qsTr("Borracha") + "\n" + brushes.presetName : brushes.presetName
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        lineHeight: root.low ? 0.86 : 1 // deitado, as duas linhas do nome cabem na ficha baixa
                        font.pixelSize: Math.round(11 * Access.textScale)
                        font.bold: true
                        color: root.theme.ink
                    }
                }
                TapHandler { id: presetTap; margin: Access.touchMargin / 2; onTapped: parent.ask() }
            }
            Swatch { // cor atual: tocar abre o disco; arrastar preenche
                objectName: "currentColor"
                size: root.horizontal ? 42 : (root.low ? 36 : 40)
                anchors.verticalCenter: parent.verticalCenter
                swatchColor: brushes.color
                selected: root.colorOpen
                title: qsTr("Cor atual: %1. Abre a roda de cores").arg((Atelier.language, Reader.colorName(brushes.color)))
                onPicked: root.colorRequested()
            }
        }
    }

    // --- versão larga (coluna) ---------------------------------------------------------------
    Flickable {
        visible: !root.horizontal
        x: 15
        y: root.low ? 9 : 14
        width: sheet.surface.width - 16
        height: sheet.surface.height - (root.low ? 8 : 14)
        clip: true
        contentHeight: column.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: column
            width: parent.width
            spacing: root.low ? 4 : 7
            Loader { sourceComponent: header }
            ValueSlider { visible: root.low; width: parent.width; inline: true; instrument: "tamanho"; inkColor: brushes.color; control: brushes.sizeControl }
            ValueSlider { visible: root.low; width: parent.width; inline: true; instrument: "opacidade"; inkColor: brushes.color; control: brushes.opacityControl }
            Row {
                visible: !root.low
                spacing: Math.round(6 * Access.gap)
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
                spacing: Math.round(6 * Access.gap)
                Text { text: qsTr("Balde"); font.pixelSize: Math.round(12 * Access.textScale); font.bold: true; color: root.theme.ink }
                Repeater {
                    model: brushes.fillModes
                    FlipButton {
                        objectName: "fillMode_" + modelData.id
                        width: parent.width
                        implicitHeight: Math.round(40 * Access.targetScale)
                        text: modelData.label
                        active: brushes.fillMode === modelData.id
                        onClicked: brushes.fillMode = modelData.id
                    }
                }
                Text {
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: brushes.fillModes[["region", "gaps", "all"].indexOf(brushes.fillMode)].note
                    font.pixelSize: Math.round(10 * Access.textScale)
                    color: root.theme.inkSoft
                }
                ValueSlider { objectName: "fillToleranceSlider"; width: parent.width; control: brushes.fillToleranceControl }
                ValueSlider { objectName: "fillGapSlider"; width: parent.width; visible: brushes.fillMode === "gaps"; control: brushes.fillGapControl }
            }
            Item { // a PALETA: uma bandejinha de papelão com os discos de cor; o nome numa tira de papel
                objectName: "paintPalette"
                width: parent.width
                height: paletteColumn.implicitHeight + 26 + well.wallY
                Slab {
                    id: well
                    anchors.fill: parent
                    material: "papelao"
                    color: root.theme.kraft
                    sideColor: root.theme.kraftWall
                    floorColor: "#B78B55"
                    thickness: 5
                    recess: 4
                    rim: 5
                    radius: 10
                }
                Column {
                    id: paletteColumn
                    x: Math.max(8, (well.surface.width - width) / 2 + 1)
                    y: 14
                    spacing: Math.round(6 * Access.gap)
                    readonly property real disc: Access.bigTargets ? 25 : 22
                    readonly property int across: Math.max(3, Math.min(5, Math.floor((well.width - 18 + Math.round(5 * Access.gap)) / (disc + Math.round(5 * Access.gap)))))
                    Tag { text: brushes.palettes.length > 0 ? brushes.palettes[0].name : qsTr("Paleta") }
                    Grid {
                        objectName: "paletteGrid"
                        columns: paletteColumn.across
                        spacing: Math.round(5 * Access.gap)
                        Repeater {
                            model: root.firstPalette
                            Swatch { size: paletteColumn.disc; swatchColor: modelData; selected: Qt.colorEqual(brushes.color, modelData) }
                        }
                    }
                    Tag { visible: brushes.recentColors.length > 0; text: qsTr("Recentes") }
                    Grid {
                        visible: brushes.recentColors.length > 0
                        columns: paletteColumn.across
                        spacing: Math.round(5 * Access.gap)
                        Repeater {
                            model: brushes.recentColors.slice(0, paletteColumn.across) // uma linha
                            Swatch { size: paletteColumn.disc; swatchColor: modelData; selected: Qt.colorEqual(brushes.color, modelData) }
                        }
                    }
                }
            }
        }
    }

    HelpButton { topic: "brushes"; visible: Access.helpButtons && !root.horizontal && !root.low; anchors.right: parent.right; anchors.rightMargin: 3; y: -5; z: 3 }

    // --- versão compacta (linha): controles horizontais e cores que rolam -------------------------------
    Flickable {
        visible: root.horizontal
        x: 8
        y: root.tight ? 0 : 2
        width: base.surface.width - 16
        height: base.surface.height - (root.tight ? 0 : 4)
        clip: true
        contentWidth: line.implicitWidth
        boundsBehavior: Flickable.StopAtBounds
        Row {
            id: line
            height: parent.height
            spacing: Math.round(10 * Access.gap)
            Loader { id: lineHeader; anchors.verticalCenter: parent.verticalCenter; sourceComponent: header }
            Column {
                visible: root.tight
                anchors.verticalCenter: parent.verticalCenter
                ValueSlider { width: Math.max(140, base.surface.width - 28 - lineHeader.width); inline: true; instrument: "tamanho"; inkColor: brushes.color; control: brushes.sizeControl }
                ValueSlider { width: Math.max(140, base.surface.width - 28 - lineHeader.width); inline: true; instrument: "opacidade"; inkColor: brushes.color; control: brushes.opacityControl }
            }
            ValueSlider { visible: !root.tight; anchors.verticalCenter: parent.verticalCenter; width: 150; instrument: "tamanho"; inkColor: brushes.color; control: brushes.sizeControl }
            ValueSlider { visible: !root.tight; anchors.verticalCenter: parent.verticalCenter; width: 130; instrument: "opacidade"; inkColor: brushes.color; control: brushes.opacityControl }
            ValueSlider { anchors.verticalCenter: parent.verticalCenter; width: 130; visible: root.smudging; control: brushes.strengthControl }
            Repeater { // balde: os 3 tipos
                model: stage.tool === "bucket" ? brushes.fillModes : []
                FlipButton {
                    anchors.verticalCenter: parent.verticalCenter
                    implicitHeight: Math.round(38 * Access.targetScale)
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
