import QtQuick
import QtQuick.Shapes
import QtQuick.Layouts
import FlipPad 1.0

// Timeline Flipbook: régua com playhead, uma linha por camada (do topo para o fundo) e uma coluna por TICK de FPS — um
// quadro com exposição 3 ocupa 3 colunas (a primeira mostra o desenho, as outras a continuação). Toda regra fica no
// TimelineController (C++): aqui só se traduz o gesto.
//   régua ............ tocar/arrastar = playhead (muda o quadro atual)
//   células .......... tocar = selecionar (Shift = intervalo, Ctrl = alternar); arrastar com mouse/caneta = selecionar a
//                      sequência; arrastar com o dedo = rolar (ou selecionar, com o modo "seleção" ligado); pinça e
//                      Ctrl + roda = zoom temporal; roda = rolar
//   faixa azul ....... arrastar = mover os quadros selecionados para outro lugar
//   alça laranja ..... arrastar = exposição (duração) do quadro atual
//   barra de baixo ... navegação horizontal
// V.3 fase 6: duplo toque (régua ou células) = ampliar ali (no máximo, volta a ver tudo); pinça e Ctrl + roda com a
// sensibilidade das preferências; altura das linhas ajustável (botões, pinça no cabeçalho das camadas ou
// Ctrl + Shift + roda) com rolagem vertical (roda no cabeçalho, Shift + roda nas células, arrastar o cabeçalho com o
// dedo); durante a reprodução o playhead fica centralizado (preferência).
Rectangle {
    id: root
    readonly property Theme theme: Theme {}
    // o papel e a espiral são do caderno (PaperNotebook, no EditorView): a timeline fica escrita na folha
    property bool selectMode: false
    property bool viewOpen: false
    property bool onionOpen: false
    signal audioRequested() // tocar na linha do áudio abre a Área de Áudio
    readonly property real audioH: audioTrack.hasAudio ? 30 : 0
    readonly property real headerW: width < 560 ? 76 : 112
    readonly property real toolSize: width < 560 ? 36 : 40 // a fileira de ações (no celular, mais baixa)
    readonly property real rulerH: 22
    readonly property real gripH: 12
    readonly property real rowsAvail: Math.max(18, body.height - rulerH - gripH - 14 - (audioH > 0 ? audioH + 4 : 0))
    readonly property real fittedRowH: Math.max(18, Math.min(46, rowsAvail / Math.max(1, editor.layerCount)))
    readonly property real rowH: timeline.rowHeight > 0 ? timeline.rowHeight : fittedRowH
    readonly property real rowsH: rowH * editor.layerCount
    readonly property real rowsViewH: Math.min(rowsH, rowsAvail) // parte visível das linhas (o resto rola)
    readonly property real maxRowsY: Math.max(0, rowsH - rowsViewH)
    property real rowsY: 0
    onMaxRowsYChanged: rowsY = Math.min(rowsY, maxRowsY)
    // a camada atual sempre à vista (rola só o necessário)
    property int currentRow: editor.layerCount - 1 - editor.currentLayerIndex
    onCurrentRowChanged: rowsY = Math.max(Math.min(rowsY, currentRow * rowH), (currentRow + 1) * rowH - rowsViewH, 0)
    readonly property real cw: timeline.cellWidth
    readonly property real maxX: Math.max(0, list.contentWidth - list.width)
    property int dropGap: -1
    // quadro atual sempre à vista (rola só o necessário)
    property int follow: editor.currentIndex
    onFollowChanged: {
        const x0 = timeline.frameX(follow), w = timeline.frameWidth(follow)
        if (editor.playing && gestures.followPlayhead)
            list.contentX = timeline.centeredContentX(follow, list.width) // reprodução: playhead no centro
        else if (x0 < list.contentX)
            list.contentX = x0
        else if (x0 + w > list.contentX + list.width)
            list.contentX = Math.min(root.maxX, x0 + w - list.width)
    }

    color: "transparent" // o papel é a folha do caderno (PaperNotebook)
    radius: theme.radius
    border.width: 0
    border.color: theme.panelEdge

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 6

        // ------------------------------------------------------------------ ações
        Flickable {
            Layout.fillWidth: true
            Layout.preferredHeight: root.toolSize
            contentWidth: tools.implicitWidth
            clip: true
            interactive: contentWidth > width
            boundsBehavior: Flickable.StopAtBounds
            Row {
                id: tools
                spacing: 4
                FlipButton { objectName: "addFrameButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; primary: true; icon: "plus"; onClicked: timeline.addFrame() }
                FlipButton { objectName: "duplicateFrameButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "duplicate"; iconColor: root.theme.iconGreen; onClicked: timeline.duplicateSelection() }
                FlipButton { objectName: "copyFramesButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "copy"; iconColor: root.theme.iconSave; onClicked: timeline.copySelection() }
                FlipButton { objectName: "cutFramesButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "cut"; onClicked: timeline.cutSelection() }
                FlipButton { objectName: "pasteFramesButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "paste"; iconColor: root.theme.iconFolder; enabled: timeline.canPaste; onClicked: timeline.paste() }
                FlipButton { objectName: "deleteFrameButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "trash"; danger: true; enabled: editor.canDeleteFrame; onClicked: timeline.deleteSelection() }
                Rectangle { width: 1; height: 26; y: (root.toolSize - 26) / 2; color: root.theme.pencil; opacity: 0.45 }
                FlipButton { objectName: "moveFrameLeftButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "chevronLeft"; onClicked: timeline.moveSelectionBy(-1) }
                FlipButton { objectName: "moveFrameRightButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "chevronRight"; onClicked: timeline.moveSelectionBy(1) }
                Rectangle { width: 1; height: 26; y: (root.toolSize - 26) / 2; color: root.theme.pencil; opacity: 0.45 }
                FlipButton { objectName: "flipHorizontalButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "flipH"; iconColor: root.theme.iconSave; onClicked: timeline.mirrorSelection(true) }
                FlipButton { objectName: "flipVerticalButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "flipV"; iconColor: root.theme.iconSave; onClicked: timeline.mirrorSelection(false) }
                FlipButton { objectName: "clearFramesButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "eraseAll"; danger: true; onClicked: timeline.clearSelection() }
                FlipButton {
                    objectName: "contentScopeButton"
                    height: root.toolSize
                    text: timeline.contentScope === "all" ? "Todas" : "Camada"
                    active: timeline.contentScope === "all"
                    onClicked: timeline.contentScope = timeline.contentScope === "all" ? "layer" : "all"
                }
                Rectangle { width: 1; height: 26; y: (root.toolSize - 26) / 2; color: root.theme.pencil; opacity: 0.45 }
                FlipButton { objectName: "holdMinusButton"; width: 34; height: root.toolSize; iconSize: 18; icon: "minus"; enabled: timeline.currentHold > 1; onClicked: timeline.changeSelectionHold(-1) }
                Item { // a exposição do quadro: um encaixe bege na folha (como o zoom do Stage)
                    width: 56; height: root.toolSize
                    PaperCard { anchors.fill: parent; radius: 12; color: root.theme.tan; edgeColor: root.theme.tanDark; edgeWidth: 1; thickness: 2; press: 1; shadow: 0 }
                    Row {
                        anchors.centerIn: parent
                        spacing: 2
                        FlipIcon { name: "clock"; size: 15; color: root.theme.inkSoft; anchors.verticalCenter: parent.verticalCenter }
                        Text { objectName: "holdText"; text: "×" + timeline.currentHold; font.pixelSize: 14; font.bold: true; color: root.theme.ink }
                    }
                }
                FlipButton { objectName: "holdPlusButton"; width: 34; height: root.toolSize; iconSize: 18; icon: "plus"; onClicked: timeline.changeSelectionHold(1) }
                Rectangle { width: 1; height: 26; y: (root.toolSize - 26) / 2; color: root.theme.pencil; opacity: 0.45 }
                // V.3 fase 9: os 7 ajustes de VISTA (zoom, ajustar, centralizar, linhas) ficam num painel só
                FlipButton { objectName: "timelineViewButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "zoomIn"; label: "Vista da timeline"; active: root.viewOpen; onClicked: { root.viewOpen = !root.viewOpen; root.onionOpen = false } }
                FlipButton { objectName: "selectModeButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "select"; active: root.selectMode; onClicked: root.selectMode = !root.selectMode }
                FlipButton { objectName: "onionSettingsButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "onion"; active: root.onionOpen || editor.onionSkin; onClicked: { root.onionOpen = !root.onionOpen; root.viewOpen = false } }
                Text {
                    objectName: "selectionLabel"
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: 6
                    text: timeline.selectionLabel + (timeline.status !== "" ? "  ·  " + timeline.status : "")
                    font.pixelSize: 13
                    font.bold: true
                    color: root.theme.inkSoft
                }
            }
        }

        // ------------------------------------------------------------------ régua + linhas de camadas
        Item {
            id: body
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            // cabeçalho das camadas (fixo à esquerda), do topo para o fundo
            Rectangle { // a aba "N quadros" do caderno
                width: root.headerW; height: root.rulerH; radius: 6; color: root.theme.tan
                Text {
                    anchors.centerIn: parent
                    text: editor.frameCount + (editor.frameCount === 1 ? " quadro" : " quadros")
                    font.pixelSize: 11; color: root.theme.inkSoft
                }
            }
            Item { // cabeçalho das linhas: recortado na parte visível e rolado por rowsY
                id: layerHeader
                objectName: "timelineLayerHeader"
                y: root.rulerH
                width: root.headerW
                height: root.rowsViewH
                clip: true
                layer.enabled: true // recorta também os ícones vetoriais (o renderizador por software não recorta Shapes)
            ListView {
                id: layerRows
                objectName: "timelineLayerRows"
                y: -root.rowsY
                width: root.headerW
                height: root.rowsH
                interactive: false
                verticalLayoutDirection: ListView.BottomToTop // linha 0 (fundo) embaixo
                model: editor.layers
                delegate: Rectangle {
                    id: lrow
                    required property var layerId
                    required property string layerName
                    required property bool layerVisible
                    required property bool layerLocked
                    required property string layerContent // "drawing", "image" ou "video"
                    required property int layerEffects
                    readonly property bool current: lrow.layerId === editor.currentLayerId
                    width: root.headerW
                    height: root.rowH
                    radius: 6
                    // a aba da camada escolhida dá um pulinho de papel (o mesmo das camadas e dos botões)
                    onCurrentChanged: if (current && visible && !gestures.reduceMotion) tabPick.restart()
                    SequentialAnimation {
                        id: tabPick
                        NumberAnimation { target: lrow; property: "scale"; to: 1.06; duration: 90; easing.type: Easing.OutQuad }
                        NumberAnimation { target: lrow; property: "scale"; to: 1; duration: 200; easing.type: Easing.OutBack }
                    }
                    color: current ? root.theme.blueSoft : root.theme.paper // aba do caderno (uma por camada)
                    border.width: current ? 2 : 1.2
                    border.color: current ? root.theme.blue : root.theme.panelEdge
                    Rectangle { // Parte 3: o tipo da camada pela cor (a mesma do painel de camadas): desenho, imagem, vídeo
                        objectName: "timelineLayerKind"
                        x: 1.5
                        y: 3
                        width: 4
                        height: parent.height - 6
                        radius: 2
                        color: lrow.layerContent === "video" ? root.theme.kindVideo
                             : lrow.layerContent === "image" ? root.theme.kindImage : root.theme.kindDrawing
                    }
                    Rectangle { // efeitos ligados nesta camada
                        objectName: "timelineLayerFx"
                        visible: lrow.layerEffects > 0 && root.rowH >= 20 && root.headerW > 90
                        anchors.right: parent.right
                        anchors.rightMargin: 3
                        anchors.verticalCenter: parent.verticalCenter
                        width: 18
                        height: 14
                        radius: 4
                        color: root.theme.kindEffects
                        Text { anchors.centerIn: parent; text: "fx"; font.pixelSize: 9; font.bold: true; color: root.theme.ink }
                    }
                    Rectangle { // pauta: a linha azul-clara de cada folha do caderno
                        anchors.bottom: parent.bottom
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 4
                        height: 1
                        color: root.theme.ruled
                    }
                    TapHandler { onTapped: editor.selectLayer(lrow.layerId) }
                    Row {
                        anchors.left: parent.left
                        anchors.leftMargin: 7
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        FlipIcon {
                            objectName: "timelineLayerEye"
                            visible: root.rowH >= 22
                            size: Math.min(18, root.rowH - 6)
                            name: lrow.layerVisible ? "eye" : "eyeOff"
                            color: lrow.layerVisible ? root.theme.ink : root.theme.inkSoft
                            TapHandler { onTapped: editor.setLayerVisible(lrow.layerId, !lrow.layerVisible) }
                        }
                        FlipIcon {
                            visible: root.rowH >= 22 && root.headerW > 90
                            size: Math.min(18, root.rowH - 6)
                            name: lrow.layerLocked ? "lock" : "unlock"
                            color: lrow.layerLocked ? root.theme.danger : root.theme.inkSoft
                            TapHandler { onTapped: editor.setLayerLocked(lrow.layerId, !lrow.layerLocked) }
                        }
                        Text {
                            width: root.headerW - (root.rowH >= 22 ? (root.headerW > 90 ? 51 : 31) : 11) - (lrow.layerEffects > 0 && root.headerW > 90 ? 20 : 0)
                            anchors.verticalCenter: parent.verticalCenter
                            text: lrow.layerName
                            elide: Text.ElideRight
                            font.pixelSize: root.rowH >= 24 ? 12 : 10
                            font.bold: lrow.current
                            color: lrow.layerVisible ? root.theme.ink : root.theme.inkSoft
                        }
                    }
                }
            }

                // rolagem vertical e escala das linhas pelo cabeçalho
                WheelHandler {
                    target: null
                    acceptedModifiers: Qt.NoModifier
                    property real last: 0
                    onRotationChanged: { root.rowsY = Math.max(0, Math.min(root.maxRowsY, root.rowsY - (rotation - last) * 3)); last = rotation }
                }
                WheelHandler {
                    target: null
                    acceptedModifiers: Qt.ControlModifier | Qt.ShiftModifier
                    property real last: 0
                    onRotationChanged: { timeline.scaleRows(rotation > last ? 1.1 : 1 / 1.1, root.rowH); last = rotation }
                }
                DragHandler {
                    target: null
                    acceptedDevices: PointerDevice.TouchScreen
                    yAxis.enabled: true
                    xAxis.enabled: false
                    property real startY: 0
                    onActiveChanged: startY = root.rowsY
                    onTranslationChanged: if (active) root.rowsY = Math.max(0, Math.min(root.maxRowsY, startY - translation.y))
                }
                PinchHandler { // pinça vertical no cabeçalho: altura das linhas
                    target: null
                    property real startH: 0
                    onActiveChanged: startH = root.rowH
                    onActiveScaleChanged: if (active) timeline.rowHeight = Math.max(18, Math.min(96, startH * activeScale))
                }
            }

            Rectangle { // rótulo da linha de áudio
                objectName: "timelineAudioHeader"
                visible: audioTrack.hasAudio
                y: root.rulerH + root.rowsViewH + root.gripH + 14
                width: root.headerW
                height: root.audioH
                radius: 6
                color: root.theme.creamDark
                Row {
                    anchors.centerIn: parent
                    spacing: 4
                    FlipIcon { name: "audio"; size: 16; color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: "Áudio"; font.pixelSize: 11; font.bold: true; color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
                }
                TapHandler { onTapped: root.audioRequested() }
            }

            // ---- quadros (uma coluna por tick)
            Item {
                id: frames
                x: root.headerW + 4
                width: parent.width - x
                height: parent.height

                ListView {
                    id: list
                    objectName: "timelineList"
                    width: parent.width
                    height: root.rulerH + root.rowsViewH + root.gripH
                    orientation: ListView.Horizontal
                    spacing: 0
                    clip: true
                    interactive: false // a rolagem é dos gestos abaixo (o arraste das células seleciona)
                    boundsBehavior: Flickable.StopAtBounds
                    model: timeline.ticks
                    delegate: Item {
                        id: tick
                        required property int index
                        required property int frameIndex
                        required property var frameId
                        required property int tickInFrame
                        required property int hold
                        required property bool selected
                        required property bool current
                        required property var revision
                        required property var cells
                        readonly property bool start: tick.tickInFrame === 0
                        width: root.cw
                        height: list.height

                        // régua: número do quadro no começo de cada quadro; marcas finas nos ticks de exposição
                        Rectangle {
                            width: parent.width
                            height: root.rulerH
                            color: tick.current ? root.theme.orangeSoft : (tick.selected ? root.theme.blueSoft : root.theme.cream)
                            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1.5; color: root.theme.pencil; opacity: 0.6 }
                            Rectangle { visible: tick.start; width: 1; height: parent.height; color: root.theme.panelEdge }
                            Rectangle { visible: !tick.start; width: 1; height: 5; y: parent.height - 5; color: root.theme.inkSoft }
                            Text {
                                visible: tick.start && (root.cw * tick.hold >= 18 || (tick.frameIndex + 1) % 5 === 0 || tick.current)
                                x: tick.current ? 9 : 3 // não fica sob a bolinha do playhead
                                anchors.verticalCenter: parent.verticalCenter
                                text: tick.frameIndex + 1
                                font.pixelSize: 11
                                font.bold: tick.current
                                color: tick.current ? root.theme.ink : root.theme.inkSoft
                            }
                        }
                        // células: uma por camada (recortadas na parte visível e roladas por rowsY)
                        Item {
                            y: root.rulerH
                            width: parent.width
                            height: root.rowsViewH
                            clip: true
                        Column {
                            y: -root.rowsY
                            Repeater {
                                model: tick.cells
                                Item {
                                    id: cell
                                    required property var modelData
                                    readonly property bool showThumb: !cell.modelData.empty && !cell.modelData.held && root.cw >= 22 && root.rowH >= 20
                                    width: root.cw
                                    height: root.rowH
                                    Rectangle { // a folha pautada do caderno (a linha da camada atual fica mais clara)
                                        anchors.fill: parent
                                        anchors.leftMargin: tick.start ? 1 : 0
                                        color: tick.selected ? "#D6E8FF" : (cell.modelData.layer === editor.currentLayerId ? root.theme.paper : "#F8F1E0")
                                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: root.theme.ruled }
                                    }
                                    Rectangle { visible: tick.start; width: 1; height: parent.height; color: root.theme.panelEdge; opacity: 0.7 }
                                    Rectangle { // o desenho do quadro é uma folhinha sobre a pauta (com sombra)
                                        visible: cell.showThumb
                                        anchors.fill: parent
                                        anchors.margins: 2
                                        anchors.leftMargin: 3
                                        radius: 2
                                        color: "#FFFFFF"
                                        border.width: 1
                                        border.color: "#D8C9A8"
                                        Rectangle { anchors.top: parent.bottom; x: 2; width: parent.width - 1; height: 1.5; color: "#33201000" }
                                    }
                                    ThumbnailItem {
                                        visible: cell.showThumb
                                        anchors.fill: parent
                                        anchors.margins: 3
                                        renderer: editor.renderer
                                        frameId: tick.frameId
                                        layerId: cell.modelData.layer
                                        revision: cell.modelData.content
                                    }
                                    Rectangle { // desenho, pequeno demais para miniatura
                                        visible: !cell.modelData.empty && !cell.modelData.held && !cell.showThumb
                                        anchors.centerIn: parent
                                        width: Math.min(9, root.cw - 2); height: width; radius: width / 2
                                        color: root.theme.ink
                                    }
                                    Rectangle { // Mega Update: imagem (verde) ou vídeo (roxo) nos quadros em que aparece
                                        objectName: "mediaBar"
                                        visible: cell.modelData.media !== "" && cell.modelData.mediaOn === true
                                        anchors.verticalCenter: parent.verticalCenter
                                        x: cell.modelData.mediaStart ? 2 : 0
                                        width: parent.width - x
                                        height: Math.min(parent.height - 4, 12)
                                        radius: cell.modelData.mediaStart ? 3 : 0
                                        color: cell.modelData.media === "video" ? root.theme.mediaVideo : root.theme.mediaImage
                                        FlipIcon {
                                            visible: cell.modelData.mediaStart === true && root.cw >= 16
                                            anchors.verticalCenter: parent.verticalCenter
                                            x: 1
                                            name: cell.modelData.media === "video" ? "play" : "image"
                                            size: Math.min(12, parent.height)
                                            color: root.theme.ink
                                        }
                                    }
                                    Rectangle { // exposição: o mesmo desenho continua na tela
                                        objectName: "exposureBar"
                                        visible: cell.modelData.held
                                        anchors.verticalCenter: parent.verticalCenter
                                        x: tick.start ? 2 : 0
                                        width: parent.width - (tick.start ? 2 : 0)
                                        height: 3.5
                                        radius: 1.75
                                        color: root.theme.pencil
                                    }
                                }
                            }
                        }
                        }
                        // faixa dos quadros selecionados: arrastar daqui move a seleção
                        Rectangle {
                            visible: tick.selected
                            y: root.rulerH + root.rowsViewH + 2
                            width: parent.width
                            height: root.gripH - 3
                            radius: tick.start ? 4 : 0
                            color: root.theme.blue
                        }
                    }
                }

                // ---- entrada: régua (playhead)
                Item {
                    objectName: "timelineRuler"
                    width: list.width
                    height: root.rulerH
                    TapHandler {
                        onTapped: timeline.scrubTo(timeline.frameAtX(point.position.x + list.contentX))
                        onDoubleTapped: list.contentX = timeline.doubleTapZoom(point.position.x, list.contentX, list.width)
                    }
                    DragHandler {
                        target: null
                        onCentroidChanged: if (active) timeline.scrubTo(timeline.frameAtX(centroid.position.x + list.contentX))
                    }
                }
                // ---- entrada: células
                Item {
                    id: cellInput
                    objectName: "timelineCells"
                    y: root.rulerH
                    width: list.width
                    height: root.rowsViewH
                    TapHandler {
                        acceptedModifiers: Qt.NoModifier
                        onTapped: timeline.clickCell(timeline.frameAtX(point.position.x + list.contentX), Math.floor((point.position.y + root.rowsY) / root.rowH), 0)
                        onDoubleTapped: list.contentX = timeline.doubleTapZoom(point.position.x, list.contentX, list.width)
                    }
                    TapHandler {
                        acceptedModifiers: Qt.ShiftModifier
                        onTapped: timeline.clickFrame(timeline.frameAtX(point.position.x + list.contentX), 1)
                    }
                    TapHandler {
                        acceptedModifiers: Qt.ControlModifier
                        onTapped: timeline.clickFrame(timeline.frameAtX(point.position.x + list.contentX), 2)
                    }
                    DragHandler { // mouse e caneta: arrastar = selecionar a sequência
                        id: mouseSelect
                        target: null
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.Stylus
                        onActiveChanged: if (active) timeline.clickCell(timeline.frameAtX(centroid.pressPosition.x + list.contentX), Math.floor((centroid.pressPosition.y + root.rowsY) / root.rowH), 0)
                        onCentroidChanged: if (active) timeline.dragSelectTo(timeline.frameAtX(centroid.position.x + list.contentX))
                    }
                    DragHandler { // dedo: rolar (ou selecionar no modo seleção)
                        target: null
                        acceptedDevices: PointerDevice.TouchScreen
                        property real startX: 0
                        onActiveChanged: {
                            startX = list.contentX
                            if (active && root.selectMode)
                                timeline.clickCell(timeline.frameAtX(centroid.pressPosition.x + list.contentX), Math.floor((centroid.pressPosition.y + root.rowsY) / root.rowH), 0)
                        }
                        onTranslationChanged: if (active) {
                            if (root.selectMode)
                                timeline.dragSelectTo(timeline.frameAtX(centroid.position.x + list.contentX))
                            else
                                list.contentX = Math.max(0, Math.min(root.maxX, startX - translation.x))
                        }
                    }
                    PinchHandler { // zoom temporal com dois dedos (sensibilidade das preferências)
                        target: null
                        property real startWidth: 0
                        onActiveChanged: startWidth = timeline.cellWidth
                        onActiveScaleChanged: if (active) timeline.cellWidth = startWidth * Math.pow(activeScale, gestures.timelineZoom)
                    }
                    WheelHandler { // roda: rolar
                        target: null
                        acceptedModifiers: Qt.NoModifier
                        property real last: 0
                        onRotationChanged: { list.contentX = Math.max(0, Math.min(root.maxX, list.contentX - (rotation - last) * 4)); last = rotation }
                    }
                    WheelHandler { // Shift + roda: rolar as linhas na vertical
                        target: null
                        acceptedModifiers: Qt.ShiftModifier
                        property real last: 0
                        onRotationChanged: { root.rowsY = Math.max(0, Math.min(root.maxRowsY, root.rowsY - (rotation - last) * 3)); last = rotation }
                    }
                    WheelHandler { // Ctrl + roda: zoom temporal em torno do cursor
                        target: null
                        acceptedModifiers: Qt.ControlModifier
                        property real last: 0
                        onRotationChanged: { list.contentX = timeline.zoomAtX(Math.pow(rotation > last ? 1.15 : 1 / 1.15, gestures.timelineZoom), point.position.x, list.contentX, list.width); last = rotation }
                    }
                    WheelHandler { // Ctrl + Shift + roda: altura das linhas
                        target: null
                        acceptedModifiers: Qt.ControlModifier | Qt.ShiftModifier
                        property real last: 0
                        onRotationChanged: { timeline.scaleRows(rotation > last ? 1.1 : 1 / 1.1, root.rowH); last = rotation }
                    }
                }
                // ---- entrada: faixa de mover
                Item {
                    objectName: "timelineMoveStrip"
                    y: root.rulerH + root.rowsViewH
                    width: list.width
                    height: root.gripH + 2
                    DragHandler {
                        target: null
                        grabPermissions: PointerHandler.TakeOverForbidden
                        property bool valid: false
                        onActiveChanged: {
                            if (active) {
                                valid = timeline.isSelected(timeline.frameAtX(centroid.pressPosition.x + list.contentX))
                            } else {
                                if (valid && root.dropGap >= 0)
                                    timeline.moveSelectionTo(root.dropGap)
                                root.dropGap = -1
                            }
                        }
                        onCentroidChanged: if (active && valid) root.dropGap = timeline.gapAtX(centroid.position.x + list.contentX)
                    }
                }
                // ---- alça de exposição do quadro atual (borda direita)
                Rectangle {
                    objectName: "holdHandle"
                    x: (timeline.cellWidth, timeline.totalTicks, list.contentX, timeline.currentHold,
                        timeline.frameX(editor.currentIndex) + timeline.frameWidth(editor.currentIndex) - list.contentX - width / 2)
                    y: root.rulerH + 2
                    width: 12
                    height: Math.max(16, root.rowsViewH - 4)
                    radius: 6
                    visible: x > -width && x < list.width
                    color: holdDrag.active ? root.theme.orange : "#AAFFA726"
                    border.width: 1
                    border.color: "white"
                    DragHandler {
                        id: holdDrag
                        target: null
                        grabPermissions: PointerHandler.TakeOverForbidden // a seleção das células por baixo não rouba o arraste
                        property int startHold: 1
                        onActiveChanged: active ? startHold = timeline.currentHold : timeline.endHoldDrag()
                        onTranslationChanged: if (active) timeline.dragHold(editor.currentIndex, Math.max(1, startHold + Math.round(translation.x / timeline.cellWidth)))
                    }
                }
                // ---- quadro atual (moldura laranja em todas as camadas) e playhead na borda esquerda dele
                Rectangle {
                    objectName: "currentFrameBox"
                    x: (timeline.cellWidth, timeline.totalTicks, list.contentX, timeline.currentHold,
                        timeline.frameX(editor.currentIndex) - list.contentX)
                    y: root.rulerH
                    width: timeline.frameWidth(editor.currentIndex) + 0 * timeline.cellWidth * timeline.currentHold
                    height: root.rowsViewH
                    color: "transparent" // (sem tinta por cima: as miniaturas mostram as cores exatas)
                    border.width: 2
                    border.color: root.theme.orange
                    radius: 3
                }
                Rectangle {
                    objectName: "playhead"
                    x: (timeline.cellWidth, timeline.totalTicks, list.contentX, timeline.currentHold,
                        timeline.frameX(editor.currentIndex) - list.contentX - 1)
                    width: 2
                    height: root.rulerH + root.rowsViewH
                    visible: x > -2 && x < list.width
                    color: root.theme.orange
                    Shape { // marcador de página (fita com o corte em V) no alto da régua
                        x: -6
                        y: -3
                        width: 14
                        height: 19
                        ShapePath {
                            fillColor: root.theme.orange
                            strokeColor: "#B86500"
                            strokeWidth: 1.2
                            joinStyle: ShapePath.RoundJoin
                            startX: 0; startY: 0
                            PathLine { x: 14; y: 0 }
                            PathLine { x: 14; y: 18 }
                            PathLine { x: 7; y: 13 }
                            PathLine { x: 0; y: 18 }
                            PathLine { x: 0; y: 0 }
                        }
                    }
                }
                // ---- onde os quadros vão entrar ao soltar
                Rectangle {
                    objectName: "dropMarker"
                    visible: root.dropGap >= 0
                    x: (timeline.cellWidth, root.dropGap < 0 ? 0 : timeline.frameX(root.dropGap) - list.contentX - 2)
                    width: 4
                    height: root.rulerH + root.rowsViewH + root.gripH
                    radius: 2
                    color: root.theme.blueDark
                }
                // ---- navegação horizontal
                Item {
                    id: scroll
                    objectName: "timelineScrollbar"
                    y: list.height + 2
                    width: list.width
                    height: 10
                    visible: list.contentWidth > list.width
                    Rectangle { anchors.fill: parent; radius: 5; color: root.theme.creamDark }
                    Rectangle {
                        objectName: "timelineScrollThumb"
                        width: Math.max(28, scroll.width * list.width / Math.max(list.width, list.contentWidth))
                        height: parent.height
                        radius: 5
                        x: root.maxX > 0 ? list.contentX / root.maxX * (scroll.width - width) : 0
                        color: root.theme.inkSoft
                    }
                    TapHandler { onTapped: list.contentX = Math.max(0, Math.min(root.maxX, point.position.x / scroll.width * list.contentWidth - list.width / 2)) }
                    DragHandler {
                        target: null
                        property real startX: 0
                        onActiveChanged: startX = list.contentX
                        onTranslationChanged: if (active) list.contentX = Math.max(0, Math.min(root.maxX, startX + translation.x * list.contentWidth / scroll.width))
                    }
                }
                // ---- áudio (Mega Update): os clipes das faixas VISÍVEIS, alinhados com os quadros, numa linha só (cada faixa
                // com a sua cor); tocar abre a Área de Áudio
                Rectangle {
                    objectName: "timelineAudioRow"
                    visible: audioTrack.hasAudio
                    y: list.height + 14
                    width: list.width
                    height: root.audioH
                    radius: 6
                    color: "#EAF2FB"
                    border.width: 1
                    border.color: root.theme.panelEdge
                    clip: true
                    readonly property real pps: timeline.cellWidth * audioTrack.framesPerSecond
                    Repeater {
                        model: audioTrack.clips
                        Rectangle {
                            visible: laneVisible
                            x: start * parent.pps - list.contentX
                            y: 2
                            width: Math.max(2, length * parent.pps)
                            height: parent.height - 4
                            radius: 3
                            color: ["#D6E6FA", "#FCE3C2", "#DDF2DC", "#F6DAE8", "#E7E0F7"][laneRow % 5]
                            border.width: 1
                            border.color: laneAudible ? root.theme.blue : root.theme.inkSoft
                            opacity: laneAudible ? 1 : 0.45
                            Waveform {
                                objectName: index === 0 ? "timelineWaveform" : "timelineWaveform_" + index
                                anchors.fill: parent
                                anchors.margins: 1
                                mode: "clip"
                                showEnvelope: false
                                peaks: model.peaks
                                duration: sourceDuration
                                trimStart: model.trimStart
                                trimEnd: model.trimEnd
                                volume: gain
                                fadeIn: model.fadeIn
                                fadeOut: model.fadeOut
                                keys: model.keys
                                color: root.theme.blue
                            }
                        }
                    }
                    TapHandler { onTapped: root.audioRequested() }
                }
            }
        }
    }

    // ------------------------------------------------------------------ vista da timeline (zoom e linhas)
    Rectangle {
        objectName: "timelineViewPanel"
        visible: root.viewOpen
        anchors.right: parent.right
        anchors.bottom: parent.top
        anchors.bottomMargin: 6
        width: viewFlow.implicitWidth + 24
        height: viewFlow.implicitHeight + 24
        radius: root.theme.radius
        color: root.theme.panel
        border.width: 2
        border.color: root.theme.panelEdge
        z: 30
        Row {
            id: viewFlow
            x: 12
            y: 12
            spacing: 4
                    FlipButton { objectName: "timelineZoomOutButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "zoomOut"; onClicked: timeline.zoomBy(1 / 1.25) }
                    FlipButton { objectName: "timelineZoomInButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "zoomIn"; onClicked: timeline.zoomBy(1.25) }
                    FlipButton { objectName: "timelineFitButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "fit"; onClicked: { timeline.fitAll(list.width); list.contentX = 0 } }
                    FlipButton { objectName: "centerPlayheadButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "target"; onClicked: list.contentX = timeline.centeredContentX(editor.currentIndex, list.width) }
                    FlipButton { objectName: "rowsLessButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "rowsLess"; onClicked: timeline.scaleRows(1 / 1.25, root.rowH) }
                    FlipButton { objectName: "rowsMoreButton"; width: root.toolSize; height: root.toolSize; iconSize: 22; icon: "rowsMore"; onClicked: timeline.scaleRows(1.25, root.rowH) }
                    FlipButton { objectName: "rowsAutoButton"; width: 48; height: 40; text: "A"; label: "Linhas automáticas"; active: timeline.rowHeight === 0; onClicked: timeline.autoRows() }
        }
    }

    // ------------------------------------------------------------------ onion skin
    Rectangle {
        objectName: "onionPanel"
        visible: root.onionOpen
        anchors.right: parent.right
        anchors.bottom: parent.top
        anchors.bottomMargin: 6
        width: 270
        height: onionColumn.implicitHeight + 24
        radius: root.theme.radius
        color: root.theme.panel
        border.width: 2
        border.color: root.theme.panelEdge
        z: 30
        Column {
            id: onionColumn
            x: 12
            y: 12
            width: parent.width - 24
            spacing: 8
            Row {
                spacing: 8
                FlipIcon { name: "onion"; size: 22; color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
                Text { text: "Onion skin"; font.pixelSize: 16; font.bold: true; color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
                FlipButton { objectName: "onionEnableButton"; height: 36; text: editor.onionSkin ? "Ligado" : "Desligado"; active: editor.onionSkin; onClicked: editor.onionSkin = !editor.onionSkin }
            }
            Row {
                spacing: 6
                Text { width: 86; text: "Anteriores"; font.pixelSize: 13; color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
                FlipButton { objectName: "onionBeforeMinus"; width: 34; height: 34; iconSize: 16; icon: "minus"; onClicked: timeline.onionBefore = timeline.onionBefore - 1 }
                Text { objectName: "onionBeforeText"; width: 22; horizontalAlignment: Text.AlignHCenter; text: timeline.onionBefore; font.pixelSize: 15; font.bold: true; color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
                FlipButton { objectName: "onionBeforePlus"; width: 34; height: 34; iconSize: 16; icon: "plus"; onClicked: timeline.onionBefore = timeline.onionBefore + 1 }
            }
            Row {
                spacing: 6
                Text { width: 86; text: "Seguintes"; font.pixelSize: 13; color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
                FlipButton { objectName: "onionAfterMinus"; width: 34; height: 34; iconSize: 16; icon: "minus"; onClicked: timeline.onionAfter = timeline.onionAfter - 1 }
                Text { objectName: "onionAfterText"; width: 22; horizontalAlignment: Text.AlignHCenter; text: timeline.onionAfter; font.pixelSize: 15; font.bold: true; color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
                FlipButton { objectName: "onionAfterPlus"; width: 34; height: 34; iconSize: 16; icon: "plus"; onClicked: timeline.onionAfter = timeline.onionAfter + 1 }
            }
            ValueSlider { objectName: "onionOpacitySlider"; width: parent.width; control: timeline.onionOpacityControl }
            FlipButton {
                objectName: "onionTintButton"
                height: 36
                text: "Colorir (antes / depois)"
                active: timeline.onionTint
                onClicked: timeline.onionTint = !timeline.onionTint
            }
        }
    }
}
