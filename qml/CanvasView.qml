import QtQuick
import FlipPad 1.0

// O STAGE (o quadro da animação, com a moldura azul) e o BACKSTAGE ao redor, com zoom e posição próprios.
// A entrada (mouse, toque, caneta, roda e pinça) e a pintura são do DrawingCanvasItem em C++; a vista (zoom/pan) é o
// StageViewport do StageController, que sobrevive à troca de layout (tela cheia). Aqui só ficam as etiquetas e a barra.
Item {
    id: root
    readonly property Theme theme: Theme {}
    clip: true

    DrawingCanvasItem {
        id: canvas
        objectName: "stageCanvas"
        anchors.fill: parent
        anchors.bottomMargin: stage.fullscreen ? flipbook.height + 16 : 0 // modo Flipbook: o Stage inteiro acima da barra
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
    }

    // ---------------------------------------------------------------- etiquetas
    Column {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.margins: 8
        anchors.topMargin: root.width < 520 ? 68 : 8 // Stage estreito: as etiquetas descem para baixo da barra
        spacing: 6
        StageChip {
            objectName: "timecode"
            visible: stage.showTimecode
            monospace: true
            text: stage.timecode
        }
        StageChip { // avisos da seleção/transformação/filtros (somem sozinhos)
            objectName: "selectionStatus"
            visible: selection.status !== ""
            color: "#E6E8553C"
            text: selection.status
            Timer { running: parent.visible; interval: 4000; onTriggered: selection.clearStatus() }
        }
        PaperCard { // por que não dá para desenhar agora (etiqueta de papel laranja)
            objectName: "blockHint"
            visible: editor.drawBlockReason === "locked" || editor.drawBlockReason === "hidden" || editor.drawBlockReason === "media"
            width: hint.implicitWidth + 24
            height: 30
            radius: 12
            color: root.theme.orange
            edgeColor: root.theme.cutInk
            edgeWidth: 1.4
            wobble: 0.5
            shadow: 1.5
            seedKey: "aviso-camada"
            Text {
                id: hint
                anchors.centerIn: parent
                text: editor.drawBlockReason === "locked" ? "Camada bloqueada" : editor.drawBlockReason === "media"
                      ? (mediaLayer.kind === "video" ? "Camada de vídeo: desenhe numa camada de desenho" : "Camada de imagem: desenhe numa camada de desenho")
                      : "Camada oculta"
                color: root.theme.ink
                font.pixelSize: 14
                font.bold: true
            }
        }
    }
    StageChip { // contador "n/N" no canto, como no Flipnote
        id: counter
        objectName: "frameCounter"
        visible: !stage.fullscreen // no modo Flipbook a tira de folhear mostra o quadro
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        anchors.margins: 8
        text: (editor.currentIndex + 1) + "/" + editor.frameCount
    }

    // ---------------------------------------------------------------- barra do Stage
    Item { // a barrinha flutuante do Stage: uma tira de papel creme com as peças (as imagens de referência)
        objectName: "stageToolbar"
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 8
        width: bar.implicitWidth + 14
        height: 56
        PaperCard {
            anchors.fill: parent
            radius: 14
            color: "#F2F4E6CF"
            edgeColor: root.theme.panelEdge
            edgeWidth: 1
            thickness: 2
            shadow: 3.5
            highlight: true
        }

        Row {
            id: bar
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -2 // o centro da face (a espessura e a sombra ficam embaixo)
            spacing: 4
            FlipButton {
                objectName: "undoButton"
                visible: stage.showUndoRedo
                implicitWidth: 42; implicitHeight: 40; iconSize: 22
                icon: "undo"
                enabled: editor.canUndo
                onClicked: editor.undo()
            }
            FlipButton {
                objectName: "redoButton"
                visible: stage.showUndoRedo
                implicitWidth: 42; implicitHeight: 40; iconSize: 22
                icon: "redo"
                enabled: editor.canRedo
                onClicked: editor.redo()
            }
            Item { visible: stage.showUndoRedo; width: 6; height: 1 }
            FlipButton { // a vista está girada: tocar endireita (atalho R)
                objectName: "rotationButton"
                visible: stage.viewport.rotationDegrees !== 0
                implicitWidth: 58; implicitHeight: 40
                text: stage.viewport.rotationDegrees + "°"
                label: "Endireitar a vista"
                onClicked: stage.viewport.resetRotation()
            }
            FlipButton {
                objectName: "zoomOutButton"
                visible: root.width >= 420
                implicitWidth: 42; implicitHeight: 40; iconSize: 22
                icon: "zoomOut"
                enabled: stage.viewport.canZoomOut
                onClicked: stage.viewport.zoomOut()
            }
            FlipButton { // mostra o zoom; tocar ajusta o Stage à vista
                objectName: "zoomFitButton"
                implicitWidth: 64; implicitHeight: 40
                active: stage.viewport.autoFit
                text: stage.viewport.zoomPercent + "%"
                onClicked: stage.viewport.fit()
            }
            FlipButton {
                objectName: "zoomInButton"
                visible: root.width >= 420
                implicitWidth: 42; implicitHeight: 40; iconSize: 22
                icon: "zoomIn"
                enabled: stage.viewport.canZoomIn
                onClicked: stage.viewport.zoomIn()
            }
            Item { width: 6; height: 1 }
            FlipButton {
                objectName: "stagePlayButton"
                visible: stage.fullscreen // na tela cheia a timeline some; o tocar/pausar fica aqui
                implicitWidth: 42; implicitHeight: 40; iconSize: 22
                primary: true
                icon: editor.playing ? "pause" : "play"
                onClicked: editor.togglePlayback()
            }
            FlipButton {
                objectName: "fullscreenButton"
                implicitWidth: 42; implicitHeight: 40; iconSize: 22
                active: stage.fullscreen
                icon: stage.fullscreen ? "shrink" : "expand"
                onClicked: stage.toggleFullscreen()
            }
        }
    }

    // ---------------------------------------------------------------- barra de seleção / transformação (V.3 fase 5)
    Rectangle {
        objectName: "editBar"
        visible: stage.tool === "select" || selection.transforming
        anchors.left: parent.left
        anchors.right: stage.fullscreen ? parent.right : counter.left
        anchors.bottom: stage.fullscreen ? flipbook.top : parent.bottom
        anchors.margins: 8
        height: 52
        radius: 14
        color: "#EEF1EAD6"
        border.width: 2
        border.color: root.theme.panelEdge

        Flickable {
            anchors.fill: parent
            anchors.margins: 5
            clip: true
            layer.enabled: true // recorta também os ícones vetoriais (o renderizador por software não recorta Shapes)
            contentWidth: editRow.implicitWidth
            boundsBehavior: Flickable.StopAtBounds
            Row {
                id: editRow
                height: parent.height
                spacing: 4
                // --- selecionar: modo, operação e opções -------------------------------------------------------
                // transformar primeiro: continua à vista mesmo quando a barra não cabe inteira
                FlipButton { objectName: "selTransformButton"; visible: !selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 21; icon: "transform"; primary: true; onClicked: selection.beginTransform() }
                FlipButton { objectName: "selAutoButton"; visible: !selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 21; icon: "wand"; active: selection.mode === "auto"; onClicked: selection.mode = "auto" }
                FlipButton { objectName: "selLassoButton"; visible: !selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 21; icon: "lasso"; active: selection.mode === "lasso"; onClicked: selection.mode = "lasso" }
                FlipButton { objectName: "selRectButton"; visible: !selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 21; icon: "select"; active: selection.mode === "rect"; onClicked: selection.mode = "rect" }
                FlipButton { objectName: "selEllipseButton"; visible: !selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 21; icon: "ellipse"; active: selection.mode === "ellipse"; onClicked: selection.mode = "ellipse" }
                Item { visible: !selection.transforming; width: 4; height: 1 }
                FlipButton { objectName: "selReplaceButton"; visible: !selection.transforming; implicitHeight: 38; text: "Nova"; active: selection.op === "replace"; onClicked: selection.op = "replace" }
                FlipButton { objectName: "selAddButton"; visible: !selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 20; icon: "plus"; active: selection.op === "add"; onClicked: selection.op = "add" }
                FlipButton { objectName: "selSubtractButton"; visible: !selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 20; icon: "minus"; active: selection.op === "subtract"; onClicked: selection.op = "subtract" }
                ValueSlider { objectName: "toleranceSlider"; visible: !selection.transforming && selection.mode === "auto"; compact: true; width: 120; anchors.verticalCenter: parent.verticalCenter; control: selection.toleranceControl }
                FlipButton { objectName: "selContiguousButton"; visible: !selection.transforming && selection.mode === "auto"; implicitHeight: 38; text: "Contígua"; active: selection.contiguous; onClicked: selection.contiguous = !selection.contiguous }
                Item { visible: !selection.transforming; width: 4; height: 1 }
                FlipButton { objectName: "selInvertButton"; visible: !selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 21; icon: "invert"; onClicked: selection.invert() }
                FlipButton { objectName: "selAllButton"; visible: !selection.transforming; implicitHeight: 38; text: "Tudo"; onClicked: selection.selectAll() }
                FlipButton { objectName: "selClearButton"; visible: !selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 20; icon: "close"; enabled: selection.hasSelection; onClicked: selection.clear() }
                Text { visible: !selection.transforming; anchors.verticalCenter: parent.verticalCenter; leftPadding: 4; text: selection.selectionLabel; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }

                // --- transformar ------------------------------------------------------------------------------
                // confirmar/cancelar primeiro: continuam à vista mesmo quando a barra não cabe inteira
                FlipButton { objectName: "transformConfirmButton"; visible: selection.transforming; implicitWidth: 48; implicitHeight: 38; iconSize: 22; icon: "check"; primary: true; onClicked: selection.confirmTransform() }
                FlipButton { objectName: "transformCancelButton"; visible: selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 20; icon: "close"; onClicked: selection.cancelTransform() }
                Text { objectName: "transformLabel"; visible: selection.transforming; anchors.verticalCenter: parent.verticalCenter; leftPadding: 4; rightPadding: 4; text: (selection.placing ? "Imagem · " : "") + selection.transformLabel; font.pixelSize: 13; font.bold: true; color: root.theme.ink }
                FlipButton { objectName: "flipHButton"; visible: selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 21; icon: "flipH"; onClicked: selection.flip(true) }
                FlipButton { objectName: "flipVButton"; visible: selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 21; icon: "flipV"; onClicked: selection.flip(false) }
                FlipButton { objectName: "rotateLeftButton"; visible: selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 21; icon: "rotateLeft"; onClicked: selection.rotateBy(-90) }
                FlipButton { objectName: "rotateRightButton"; visible: selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 21; icon: "rotateRight"; onClicked: selection.rotateBy(90) }
                FlipButton { objectName: "uniformButton"; visible: selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 21; icon: "ratio"; active: selection.uniform; onClicked: selection.uniform = !selection.uniform }
                FlipButton { objectName: "snapButton"; visible: selection.transforming; implicitWidth: 40; implicitHeight: 38; iconSize: 21; icon: "magnet"; active: selection.snap; onClicked: selection.snap = !selection.snap }
                Item { visible: selection.transforming; width: 4; height: 1 }
                Repeater {
                    model: ["left", "hcenter", "right", "top", "vcenter", "bottom", "center"]
                    FlipButton {
                        objectName: "align_" + modelData
                        visible: selection.transforming
                        implicitWidth: 36; implicitHeight: 38; iconSize: 20
                        icon: "align" + modelData.charAt(0).toUpperCase() + modelData.slice(1).replace("center", "Center")
                        onClicked: selection.align(modelData)
                    }
                }
                FlipButton { objectName: "scopeButton"; visible: selection.transforming && !selection.placing && timeline.selectionCount > 1; implicitHeight: 38; iconSize: 20; icon: "frames"; text: "" + selection.scopeFrameCount; active: selection.allSelectedFrames; onClicked: selection.allSelectedFrames = !selection.allSelectedFrames }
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
