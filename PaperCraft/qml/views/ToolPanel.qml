import QtQuick
import PaperCraft 1.0

// O ESTOJO DE FERRAMENTAS (PaperCraft): uma bandeja de papelão com o fundo rebaixado e as ferramentas como botões de
// cartolina soltos dentro dela, agrupadas pela finalidade (Desenhar, Selecionar, Criar). No celular em pé, uma placa de
// papelão com a fileira de botões, que rola. As ações, os nomes e os objetos são os mesmos da versão atual: cada botão
// chama uma operação real dos controladores.
Item {
    id: root
    property bool horizontal: false
    property bool filtersOpen: false
    signal filtersRequested()
    readonly property Theme theme: Theme {}
    property real rowSize: 48 // na fileira (celular): o tamanho dos botões
    // na bandeja: duas colunas; as peças diminuem um pouco quando o Stage é baixo, para caberem as sete fileiras
    readonly property real size: Math.round((horizontal ? rowSize : Math.max(32, Math.min(38, (height - tray.wallY - 88) / 7))) * Access.targetScale)
    // com "Nomes nos ícones" cada botão fica mais largo e mais alto, e o estojo alarga junto (o que não couber rola)
    readonly property real cellW: Access.iconLabels ? Math.max(size, Math.round(44 + 20 * Access.textScale)) : size
    readonly property real cellH: Access.iconLabels ? Math.max(size, Math.round(30 + 22 * Access.textScale)) : size
    // botões maiores numa bandeja baixa: três colunas em vez de duas, para as ferramentas caberem sem rolar
    readonly property int across: (Access.iconLabels || Access.bigTargets) && 7 * (cellH + 5) + 56 > height - 36 ? 3 : 2
    readonly property real wantedWidth: Math.max(102, across * cellW + (across - 1) * Math.round(4 * Access.gap) + 26)
    readonly property real wantedHeight: cellH + (rowSize < 48 ? 12 : 14)
    readonly property bool captions: !horizontal && height >= 460 // o nome dos grupos, quando sobra altura
    readonly property bool low: !horizontal && height < 190 // celular deitado: a bandeja afina e cabe mais uma fileira

    Slab {
        id: tray
        anchors.fill: parent
        material: "papelao"
        color: root.theme.kraft
        sideColor: root.theme.kraftWall
        floorColor: root.theme.kraftFloor
        thickness: root.horizontal || root.low ? 7 : root.theme.wall
        radius: root.horizontal ? 12 : 15
        recess: root.horizontal ? 0 : (root.low ? 5 : 9)
        rim: root.low ? 6 : 8
    }
    Flickable {
        x: root.horizontal ? 6 : 9
        y: root.horizontal ? 2 : (root.low ? 12 : 18)
        width: tray.surface.width - (root.horizontal ? 12 : 18)
        height: tray.surface.height - (root.horizontal ? 4 : (root.low ? 18 : 28))
        clip: true
        contentWidth: root.horizontal ? tools.implicitWidth + 4 : width
        contentHeight: root.horizontal ? height : tools.implicitHeight + 6
        boundsBehavior: Flickable.StopAtBounds
        Grid {
            id: tools
            x: root.horizontal ? 2 : Math.max(0, (parent.width - width) / 2)
            y: root.horizontal ? Math.max(0, (parent.height - height) / 2) : 0
            columns: root.horizontal ? 99 : 1
            Accessible.role: Accessible.ToolBar
            Accessible.name: qsTr("Ferramentas")
            spacing: Math.round((root.horizontal ? 9 : 7) * Access.gap)
            Column {
                spacing: Math.round(3 * Access.gap)
                Tag { visible: root.captions; text: qsTr("Desenhar") }
                Grid {
                    columns: root.horizontal ? 5 : root.across
                    spacing: Math.round((root.horizontal ? 7 : 4) * Access.gap)
                    FlipButton { implicitWidth: root.cellW; implicitHeight: root.cellH; objectName: "brushButton"; icon: "pencil"; art: "ferramentas/lapis.svg"; label: qsTr("Pintar"); choice: true; active: stage.tool === "pencil"; onClicked: stage.selectTool("pencil") }
                    FlipButton { implicitWidth: root.cellW; implicitHeight: root.cellH; objectName: "smudgeButton"; icon: "smudge"; art: "ferramentas/mistura.svg"; label: qsTr("Misturar"); choice: true; active: stage.tool === "smudge"; onClicked: stage.selectTool("smudge") }
                    FlipButton { implicitWidth: root.cellW; implicitHeight: root.cellH; objectName: "eraserButton"; icon: "eraser"; art: "ferramentas/borracha.svg"; label: qsTr("Apagar"); choice: true; active: stage.tool === "eraser"; onClicked: stage.selectTool("eraser") }
                    FlipButton { implicitWidth: root.cellW; implicitHeight: root.cellH; objectName: "bucketToolButton"; icon: "bucket"; iconSize: 22; iconColor: root.theme.iconFolder; label: qsTr("Balde"); choice: true; active: stage.tool === "bucket"; onClicked: stage.selectTool("bucket") }
                    FlipButton { implicitWidth: root.cellW; implicitHeight: root.cellH; objectName: "eyedropperToolButton"; icon: "eyedropper"; art: "ferramentas/conta-gotas.svg"; label: qsTr("Conta-gotas"); choice: true; active: stage.tool === "eyedropper"; onClicked: brushes.startEyedropper() }
                }
            }
            Groove { vertical: root.horizontal; length: root.horizontal ? root.cellH : root.cellW * root.across + 4 }
            Column {
                spacing: Math.round(3 * Access.gap)
                Tag { visible: root.captions; text: qsTr("Selecionar") }
                Grid {
                    columns: root.horizontal ? 4 : root.across
                    spacing: Math.round((root.horizontal ? 7 : 4) * Access.gap)
                    FlipButton { implicitWidth: root.cellW; implicitHeight: root.cellH; objectName: "selectToolButton"; icon: "select"; iconSize: 22; label: qsTr("Selecionar"); choice: true; active: stage.tool === "select"; onClicked: stage.selectTool("select") }
                    FlipButton { implicitWidth: root.cellW; implicitHeight: root.cellH; objectName: "transformToolButton"; icon: "transform"; iconSize: 22; label: qsTr("Transformar"); choice: true; active: stage.tool === "transform"; onClicked: selection.beginTransform() }
                    FlipButton { implicitWidth: root.cellW; implicitHeight: root.cellH; objectName: "moveToolButton"; icon: "move"; iconSize: 22; label: qsTr("Mover desenho"); caption: qsTr("Mover"); choice: true; active: stage.tool === "move"; onClicked: stage.selectTool("move") }
                    FlipButton { implicitWidth: root.cellW; implicitHeight: root.cellH; objectName: "handToolButton"; icon: "hand"; iconSize: 22; iconColor: "#7A5A36"; label: qsTr("Mão (mover a vista)"); caption: qsTr("Mão"); choice: true; active: stage.tool === "hand"; onClicked: stage.selectTool("hand") }
                }
            }
            Groove { vertical: root.horizontal; length: root.horizontal ? root.cellH : root.cellW * root.across + 4 }
            Column {
                spacing: Math.round(3 * Access.gap)
                Tag { visible: root.captions; text: qsTr("Criar") }
                Grid {
                    columns: root.horizontal ? 3 : root.across
                    spacing: Math.round((root.horizontal ? 7 : 4) * Access.gap)
                    FlipButton { implicitWidth: root.cellW; implicitHeight: root.cellH; objectName: "textToolButton"; icon: "text"; iconSize: 22; iconColor: root.theme.ink; label: qsTr("Texto"); choice: true; active: stage.tool === "text"; onClicked: stage.selectTool("text") }
                    FlipButton { implicitWidth: root.cellW; implicitHeight: root.cellH; objectName: "filtersButton"; icon: "filter"; iconSize: 22; iconColor: root.theme.iconFolder; label: qsTr("Efeitos (VFX)"); opens: true; active: root.filtersOpen; onClicked: root.filtersRequested() }
                    FlipButton {
                        implicitWidth: root.cellW
                        implicitHeight: root.cellH
                        objectName: "clearButton"
                        icon: "trash"
                        iconSize: 22
                        label: qsTr("Limpar o desenho")
                        caption: qsTr("Limpar")
                        danger: true
                        enabled: !editor.currentCelEmpty && editor.drawBlockReason !== "locked"
                        onClicked: Access.confirm(qsTr("Limpar o desenho desta camada, neste quadro?"), qsTr("Limpar"), () => editor.clearCel())
                    }
                }
            }
        }
    }
}
