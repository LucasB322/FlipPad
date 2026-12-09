import QtQuick

// Ateliê (V.3 redesign): Pintar, Misturar e Apagar aparecem como os objetos (lápis, tinta misturada, borracha); a
// ferramenta em uso fica marcada (cartão azul-claro), sem esconder as cores da ilustração.
// Ferramentas: pintar, misturar (smudge), borracha, conta-gotas, selecionar, transformar, filtros (V.3 fase 5), mover
// desenho (inclusive para dentro/fora do Stage), mão (arrastar a vista) e limpar a camada atual. Cada botão chama uma operação real dos controladores; tamanho, opacidade
// e formato de cada ferramenta ficam no painel do pincel. Desfazer e refazer ficam na barra do Stage.
Rectangle {
    id: root
    property bool horizontal: false
    property bool filtersOpen: false
    signal filtersRequested()
    readonly property Theme theme: Theme {}
    PaperPanel { seedKey: "ToolPanel" }
    readonly property real size: horizontal ? 48 : 38 // duas colunas: as 10 ferramentas cabem mesmo com o Stage baixo

    color: "transparent" // o papel é o PaperPanel (ateliê)
    radius: theme.radius
    border.width: 0
    border.color: theme.panelEdge

    Flickable {
        anchors.fill: parent
        anchors.margins: 10
        clip: true
        layer.enabled: true // recorta também os ícones vetoriais (o renderizador por software não recorta Shapes)
        contentWidth: tools.implicitWidth
        contentHeight: tools.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        Grid {
            id: tools
            columns: root.horizontal ? 12 : 2
            spacing: root.horizontal ? 8 : 4

            FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "brushButton"; icon: "pencil"; art: "ferramentas/lapis.svg"; label: "Pintar"; active: stage.tool === "pencil"; onClicked: stage.selectTool("pencil") }
            FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "smudgeButton"; icon: "smudge"; art: "ferramentas/mistura.svg"; label: "Misturar"; active: stage.tool === "smudge"; onClicked: stage.selectTool("smudge") }
            FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "eraserButton"; icon: "eraser"; art: "ferramentas/borracha.svg"; label: "Apagar"; active: stage.tool === "eraser"; onClicked: stage.selectTool("eraser") }
            FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "eyedropperToolButton"; icon: "eyedropper"; art: "ferramentas/conta-gotas.svg"; label: "Conta-gotas"; active: stage.tool === "eyedropper"; onClicked: brushes.startEyedropper() }
            FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "selectToolButton"; icon: "select"; active: stage.tool === "select"; onClicked: stage.selectTool("select") }
            FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "transformToolButton"; icon: "transform"; active: stage.tool === "transform"; onClicked: selection.beginTransform() }
            FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "textToolButton"; icon: "text"; active: stage.tool === "text"; onClicked: stage.selectTool("text") }
            FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "moveToolButton"; icon: "move"; active: stage.tool === "move"; onClicked: stage.selectTool("move") }
            FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "handToolButton"; icon: "hand"; active: stage.tool === "hand"; onClicked: stage.selectTool("hand") }
            FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "filtersButton"; icon: "filter"; active: root.filtersOpen; onClicked: root.filtersRequested() }
            FlipButton {
                implicitWidth: root.size
                implicitHeight: root.size
                objectName: "clearButton"
                icon: "trash"
                danger: true
                enabled: !editor.currentCelEmpty && editor.drawBlockReason !== "locked"
                onClicked: editor.clearCel()
            }
        }
    }
}
