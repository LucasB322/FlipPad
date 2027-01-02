import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// O STAGE (o quadro da animação) e o BACKSTAGE ao redor, numa BANDEJA de papelão rebaixada (PaperCraft).
//
// O canvas é o de sempre: a entrada (mouse, toque, caneta, roda e pinça) e a pintura são do DrawingCanvasItem em C++, e a
// vista (zoom, posição e giro) é o StageViewport do StageController. Por cima dele ficam só duas peças:
//   - a MOLDURA de madeira em volta do quadro (StageFrame), que acompanha a vista. Fica toda do lado de fora do Stage:
//     nenhum pixel do desenho é coberto nem escurecido. Ao selecionar, mover ou transformar, ela quase some, para as alças
//     e o que está no Backstage ficarem à vista;
//   - a BORDA da bandeja, em volta do canvas, que faz uma sombra curta só na beirada do Backstage.
Item {
    id: root
    readonly property Theme theme: Theme {}
    // Quanta decoração cabe (0..1, decidido pelo tamanho da JANELA, no editor): em telas menores a bandeja e a moldura
    // afinam, e o desenho fica com o espaço. Não muda ao arrastar a divisa: o Stage só cresce ou encolhe.
    property real craft: 1
    readonly property real rim: Math.round(3 + 6 * craft)
    property real accessories: 1 // montagem: as etiquetas e a barra chegam por último (0..1)
    property bool assisted: false // a barra de apoio já tem desfazer e refazer, e falta lugar: não se repetem em cima do desenho
    readonly property bool folded: height < 200 && width >= 350 && !stage.fullscreen // celular deitado: a barra ao lado do quadro
    // Celular e tablet em pé: o quadro é limitado pela largura e sobra altura; a sobra vira uma faixa para a barra e o
    // tempo, que assim não cobrem o desenho. O Stage continua do mesmo tamanho (sem sobra, a faixa é zero).
    readonly property bool upright: width < 800 && !stage.fullscreen
    readonly property real heading: !upright ? 0
        : Math.round(Math.max(0, Math.min(44, well.height - well.width * editor.canvasHeight / Math.max(1, editor.canvasWidth) - 19)))
    property bool counterNeeded: true // o contador do canto: no celular em pé o mesmo número já está nos controles, à vista

    Item { // o fundo da bandeja: o canvas ocupa o vão inteiro
        id: well
        anchors.fill: parent
        anchors.margins: root.rim - 1
        anchors.rightMargin: root.rim - 1 + tray.wallX
        anchors.bottomMargin: root.rim - 1 + tray.wallY
        clip: true
        Slab { // o fundo da bandeja, na faixa da barra
            visible: root.heading > 0
            width: parent.width
            height: root.heading + 8
            material: "papelao"
            color: root.theme.board
            thickness: 0
            shadow: 0
            radius: 1
            roughness: 0
        }
        DrawingCanvasItem {
            id: canvas
            objectName: "stageCanvas"
            property bool keyboardStart: true // entrar no editor pelo teclado começa no desenho
            anchors.fill: parent
            anchors.topMargin: root.heading
            anchors.bottomMargin: stage.fullscreen ? flipbook.height + 10 : 0 // modo Flipbook: o Stage inteiro acima da barra
            renderer: editor.renderer
            viewport: stage.viewport
            onionSkinEnabled: editor.onionSkin
            onionBefore: timeline.onionBefore
            onionAfter: timeline.onionAfter
            onionTint: timeline.onionTint
            onionPreviousOpacity: timeline.onionOpacity
            onionNextOpacity: timeline.onionOpacity * 0.8
            gridVisible: editor.gridVisible
            drawingEnabled: !editor.playing
            // pré-visualização do pincel enquanto o tamanho ou a opacidade são ajustados
            brushPreviewVisible: brushes.sizeControl.dragging || brushes.opacityControl.dragging || brushes.strengthControl.dragging
            Component.onCompleted: brushes.canvas = canvas // destino de "arrastar e soltar cor"
            // o Stage para quem não o vê: onde está e o que há; apertar descreve o quadro, camada por camada
            Accessible.role: Accessible.Canvas
            Accessible.name: qsTr("Stage") + ". " + (editor.currentIndex, editor.frameCount, editor.currentLayerId, editor.undoText, Reader.place())
            Accessible.description: qsTr("Aperte para ouvir a descrição do desenho. As setas trocam de quadro.")
            Accessible.focusable: true
            Accessible.onPressAction: Announce.sayNow(Reader.frame())

            StageFrame { // a moldura de madeira: só acompanha a vista
                objectName: "stageFrame"
                readonly property bool aside: stage.tool === "select" || stage.tool === "move" || selection.transforming || stage.viewport.moving
                viewport: stage.viewport
                rim: Math.round(3 + 9 * root.craft)
                recess: 1.5 + 4.5 * root.craft
                thickness: 2 + 7.5 * root.craft
                radius: 5
                opacity: aside ? 0.3 : 1
                Behavior on opacity { enabled: !gestures.reduceMotion; NumberAnimation { duration: 160 } }
            }
        }
    }
    Slab { // a borda da bandeja, por cima da beirada do canvas (vazada no meio)
        id: tray
        anchors.fill: parent
        material: "papelao"
        color: root.theme.kraft
        sideColor: root.theme.kraftWall
        floorColor: "transparent"
        thickness: 2 + 8 * root.craft
        recess: 3 + 6 * root.craft
        rim: root.rim
        radius: 9 + 6 * root.craft
    }

    // ---------------------------------------------------------------- etiquetas e barras
    Item { // o que fica por cima do Stage (na montagem, chega por último)
        id: extras
        anchors.fill: well
        opacity: Math.min(1, root.accessories * 1.6)
        transform: Translate { y: -12 * (1 - root.accessories) }

        Column {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.margins: root.width < 420 ? 5 : 8
            // sem lugar para os dois lado a lado (botões grandes, Stage estreito), as etiquetas descem para baixo da barra
            readonly property bool crowded: !root.folded && stage.showTimecode && stageBar.width + timecode.width + (root.width < 420 ? 11 : 14) > extras.width
            anchors.topMargin: crowded ? stageBar.y + stageBar.height + 6 : (root.width < 420 ? 11 : 10)
            spacing: Math.round(6 * Access.gap)
            StageChip {
                id: timecode
                objectName: "timecode"
                visible: stage.showTimecode
                monospace: true
                small: root.width < 420 // cabe à esquerda da barra
                text: stage.timecode
            }
            Item { visible: root.width < 520; width: 1; height: 4 } // os avisos ficam abaixo da barra
            StageChip { // avisos da seleção/transformação/filtros (somem sozinhos)
                objectName: "selectionStatus"
                visible: selection.status !== ""
                color: "#E6E8553C"
                text: selection.status
                Timer { running: parent.visible; interval: 4000; onTriggered: selection.clearStatus() }
            }
            Item { // por que não dá para desenhar agora (etiqueta laranja)
                objectName: "blockHint"
                visible: editor.drawBlockReason === "locked" || editor.drawBlockReason === "hidden" || editor.drawBlockReason === "media"
                width: hint.implicitWidth + 26
                height: hint.implicitHeight + 15
                Accessible.role: Accessible.AlertMessage
                Accessible.name: hint.text
                Slab {
                    anchors.fill: parent
                    radius: 7
                    color: root.theme.night ? "#F2A03C" : root.theme.orange
                    sideColor: "#C26F16"
                    thickness: 4
                    elevation: 3
                }
                Text {
                    id: hint
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: -2
                    text: editor.drawBlockReason === "locked" ? qsTr("Camada bloqueada") : editor.drawBlockReason === "media"
                          ? (mediaLayer.kind === "video" ? qsTr("Camada de vídeo: desenhe numa camada de desenho") : qsTr("Camada de imagem: desenhe numa camada de desenho"))
                          : qsTr("Camada oculta")
                    color: root.theme.night ? "#1B1712" : root.theme.ink
                    font.pixelSize: Math.round(14 * Access.textScale)
                    font.bold: true
                    Accessible.ignored: true
                }
            }
        }
        StageChip { // contador "n/N" no canto, como no Flipnote
            id: counter
            objectName: "frameCounter"
            visible: !stage.fullscreen && root.counterNeeded // no modo Flipbook a tira de folhear mostra o quadro
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 8
            x: root.folded ? 8 : parent.width - width - 8 // dobrada, a barra ocupa a direita
            text: (editor.currentIndex + 1) + "/" + editor.frameCount
            label: qsTr("Quadro %1 de %2").arg(editor.currentIndex + 1).arg(editor.frameCount)
        }

        // ---------------------------------------------------------------- barra do Stage
        Item { // a barrinha do Stage: uma tira de cartolina, um pouco acima da moldura
            id: stageBar
            objectName: "stageToolbar"
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: root.folded ? 4 : 6
            width: bar.width + 14
            height: bar.height + 13
            transformOrigin: Item.TopRight
            scale: Math.min(1, Math.max(0.6, (extras.width - 10) / width)) // só encolhe se, ampliada, não couber no Stage
            Slab {
                id: barCard
                anchors.fill: parent
                radius: 11
                color: root.theme.panel
                sideColor: root.theme.cardWall
                thickness: 5
                elevation: 5
            }
            Backing { anchors.fill: parent }

            Item { // três grupos em fila; dobrada, o zoom vai para a linha de baixo
                id: bar
                readonly property real gap: 4
                readonly property real groupGap: root.folded ? 4 : 14
                readonly property bool named: Access.iconLabels && !root.folded && root.width >= 520
                readonly property real buttonW: Math.round((root.folded ? 36 : 38) * Access.targetScale) + (named ? 22 : 0)
                readonly property real buttonH: Math.round((root.folded ? 35 : 37) * Access.targetScale) + (named ? 15 : 0)
                x: 7
                y: 4
                width: root.folded ? Math.max(zoomGroup.width, viewGroup.x + viewGroup.width) : viewGroup.x + viewGroup.width
                height: buttonH + (root.folded ? gap + buttonH : 0)
                Row {
                    id: historyGroup
                    visible: stage.showUndoRedo && !root.assisted
                    spacing: bar.gap
                    FlipButton {
                        objectName: "undoButton"
                        implicitWidth: bar.buttonW; implicitHeight: bar.buttonH; iconSize: 20
                        icon: "undo"
                        hint: editor.undoText
                        enabled: editor.canUndo
                        onClicked: editor.undo()
                    }
                    FlipButton {
                        objectName: "redoButton"
                        implicitWidth: bar.buttonW; implicitHeight: bar.buttonH; iconSize: 20
                        icon: "redo"
                        hint: editor.redoText
                        enabled: editor.canRedo
                        onClicked: editor.redo()
                    }
                }
                Row {
                    id: zoomGroup
                    x: root.folded || !historyGroup.visible ? 0 : historyGroup.width + bar.groupGap
                    y: root.folded ? bar.buttonH + bar.gap : 0
                    spacing: bar.gap
                    FlipButton { // a vista está girada: tocar endireita (atalho R)
                        objectName: "rotationButton"
                        visible: stage.viewport.rotationDegrees !== 0
                        implicitWidth: Math.round(56 * Access.targetScale); implicitHeight: bar.buttonH
                        text: stage.viewport.rotationDegrees + "°"
                        label: qsTr("Endireitar a vista")
                        onClicked: stage.viewport.resetRotation()
                    }
                    FlipButton {
                        objectName: "zoomOutButton"
                        visible: root.width >= 420
                        implicitWidth: bar.buttonW; implicitHeight: bar.buttonH; iconSize: 20
                        icon: "zoomOut"
                        enabled: stage.viewport.canZoomOut
                        onClicked: stage.viewport.zoomOut()
                    }
                    FlipButton { // mostra o zoom; tocar ajusta o Stage à vista
                        objectName: "zoomFitButton"
                        implicitWidth: Math.round((root.folded ? 54 : 64) * Math.max(Access.targetScale, Access.textScale)); implicitHeight: bar.buttonH
                        active: stage.viewport.autoFit
                        text: stage.viewport.zoomPercent + "%"
                        label: qsTr("Zoom em %1%. Mostrar o quadro inteiro").arg(stage.viewport.zoomPercent)
                        onClicked: stage.viewport.fit()
                    }
                    FlipButton {
                        objectName: "zoomInButton"
                        visible: root.width >= 420
                        implicitWidth: bar.buttonW; implicitHeight: bar.buttonH; iconSize: 20
                        icon: "zoomIn"
                        enabled: stage.viewport.canZoomIn
                        onClicked: stage.viewport.zoomIn()
                    }
                }
                Row {
                    id: viewGroup
                    x: root.folded ? (historyGroup.visible ? historyGroup.width + bar.gap : 0) : zoomGroup.x + zoomGroup.width + bar.groupGap
                    spacing: bar.gap
                    FlipButton {
                        objectName: "stagePlayButton"
                        visible: stage.fullscreen // na tela cheia a timeline some; o tocar/pausar fica aqui
                        implicitWidth: bar.buttonW; implicitHeight: bar.buttonH; iconSize: 20
                        primary: true
                        icon: editor.playing ? "pause" : "play"
                        onClicked: editor.togglePlayback()
                    }
                    HelpButton { // só onde sobra lugar: a barra não empurra o tempo para cima do desenho
                        id: stageHelp
                        topic: "stage"
                        readonly property real taken: viewGroup.x + (stage.fullscreen ? 2 : 1) * (bar.buttonW + bar.gap) + width + 14 + 6
                        visible: Access.helpButtons && !root.folded && taken + (stage.showTimecode ? timecode.width + 14 : 0) <= extras.width
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    FlipButton {
                        objectName: "fullscreenButton"
                        implicitWidth: bar.buttonW; implicitHeight: bar.buttonH; iconSize: 20
                        active: stage.fullscreen
                        icon: stage.fullscreen ? "shrink" : "expand"
                        onClicked: stage.toggleFullscreen()
                    }
                }
            }
        }

        // ---------------------------------------------------------------- barra de seleção / transformação (V.3 fase 5)
        Item {
            objectName: "editBar"
            visible: stage.tool === "select" || selection.transforming
            anchors.left: root.folded ? counter.right : parent.left
            anchors.right: stage.fullscreen || !counter.visible ? parent.right : (root.folded ? stageBar.left : counter.left)
            anchors.bottom: stage.fullscreen ? flipbook.top : parent.bottom
            anchors.margins: 8
            height: Math.round(38 * Access.targetScale) + 16
            Slab {
                anchors.fill: parent
                radius: 11
                color: root.theme.panel
                sideColor: root.theme.cardWall
                thickness: 5
                elevation: 5
            }
            Backing { anchors.fill: parent }

            Flickable {
                anchors.fill: parent
                anchors.margins: 5
                anchors.bottomMargin: 9
                clip: true
                contentWidth: editRow.implicitWidth
                boundsBehavior: Flickable.StopAtBounds
                Row {
                    id: editRow
                    height: parent.height
                    spacing: Math.round(4 * Access.gap)
                    // --- selecionar: modo, operação e opções -------------------------------------------------------
                    // transformar primeiro: continua à vista mesmo quando a barra não cabe inteira
                    FlipButton { objectName: "selTransformButton"; label: qsTr("Transformar"); visible: !selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 21; icon: "transform"; primary: true; onClicked: selection.beginTransform() }
                    FlipButton { objectName: "selAutoButton"; label: qsTr("Seleção automática"); visible: !selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 21; icon: "wand"; active: selection.mode === "auto"; onClicked: selection.mode = "auto" }
                    FlipButton { objectName: "selLassoButton"; label: qsTr("Seleção com o laço"); visible: !selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 21; icon: "lasso"; active: selection.mode === "lasso"; onClicked: selection.mode = "lasso" }
                    FlipButton { objectName: "selRectButton"; label: qsTr("Seleção em retângulo"); visible: !selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 21; icon: "select"; active: selection.mode === "rect"; onClicked: selection.mode = "rect" }
                    FlipButton { objectName: "selEllipseButton"; label: qsTr("Seleção em elipse"); visible: !selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 21; icon: "ellipse"; active: selection.mode === "ellipse"; onClicked: selection.mode = "ellipse" }
                    Item { visible: !selection.transforming; width: 4; height: 1 }
                    FlipButton { objectName: "selReplaceButton"; label: qsTr("Nova seleção"); visible: !selection.transforming; implicitHeight: Math.round(38 * Access.targetScale); text: qsTr("Nova"); active: selection.op === "replace"; onClicked: selection.op = "replace" }
                    FlipButton { objectName: "selAddButton"; label: qsTr("Somar à seleção"); visible: !selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 20; icon: "plus"; active: selection.op === "add"; onClicked: selection.op = "add" }
                    FlipButton { objectName: "selSubtractButton"; label: qsTr("Tirar da seleção"); visible: !selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 20; icon: "minus"; active: selection.op === "subtract"; onClicked: selection.op = "subtract" }
                    ValueSlider { objectName: "toleranceSlider"; visible: !selection.transforming && selection.mode === "auto"; compact: true; width: 120; anchors.verticalCenter: parent.verticalCenter; control: selection.toleranceControl }
                    FlipButton { objectName: "selContiguousButton"; label: qsTr("Só a área contígua"); visible: !selection.transforming && selection.mode === "auto"; implicitHeight: Math.round(38 * Access.targetScale); text: qsTr("Contígua"); active: selection.contiguous; onClicked: selection.contiguous = !selection.contiguous }
                    Item { visible: !selection.transforming; width: 4; height: 1 }
                    FlipButton { objectName: "selInvertButton"; label: qsTr("Inverter a seleção"); visible: !selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 21; icon: "invert"; onClicked: selection.invert() }
                    FlipButton { objectName: "selAllButton"; label: qsTr("Selecionar tudo"); visible: !selection.transforming; implicitHeight: Math.round(38 * Access.targetScale); text: qsTr("Tudo"); onClicked: selection.selectAll() }
                    FlipButton { objectName: "selClearButton"; label: qsTr("Limpar a seleção"); visible: !selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 20; icon: "close"; enabled: selection.hasSelection; onClicked: selection.clear() }
                    Text { visible: !selection.transforming; anchors.verticalCenter: parent.verticalCenter; leftPadding: 4; text: selection.selectionLabel; font.pixelSize: Math.round(12 * Access.textScale); font.bold: true; color: root.theme.inkSoft }

                    // --- transformar ------------------------------------------------------------------------------
                    // confirmar/cancelar primeiro: continuam à vista mesmo quando a barra não cabe inteira
                    FlipButton { objectName: "transformConfirmButton"; label: qsTr("Confirmar a transformação"); visible: selection.transforming; implicitWidth: Math.round(48 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 22; icon: "check"; primary: true; onClicked: selection.confirmTransform() }
                    FlipButton { objectName: "transformCancelButton"; label: qsTr("Cancelar a transformação"); visible: selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 20; icon: "close"; onClicked: selection.cancelTransform() }
                    Text { objectName: "transformLabel"; visible: selection.transforming; anchors.verticalCenter: parent.verticalCenter; leftPadding: 4; rightPadding: 4; text: (selection.placing ? qsTr("Imagem · ") : "") + selection.transformLabel; font.pixelSize: Math.round(13 * Access.textScale); font.bold: true; color: root.theme.ink }
                    FlipButton { objectName: "flipHButton"; label: qsTr("Espelhar na horizontal"); visible: selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 21; icon: "flipH"; onClicked: selection.flip(true) }
                    FlipButton { objectName: "flipVButton"; label: qsTr("Espelhar na vertical"); visible: selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 21; icon: "flipV"; onClicked: selection.flip(false) }
                    FlipButton { objectName: "rotateLeftButton"; visible: selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 21; icon: "rotateLeft"; onClicked: selection.rotateBy(-90) }
                    FlipButton { objectName: "rotateRightButton"; visible: selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 21; icon: "rotateRight"; onClicked: selection.rotateBy(90) }
                    FlipButton { objectName: "uniformButton"; label: qsTr("Manter a proporção"); visible: selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 21; icon: "ratio"; active: selection.uniform; onClicked: selection.uniform = !selection.uniform }
                    FlipButton { objectName: "snapButton"; label: qsTr("Encaixar nas guias"); visible: selection.transforming; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 21; icon: "magnet"; active: selection.snap; onClicked: selection.snap = !selection.snap }
                    Item { visible: selection.transforming; width: 4; height: 1 }
                    Repeater {
                        model: ["left", "hcenter", "right", "top", "vcenter", "bottom", "center"]
                        FlipButton {
                            objectName: "align_" + modelData
                            visible: selection.transforming
                            implicitWidth: Math.round(36 * Access.targetScale); implicitHeight: Math.round(38 * Access.targetScale); iconSize: 20
                            icon: "align" + modelData.charAt(0).toUpperCase() + modelData.slice(1).replace("center", "Center")
                            onClicked: selection.align(modelData)
                        }
                    }
                    FlipButton { objectName: "scopeButton"; label: qsTr("Aplicar a %1 quadros").arg(selection.scopeFrameCount); visible: selection.transforming && !selection.placing && timeline.selectionCount > 1; implicitHeight: Math.round(38 * Access.targetScale); iconSize: 20; icon: "frames"; text: "" + selection.scopeFrameCount; active: selection.allSelectedFrames; onClicked: selection.allSelectedFrames = !selection.allSelectedFrames }
                }
            }
        }

        // ---------------------------------------------------------------- modo Flipbook (tela cheia, V.3 fase 6)
        FlipbookBar {
            id: flipbook
            objectName: "flipbookMode"
            visible: stage.fullscreen
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 8
            height: visible ? implicitHeight : 0
        }
    }
}
