import QtQuick
import PaperCraft 1.0

// A BARRA DE APOIO (Configurações > Acessibilidade > Mobilidade): o que mais se usa no editor numa fileira só, na beira escolhida,
// para trabalhar com uma mão, sem arrastar e sem gestos de dois dedos. Tem o seu lugar na mesa: não cobre o desenho.
Item {
    id: root
    property bool upright: true // em pé (de lado) ou deitada (embaixo)
    readonly property Theme theme: Theme {}
    readonly property real side: Math.round(48 * Access.targetScale)
    readonly property real gap: Math.round(6 * Access.gap)
    property real along: 400 // o comprimento da beira onde ela fica (a tela informa)
    property real across: 1000 // e o outro lado da tela: numa tela estreita fica uma fileira só, para sobrar desenho
    readonly property var keys: ["undo", "redo", "previous", "play", "next", "add", "swap", "zoomIn", "zoomOut", "fit", "taller", "shorter", "describe"]
    readonly property real run: root.along - (root.upright ? 21 : 16) + root.gap
    readonly property int lines: Math.max(1, Math.min(2, Math.ceil(root.keys.length * (root.side + root.gap) / Math.max(1, root.run)), Math.floor(root.across * 0.15 / (root.side + root.gap)))) // fileiras
    readonly property real thick: root.lines * (root.side + root.gap) - root.gap + 18
    property string keyboardRegion: "assist"
    Accessible.role: Accessible.ToolBar
    Accessible.name: qsTr("Barra de apoio")
    signal describeRequested()
    signal timelineRequested(int step) // +1 mais alta, -1 mais baixa
    width: root.upright ? root.thick : root.along
    height: root.upright ? root.along : root.thick

    readonly property bool erasing: stage.tool === "eraser"
    function iconOf(key) {
        switch (key) {
        case "previous": return "chevronLeft"
        case "next": return "chevronRight"
        case "add": return "plus"
        case "play": return editor.playing ? "pause" : "play"
        case "swap": return root.erasing ? "pencil" : "eraser"
        case "taller": return "rowsMore"
        case "shorter": return "rowsLess"
        case "describe": return "speaker"
        }
        return key // undo, redo, zoomIn, zoomOut, fit
    }
    function nameOf(key) {
        switch (key) {
        case "undo": return editor.canUndo ? qsTr("Desfazer: %1").arg(editor.undoText) : qsTr("Desfazer")
        case "redo": return editor.canRedo ? qsTr("Refazer: %1").arg(editor.redoText) : qsTr("Refazer")
        case "previous": return qsTr("Quadro anterior")
        case "play": return editor.playing ? qsTr("Pausar") : qsTr("Tocar")
        case "next": return qsTr("Próximo quadro")
        case "add": return qsTr("Novo quadro")
        case "swap": return root.erasing ? qsTr("Pegar o pincel") : qsTr("Pegar a borracha")
        case "zoomIn": return qsTr("Aproximar")
        case "zoomOut": return qsTr("Afastar")
        case "fit": return qsTr("Mostrar o quadro inteiro")
        case "taller": return qsTr("Timeline mais alta")
        case "shorter": return qsTr("Timeline mais baixa")
        case "describe": return qsTr("Descrever este quadro")
        }
        return ""
    }
    function shortNameOf(key) { // embaixo do ícone (Nomes nos ícones); "" = o nome inteiro já é curto
        switch (key) {
        case "undo": return qsTr("Desfazer")
        case "redo": return qsTr("Refazer")
        case "swap": return root.erasing ? qsTr("Pincel") : qsTr("Borracha")
        case "fit": return qsTr("Ver tudo")
        case "taller": return qsTr("Mais alta")
        case "shorter": return qsTr("Mais baixa")
        case "describe": return qsTr("Descrever")
        }
        return ""
    }
    function perform(key) {
        switch (key) {
        case "undo": return editor.undo()
        case "redo": return editor.redo()
        case "previous": return editor.previousFrame()
        case "play": return editor.togglePlayback()
        case "next": return editor.nextFrame()
        case "add": return timeline.addFrame()
        case "swap": return stage.selectTool(root.erasing ? "pencil" : "eraser")
        case "zoomIn": return stage.viewport.zoomIn()
        case "zoomOut": return stage.viewport.zoomOut()
        case "fit": return stage.viewport.fit()
        case "taller": return root.timelineRequested(1)
        case "shorter": return root.timelineRequested(-1)
        case "describe": return root.describeRequested()
        }
    }
    Slab {
        anchors.fill: parent
        material: "papelao"
        color: root.theme.kraft
        sideColor: root.theme.kraftWall
        thickness: 6
        radius: 11
    }
    Flickable { // o que não couber rola
        id: flick
        anchors.fill: parent
        anchors.margins: 7
        anchors.bottomMargin: 12
        clip: true
        contentWidth: root.upright ? width : row.width
        contentHeight: root.upright ? row.height : height
        interactive: root.upright ? contentHeight > height + 1 : contentWidth > width + 1
        flickableDirection: root.upright ? Flickable.VerticalFlick : Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        Flow {
            id: row
            width: root.upright ? flick.width : Math.ceil(root.keys.length / root.lines) * (root.side + spacing)
            spacing: root.gap
            Repeater {
                model: root.keys
                FlipButton {
                    required property string modelData
                    objectName: "assist_" + modelData
                    implicitWidth: root.side
                    implicitHeight: root.side
                    iconSize: 22
                    icon: root.iconOf(modelData)
                    label: root.nameOf(modelData)
                    caption: root.shortNameOf(modelData)
                    enabled: modelData === "undo" ? editor.canUndo : modelData === "redo" ? editor.canRedo : true
                    onClicked: root.perform(modelData)
                }
            }
        }
    }
}
