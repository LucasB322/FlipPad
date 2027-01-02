import QtQuick
import QtQuick.Layouts
import FlipPad 1.0
import PaperCraft 1.0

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
//
// PaperCraft: a timeline é escrita na folha do caderno (Notebook, no EditorView). Cada camada é uma ficha de cartolina,
// cada desenho é uma folhinha colada na sua casa, e o quadro atual é uma peça azul ERGUIDA por baixo da coluna, com o
// marcador laranja em cima. As contas, a seleção e os gestos são os da versão atual (TimelineController, em C++).
Item {
    id: root
    readonly property Theme theme: Theme {}
    property bool selectMode: false
    // as fichas de Vista e de Onion skin: aqui só se sabe se estão abertas. Elas ficam na camada das janelas do editor
    // (EditorView), acima da divisa, e não dentro do caderno
    property bool viewOpen: false
    property bool onionOpen: false
    readonly property var fitAll: () => { timeline.fitAll(list.width); list.contentX = 0 }
    readonly property var centerPlayhead: () => { list.contentX = timeline.centeredContentX(editor.currentIndex, list.width) }
    signal audioRequested() // tocar na linha do áudio abre a Área de Áudio
    signal removeRequested() // excluir os quadros escolhidos (o editor pergunta antes, se for o caso)
    readonly property real audioH: audioTrack.hasAudio ? 30 : 0
    readonly property real headerW: Math.round((width < 560 ? 84 : 124) * (0.5 + 0.5 * Access.textScale))
    readonly property real toolSize: Math.round((width < 560 ? 36 : 35) * Access.targetScale) // a fileira de ações
    readonly property bool named: Access.iconLabels && root.height >= 190 // celular deitado: a altura é das linhas das camadas
    readonly property real toolW: root.named ? Math.max(toolSize, Math.round(40 + 22 * Access.textScale)) : toolSize
    readonly property real toolH: root.named ? Math.max(toolSize, Math.round(28 + 22 * Access.textScale)) : toolSize
    readonly property real rulerH: Math.round(20 * Math.min(1.35, Access.textScale))
    readonly property real gripH: 11
    readonly property real rowsAvail: Math.max(18, body.height - rulerH - gripH - 13 - (audioH > 0 ? audioH + 4 : 0))
    readonly property real fittedRowH: Math.max(18, Math.min(46, rowsAvail / Math.max(1, editor.layerCount)))
    readonly property real rowH: timeline.rowHeight > 0 ? timeline.rowHeight : fittedRowH
    readonly property real rowsH: rowH * editor.layerCount
    readonly property real rowsViewH: Math.min(rowsH, rowsAvail) // parte visível das linhas (o resto rola)
    readonly property real maxRowsY: Math.max(0, rowsH - rowsViewH)
    property real rowsY: 0
    onMaxRowsYChanged: rowsY = Math.min(rowsY, maxRowsY)
    // a camada atual sempre à vista (rola só o necessário), também quando a altura muda: no celular deitado cabe uma linha só
    property int currentRow: editor.layerCount - 1 - editor.currentLayerIndex
    readonly property var showCurrentRow: () => { rowsY = Math.max(0, Math.min(currentRow * rowH, Math.max(rowsY, (currentRow + 1) * rowH - rowsViewH))) }
    onCurrentRowChanged: showCurrentRow()
    onRowsViewHChanged: showCurrentRow()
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

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        anchors.topMargin: 3
        anchors.bottomMargin: 1
        spacing: Math.round(3 * Access.gap)

        // ------------------------------------------------------------------ ações
        Flickable {
            Layout.fillWidth: true
            Layout.preferredHeight: root.toolH + 4 // a parede e a sombra dos botões, abaixo deles
            Layout.bottomMargin: -4
            contentWidth: tools.implicitWidth
            clip: true
            interactive: contentWidth > width
            boundsBehavior: Flickable.StopAtBounds
            Row {
                id: tools
                spacing: Math.round(4 * Access.gap)
                HelpButton { topic: "timeline"; anchors.verticalCenter: parent.verticalCenter }
                FlipButton { objectName: "addFrameButton"; label: qsTr("Novo quadro"); implicitWidth: root.toolW; implicitHeight: root.toolH; captions: root.named; iconSize: 20; primary: true; icon: "plus"; onClicked: timeline.addFrame() }
                FlipButton { objectName: "duplicateFrameButton"; label: qsTr("Duplicar quadros"); caption: qsTr("Duplicar"); implicitWidth: root.toolW; implicitHeight: root.toolH; captions: root.named; iconSize: 20; icon: "duplicate"; iconColor: root.theme.iconGreen; onClicked: timeline.duplicateSelection() }
                FlipButton { objectName: "copyFramesButton"; label: qsTr("Copiar quadros"); caption: qsTr("Copiar"); implicitWidth: root.toolW; implicitHeight: root.toolH; captions: root.named; iconSize: 20; icon: "copy"; iconColor: root.theme.iconSave; onClicked: timeline.copySelection() }
                FlipButton { objectName: "cutFramesButton"; label: qsTr("Recortar quadros"); caption: qsTr("Recortar"); implicitWidth: root.toolW; implicitHeight: root.toolH; captions: root.named; iconSize: 20; icon: "cut"; onClicked: timeline.cutSelection() }
                FlipButton { objectName: "pasteFramesButton"; label: qsTr("Colar quadros"); caption: qsTr("Colar"); implicitWidth: root.toolW; implicitHeight: root.toolH; captions: root.named; iconSize: 20; icon: "paste"; iconColor: root.theme.iconFolder; enabled: timeline.canPaste; onClicked: timeline.paste() }
                FlipButton { objectName: "deleteFrameButton"; label: qsTr("Excluir quadros"); caption: qsTr("Excluir"); implicitWidth: root.toolW; implicitHeight: root.toolH; captions: root.named; iconSize: 20; icon: "trash"; danger: true; enabled: editor.canDeleteFrame; onClicked: root.removeRequested() }
                Groove { vertical: true; length: 24; y: (root.toolH - 24) / 2 }
                FlipButton { objectName: "moveFrameLeftButton"; label: qsTr("Mover quadros para trás"); caption: qsTr("Para trás"); implicitWidth: root.toolW; implicitHeight: root.toolH; captions: root.named; iconSize: 20; icon: "chevronLeft"; onClicked: timeline.moveSelectionBy(-1) }
                FlipButton { objectName: "moveFrameRightButton"; label: qsTr("Mover quadros para a frente"); caption: qsTr("Para a frente"); implicitWidth: root.toolW; implicitHeight: root.toolH; captions: root.named; iconSize: 20; icon: "chevronRight"; onClicked: timeline.moveSelectionBy(1) }
                Groove { vertical: true; length: 24; y: (root.toolH - 24) / 2 }
                FlipButton { objectName: "flipHorizontalButton"; caption: qsTr("Espelhar"); implicitWidth: root.toolW; implicitHeight: root.toolH; captions: root.named; iconSize: 20; icon: "flipH"; iconColor: root.theme.iconSave; onClicked: timeline.mirrorSelection(true) }
                FlipButton { objectName: "flipVerticalButton"; caption: qsTr("Virar"); implicitWidth: root.toolW; implicitHeight: root.toolH; captions: root.named; iconSize: 20; icon: "flipV"; iconColor: root.theme.iconSave; onClicked: timeline.mirrorSelection(false) }
                FlipButton { objectName: "clearFramesButton"; implicitWidth: root.toolW; implicitHeight: root.toolH; captions: root.named; iconSize: 20; icon: "eraseAll"; danger: true; onClicked: Access.confirm(qsTr("Limpar o desenho dos quadros escolhidos?"), qsTr("Limpar"), () => timeline.clearSelection()) }
                FlipButton {
                    objectName: "contentScopeButton"
                    height: root.toolH
                    label: qsTr("Copiar, limpar e espelhar: %1").arg(timeline.contentScope === "all" ? qsTr("todas as camadas") : qsTr("só esta camada"))
                    text: timeline.contentScope === "all" ? qsTr("Todas") : qsTr("Camada")
                    active: timeline.contentScope === "all"
                    onClicked: timeline.contentScope = timeline.contentScope === "all" ? "layer" : "all"
                }
                Groove { vertical: true; length: 24; y: (root.toolH - 24) / 2 }
                FlipButton { objectName: "holdMinusButton"; label: qsTr("Quadro mais curto"); caption: qsTr("Mais curto"); hint: qsTr("Exposição: %1").arg(timeline.currentHold); implicitWidth: Math.round(34 * Access.targetScale) + (root.named ? 22 : 0); implicitHeight: root.toolH; captions: root.named; iconSize: 18; icon: "minus"; enabled: timeline.currentHold > 1; onClicked: timeline.changeSelectionHold(-1) }
                Item { // a exposição do quadro: um encaixe bege na folha (como o zoom do Stage)
                    width: Math.round(56 * Access.textScale); height: root.toolH
                    CraftSurface { anchors.fill: parent; anchors.bottomMargin: 3; material: "cartolina"; radius: 9; color: root.theme.tan; floorColor: root.theme.night ? root.theme.paper : "#F7EEDB"; thickness: 0; shadow: 0; recess: 2.6; rim: 3 }
                    Row {
                        anchors.centerIn: parent
                        anchors.verticalCenterOffset: -1
                        spacing: Math.round(2 * Access.gap)
                        FlipIcon { name: "clock"; size: 15; color: root.theme.inkSoft; anchors.verticalCenter: parent.verticalCenter }
                        Text { objectName: "holdText"; text: "×" + timeline.currentHold; font.pixelSize: Math.round(14 * Access.textScale); font.bold: true; color: root.theme.ink }
                    }
                }
                FlipButton { objectName: "holdPlusButton"; label: qsTr("Quadro mais longo"); caption: qsTr("Mais longo"); hint: qsTr("Exposição: %1").arg(timeline.currentHold); implicitWidth: Math.round(34 * Access.targetScale) + (root.named ? 22 : 0); implicitHeight: root.toolH; captions: root.named; iconSize: 18; icon: "plus"; onClicked: timeline.changeSelectionHold(1) }
                Groove { vertical: true; length: 24; y: (root.toolH - 24) / 2 }
                // V.3 fase 9: os 7 ajustes de VISTA (zoom, ajustar, centralizar, linhas) ficam num painel só
                FlipButton { objectName: "timelineViewButton"; implicitWidth: root.toolW; implicitHeight: root.toolH; captions: root.named; iconSize: 20; icon: "zoomIn"; label: qsTr("Vista da timeline"); caption: qsTr("Vista"); active: root.viewOpen; onClicked: { root.viewOpen = !root.viewOpen; root.onionOpen = false } }
                FlipButton { objectName: "selectModeButton"; label: qsTr("Arrastar seleciona quadros"); caption: qsTr("Selecionar"); implicitWidth: root.toolW; implicitHeight: root.toolH; captions: root.named; iconSize: 20; icon: "select"; active: root.selectMode; onClicked: root.selectMode = !root.selectMode }
                FlipButton { objectName: "onionSettingsButton"; label: qsTr("Painel do Onion skin"); caption: qsTr("Onion skin"); implicitWidth: root.toolW; implicitHeight: root.toolH; captions: root.named; iconSize: 20; icon: "onion"; active: root.onionOpen || editor.onionSkin; onClicked: { root.onionOpen = !root.onionOpen; root.viewOpen = false } }
                Text {
                    objectName: "selectionLabel"
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: 6
                    text: timeline.selectionLabel + (timeline.status !== "" ? "  ·  " + timeline.status : "")
                    font.pixelSize: Math.round(13 * Access.textScale)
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
            Tag { // quantos quadros há
                y: 1
                width: root.headerW - 4
                height: root.rulerH - 3
                pixelSize: 11
                text: editor.frameCount === 1 ? qsTr("1 quadro") : qsTr("%n quadros", "", editor.frameCount)
            }
            Item { // cabeçalho das linhas: recortado na parte visível e rolado por rowsY
                id: layerHeader
                objectName: "timelineLayerHeader"
                y: root.rulerH
                width: root.headerW
                height: root.rowsViewH
                clip: true
            ListView {
                id: layerRows
                objectName: "timelineLayerRows"
                y: -root.rowsY
                width: root.headerW
                height: root.rowsH
                interactive: false
                verticalLayoutDirection: ListView.BottomToTop // linha 0 (fundo) embaixo
                model: editor.layers
                delegate: Item {
                    id: lrow
                    required property int index
                    required property var layerId
                    required property string layerName
                    required property bool layerVisible
                    required property bool layerLocked
                    required property string layerContent // "drawing", "image" ou "video"
                    required property int layerEffects
                    readonly property bool current: lrow.layerId === editor.currentLayerId
                    width: root.headerW
                    height: root.rowH
                    Accessible.role: Accessible.ListItem
                    Accessible.name: qsTr("Camada %1").arg(lrow.layerName) + (lrow.layerVisible ? "" : ", " + qsTr("oculta")) + (lrow.layerLocked ? ", " + qsTr("bloqueada") : "")
                    Accessible.checkable: true
                    Accessible.checked: lrow.current
                    Accessible.focusable: true
                    Accessible.onPressAction: editor.selectLayer(lrow.layerId)
                    CraftSurface { // a ficha da camada: a escolhida é azul e um pouco mais alta
                        width: parent.width - 5
                        height: parent.height - 5
                        y: 1
                        x: 1
                        material: "cartolina"
                        variant: lrow.index
                        radius: 6
                        color: lrow.current ? root.theme.blueSoft : root.theme.panel
                        sideColor: lrow.current ? root.theme.blueWall : root.theme.cardWall
                        thickness: 3
                        elevation: lrow.current ? 1.5 : 0
                    }
                    Rectangle { // Parte 3: o tipo da camada pela cor (a mesma do painel de camadas): desenho, imagem, vídeo
                        objectName: "timelineLayerKind"
                        x: 3
                        y: 4
                        width: 4
                        height: parent.height - 11
                        radius: 2
                        color: lrow.layerContent === "video" ? root.theme.kindVideo
                             : lrow.layerContent === "image" ? root.theme.kindImage : root.theme.kindDrawing
                    }
                    Rectangle { // efeitos ligados nesta camada
                        objectName: "timelineLayerFx"
                        visible: lrow.layerEffects > 0 && root.rowH >= 20 && root.headerW > 90
                        anchors.right: parent.right
                        anchors.rightMargin: 9
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.verticalCenterOffset: -1
                        width: 18
                        height: 14
                        radius: 4
                        color: root.theme.kindEffects
                        Text { anchors.centerIn: parent; text: "fx"; font.pixelSize: Math.round(9 * Access.textScale); font.bold: true; color: root.theme.ink }
                    }
                    TapHandler { onTapped: editor.selectLayer(lrow.layerId) }
                    Row {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.verticalCenterOffset: -1.5 // o centro da face da ficha
                        spacing: Math.round(2 * Access.gap)
                        FlipIcon {
                            objectName: "timelineLayerEye"
                            visible: root.rowH >= 22
                            size: Math.min(17, root.rowH - 7)
                            name: lrow.layerVisible ? "eye" : "eyeOff"
                            color: lrow.layerVisible ? root.theme.ink : root.theme.inkSoft
                            TapHandler { onTapped: editor.setLayerVisible(lrow.layerId, !lrow.layerVisible) }
                        }
                        FlipIcon {
                            visible: root.rowH >= 22 && root.headerW > 90
                            size: Math.min(17, root.rowH - 7)
                            name: lrow.layerLocked ? "lock" : "unlock"
                            color: lrow.layerLocked ? root.theme.danger : root.theme.inkSoft
                            TapHandler { onTapped: editor.setLayerLocked(lrow.layerId, !lrow.layerLocked) }
                        }
                        Text {
                            width: root.headerW - (root.rowH >= 22 ? (root.headerW > 90 ? 58 : 38) : 18) - (lrow.layerEffects > 0 && root.headerW > 90 ? 20 : 0)
                            anchors.verticalCenter: parent.verticalCenter
                            text: lrow.layerName
                            Accessible.ignored: true
                            fontSizeMode: Text.HorizontalFit
                            minimumPixelSize: 9
                            elide: Text.ElideRight
                            font.pixelSize: Math.round((root.rowH >= 24 ? 12 : 10) * Access.textScale)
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
                    onTranslationChanged: if (active) root.rowsY = Math.max(0, Math.min(root.maxRowsY, startY - translation.y / Access.scale))
                }
                PinchHandler { // pinça vertical no cabeçalho: altura das linhas
                    target: null
                    property real startH: 0
                    onActiveChanged: startH = root.rowH
                    onActiveScaleChanged: if (active) timeline.rowHeight = Math.max(18, Math.min(96, startH * activeScale))
                }
            }

            Item { // rótulo da linha de áudio
                objectName: "timelineAudioHeader"
                visible: audioTrack.hasAudio
                y: root.rulerH + root.rowsViewH + root.gripH + 13
                width: root.headerW
                height: root.audioH
                CraftSurface { x: 1; y: 1; width: parent.width - 5; height: parent.height - 5; radius: 6; material: "cartolina"; color: root.theme.contrast ? root.theme.panel : "#FCE3C2"; thickness: 3 }
                Row {
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: -1.5
                    spacing: Math.round(4 * Access.gap)
                    FlipIcon { name: "audio"; size: 16; color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
                    Text { Accessible.ignored: true; text: qsTr("Áudio"); font.pixelSize: Math.round(11 * Access.textScale); font.bold: true; color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
                }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Abrir a Área de Áudio")
                Accessible.focusable: true
                Accessible.onPressAction: root.audioRequested()
                TapHandler { onTapped: root.audioRequested() }
            }

            // ---- quadros (uma coluna por tick)
            Item {
                id: frames
                x: root.headerW + 4
                width: parent.width - x
                height: parent.height

                Repeater { // a pauta do caderno: atravessa a folha inteira, uma linha por camada
                    model: editor.layerCount
                    Rectangle {
                        required property int index
                        y: root.rulerH + (index + 1) * root.rowH - root.rowsY - 1
                        visible: y > root.rulerH && y <= root.rulerH + root.rowsViewH
                        width: list.width
                        height: 1
                        color: "#33889DB5"
                    }
                }
                // ---- quadro atual: uma peça de cartolina azul erguida POR BAIXO da coluna (nada cobre as miniaturas)
                Item {
                    width: list.width + 6
                    height: list.height + 8
                    clip: true
                    Item {
                        objectName: "currentFrameBox"
                        x: (timeline.cellWidth, timeline.totalTicks, list.contentX, timeline.currentHold,
                            timeline.frameX(editor.currentIndex) - list.contentX)
                        y: root.rulerH
                        width: timeline.frameWidth(editor.currentIndex) + 0 * timeline.cellWidth * timeline.currentHold
                        height: root.rowsViewH
                        CraftSurface {
                            x: 0
                            y: -3
                            width: parent.width
                            height: parent.height + 5
                            material: "cartolina"
                            color: root.theme.contrast ? root.theme.blueSoft : "#CFE1F4"
                            sideColor: root.theme.contrast ? root.theme.blueWall : "#8EB3DA"
                            accent: Access.strongOutlines ? root.theme.blueDark : "transparent"
                            accentWidth: Access.strongOutlines ? 3 : 0
                            thickness: 4
                            elevation: 4
                            radius: 6
                        }
                    }
                }

                ListView {
                    id: list
                    objectName: "timelineList"
                    width: parent.width
                    height: root.rulerH + root.rowsViewH + root.gripH
                    orientation: ListView.Horizontal
                    spacing: Math.round(0 * Access.gap)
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
                        Item {
                            width: parent.width
                            height: root.rulerH
                            Rectangle { visible: tick.selected; anchors.fill: parent; anchors.bottomMargin: 2; color: root.theme.contrast ? root.theme.blueSoft : "#8CCFE1F4" }
                            Rectangle { y: parent.height - 2; width: parent.width; height: 1; color: "#7A8A7252" }
                            Rectangle { visible: tick.start; width: 1; height: 7; y: parent.height - 8; color: "#7A8A7252" }
                            Rectangle { visible: !tick.start; width: 1; height: 4; y: parent.height - 5; color: "#7A8A7252" }
                            Text {
                                visible: tick.start && (root.cw * tick.hold >= 18 || (tick.frameIndex + 1) % 5 === 0 || tick.current)
                                x: tick.current ? 10 : 4 // não fica sob o marcador
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.verticalCenterOffset: -1
                                text: tick.frameIndex + 1
                                Accessible.ignored: true
                                font.pixelSize: Math.round(12 * Access.textScale)
                                font.italic: !tick.current
                                font.bold: tick.current
                                color: tick.current ? root.theme.ink : root.theme.wire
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
                                    Rectangle { // selecionado (a peça azul marca só o quadro atual)
                                        visible: tick.selected
                                        anchors.fill: parent
                                        color: tick.current ? "#2E9DBDE0" : "#66BFD9F2"
                                    }
                                    Rectangle { // casa vazia: só o contorno a lápis
                                        visible: cell.modelData.empty === true && !cell.modelData.held && tick.start && root.cw >= 14 && cell.modelData.media === ""
                                        x: 3
                                        y: 3
                                        width: parent.width - 6
                                        height: parent.height - 7
                                        radius: 3
                                        color: tick.current ? "#66FFFFFF" : "transparent"
                                        border.width: 1
                                        border.color: "#3A7A6242"
                                    }
                                    Rectangle { // a sombra da folhinha
                                        visible: cell.showThumb
                                        x: 4; y: 4.5
                                        width: parent.width - 5; height: parent.height - 5
                                        radius: 3
                                        color: "#38402008"
                                    }
                                    Rectangle { // a espessura da folhinha
                                        visible: cell.showThumb
                                        x: 2.6; y: 3.6
                                        width: parent.width - 5; height: parent.height - 6
                                        radius: 3
                                        color: "#CDB98F"
                                    }
                                    Rectangle { // a folhinha com o desenho, colada na casa
                                        visible: cell.showThumb
                                        x: 2; y: 1.5
                                        width: parent.width - 5; height: parent.height - 6
                                        radius: 2.5
                                        color: "#FFFFFF"
                                        border.width: 1
                                        border.color: "#E3D7BD"
                                    }
                                    SharpThumbnail {
                                        visible: cell.showThumb
                                        x: 3
                                        y: 2.5
                                        width: Math.max(1, Math.floor(parent.width - 7))
                                        height: Math.max(1, Math.floor(parent.height - 8))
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
                                        height: 4
                                        radius: 2
                                        color: "#B98B55"
                                        Rectangle { y: parent.height; width: parent.width; height: 1; color: "#40402008" }
                                    }
                                }
                            }
                        }
                        }
                        // faixa dos quadros selecionados: arrastar daqui move a seleção
                        Rectangle {
                            visible: tick.selected
                            y: root.rulerH + root.rowsViewH + 4
                            width: parent.width
                            height: root.gripH - 5
                            radius: tick.start ? 3 : 0
                            color: root.theme.blue
                        }
                    }
                }

                // ---- entrada: régua (playhead)
                Item {
                    objectName: "timelineRuler"
                    width: list.width
                    height: root.rulerH
                    // para o leitor de tela e o teclado, a linha do tempo é um controle só: aumentar e diminuir trocam de quadro
                    property int value: editor.currentIndex + 1
                    property int minimumValue: 1
                    property int maximumValue: editor.frameCount
                    property int stepSize: 1
                    Accessible.role: Accessible.Slider
                    Accessible.name: qsTr("Linha do tempo") + ". " + (editor.currentIndex, editor.frameCount, editor.currentLayerId, editor.undoText, Reader.place())
                    Accessible.description: qsTr("Aumentar e diminuir trocam de quadro. F3 descreve a animação inteira.")
                    Accessible.focusable: true
                    Accessible.onIncreaseAction: editor.nextFrame()
                    Accessible.onDecreaseAction: editor.previousFrame()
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
                                list.contentX = Math.max(0, Math.min(root.maxX, startX - translation.x / Access.scale))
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
                    color: "transparent" // a peça fica no meio da área de toque
                    Rectangle { x: 3; y: grab.y + 1.5; width: 7; height: grab.height; radius: 3; color: "#C26F16" }
                    Rectangle {
                        id: grab
                        x: 2.5
                        y: (parent.height - height) / 2 - 1
                        width: 7
                        height: Math.min(26, parent.height - 6)
                        radius: 3
                        color: holdDrag.active ? "#FFC36E" : "#F29B38"
                        border.width: 1
                        border.color: "#66FFFFFF"
                    }
                    DragHandler {
                        id: holdDrag
                        target: null
                        grabPermissions: PointerHandler.TakeOverForbidden // a seleção das células por baixo não rouba o arraste
                        property int startHold: 1
                        onActiveChanged: active ? startHold = timeline.currentHold : timeline.endHoldDrag()
                        onTranslationChanged: if (active) timeline.dragHold(editor.currentIndex, Math.max(1, startHold + Math.round(translation.x / Access.scale / timeline.cellWidth)))
                    }
                }
                // ---- playhead na borda esquerda do quadro atual
                Rectangle {
                    objectName: "playhead"
                    x: (timeline.cellWidth, timeline.totalTicks, list.contentX, timeline.currentHold,
                        timeline.frameX(editor.currentIndex) - list.contentX - 1)
                    width: 2
                    height: root.rulerH + root.rowsViewH
                    visible: x > -2 && x < list.width
                    color: "#E08A24"
                    CraftSurface { // o marcador: um recorte de cartolina laranja no alto da régua
                        x: -5
                        y: 0
                        width: 12
                        height: 13
                        material: "cartolina"
                        color: "#F29B38"
                        sideColor: "#C26F16"
                        thickness: 3
                        radius: 3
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
                    CraftSurface { anchors.fill: parent; material: "cartolina"; color: root.theme.tan; floorColor: "#D9C49E"; thickness: 0; shadow: 0; recess: 2; rim: 2; radius: 5 }
                    Rectangle {
                        objectName: "timelineScrollThumb"
                        width: Math.max(28, scroll.width * list.width / Math.max(list.width, list.contentWidth))
                        height: parent.height
                        radius: 5
                        x: root.maxX > 0 ? list.contentX / root.maxX * (scroll.width - width) : 0
                        color: "#A57944"
                        border.width: 1
                        border.color: "#7E5A30"
                    }
                    TapHandler { onTapped: list.contentX = Math.max(0, Math.min(root.maxX, point.position.x / scroll.width * list.contentWidth - list.width / 2)) }
                    DragHandler {
                        target: null
                        property real startX: 0
                        onActiveChanged: startX = list.contentX
                        onTranslationChanged: if (active) list.contentX = Math.max(0, Math.min(root.maxX, startX + translation.x / Access.scale * list.contentWidth / scroll.width))
                    }
                }
                // ---- áudio (Mega Update): os clipes das faixas VISÍVEIS, alinhados com os quadros, numa linha só (cada faixa
                // com a sua cor); tocar abre a Área de Áudio
                Rectangle {
                    objectName: "timelineAudioRow"
                    visible: audioTrack.hasAudio
                    y: list.height + 13
                    width: list.width
                    height: root.audioH
                    radius: 5
                    color: "#EEF3F6"
                    border.width: 1
                    border.color: "#3A7A6242"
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
                    Accessible.role: Accessible.Button
                Accessible.name: qsTr("Abrir a Área de Áudio")
                Accessible.focusable: true
                Accessible.onPressAction: root.audioRequested()
                TapHandler { onTapped: root.audioRequested() }
                }
            }
        }
    }
}
