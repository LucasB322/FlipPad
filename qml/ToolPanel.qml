import QtQuick

// Ateliê (V.3 redesign; Parte 3: grupos Desenhar, Selecionar e Criar): Pintar, Misturar e Apagar aparecem como os
// objetos (lápis, tinta misturada, borracha); a ferramenta em uso fica marcada (cartão azul-claro).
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
    property real rowSize: 48 // na fileira (celular): o tamanho dos botões; em pé, um pouco menores (as referências)
    readonly property real size: horizontal ? rowSize : 38 // duas colunas: as 12 ferramentas cabem mesmo com o Stage baixo
    readonly property bool captions: !horizontal && height >= 430 // o nome dos grupos, quando sobra altura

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
        // Parte 3: as ferramentas agrupadas pela finalidade (Desenhar, Selecionar, Criar), com um nome curto em cada grupo
        // (na coluna) ou um traço separando os grupos (na fileira do celular). Cada botão tem nome para leitores de tela.
        Grid {
            id: tools
            columns: root.horizontal ? 99 : 1
            spacing: root.horizontal ? 10 : 8
            Column {
                spacing: 3
                Text { visible: root.captions; text: "Desenhar"; font.pixelSize: root.theme.textCaption; font.bold: true; color: root.theme.inkSoft }
                Grid {
                    columns: root.horizontal ? 5 : 2
                    spacing: root.horizontal ? 8 : 4
                    FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "brushButton"; icon: "pencil"; art: "ferramentas/lapis.svg"; label: "Pintar"; active: stage.tool === "pencil"; onClicked: stage.selectTool("pencil") }
                    FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "smudgeButton"; icon: "smudge"; art: "ferramentas/mistura.svg"; label: "Misturar"; active: stage.tool === "smudge"; onClicked: stage.selectTool("smudge") }
                    FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "eraserButton"; icon: "eraser"; art: "ferramentas/borracha.svg"; label: "Apagar"; active: stage.tool === "eraser"; onClicked: stage.selectTool("eraser") }
                    FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "bucketToolButton"; icon: "bucket"; label: "Balde"; active: stage.tool === "bucket"; onClicked: stage.selectTool("bucket") }
                    FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "eyedropperToolButton"; icon: "eyedropper"; art: "ferramentas/conta-gotas.svg"; label: "Conta-gotas"; active: stage.tool === "eyedropper"; onClicked: brushes.startEyedropper() }
                }
            }
            Rectangle { width: root.horizontal ? 2 : root.size * 2 + 4; height: root.horizontal ? root.size : 2; radius: 1; color: root.theme.panelEdge }
            Column {
                spacing: 3
                Text { visible: root.captions; text: "Selecionar"; font.pixelSize: root.theme.textCaption; font.bold: true; color: root.theme.inkSoft }
                Grid {
                    columns: root.horizontal ? 4 : 2
                    spacing: root.horizontal ? 8 : 4
                    FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "selectToolButton"; icon: "select"; label: "Selecionar"; active: stage.tool === "select"; onClicked: stage.selectTool("select") }
                    FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "transformToolButton"; icon: "transform"; label: "Transformar"; active: stage.tool === "transform"; onClicked: selection.beginTransform() }
                    FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "moveToolButton"; icon: "move"; label: "Mover desenho"; active: stage.tool === "move"; onClicked: stage.selectTool("move") }
                    FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "handToolButton"; icon: "hand"; label: "Mão (mover a vista)"; active: stage.tool === "hand"; onClicked: stage.selectTool("hand") }
                }
            }
            Rectangle { width: root.horizontal ? 2 : root.size * 2 + 4; height: root.horizontal ? root.size : 2; radius: 1; color: root.theme.panelEdge }
            Column {
                spacing: 3
                Text { visible: root.captions; text: "Criar"; font.pixelSize: root.theme.textCaption; font.bold: true; color: root.theme.inkSoft }
                Grid {
                    columns: root.horizontal ? 3 : 2
                    spacing: root.horizontal ? 8 : 4
                    FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "textToolButton"; icon: "text"; label: "Texto"; active: stage.tool === "text"; onClicked: stage.selectTool("text") }
                    FlipButton { implicitWidth: root.size; implicitHeight: root.size; objectName: "filtersButton"; icon: "filter"; label: "Efeitos (VFX)"; active: root.filtersOpen; onClicked: root.filtersRequested() }
                    FlipButton {
                        implicitWidth: root.size
                        implicitHeight: root.size
                        objectName: "clearButton"
                        icon: "trash"
                        label: "Limpar o desenho"
                        danger: true
                        enabled: !editor.currentCelEmpty && editor.drawBlockReason !== "locked"
                        onClicked: editor.clearCel()
                    }
                }
            }
        }
    }
}
