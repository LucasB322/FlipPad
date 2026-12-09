import QtQuick
import QtQuick.Layouts
import FlipPad 1.0

// Tela principal do editor. Só organiza os painéis e repassa ações ao controlador (`editor`);
// nenhuma regra de desenho, camadas ou reprodução vive aqui.
Rectangle {
    id: root
    readonly property Theme theme: Theme {}
    readonly property bool compact: width < 800
    readonly property bool narrow: width < 560
    readonly property bool shortHeight: height < 520 // celular deitado (paisagem): tudo mais baixo para o Stage caber
    readonly property int topButton: shortHeight ? 36 : (narrow ? 40 : 46) // barra de cima: cabe com o botão Adicionar em 360 px
    readonly property bool lowHeight: height < 680 // janela baixa: o painel de camadas vira sobreposição
    property bool layersOpen: !compact && !lowHeight
    property bool settingsOpen: false
    property bool exportOpen: false
    property bool brushLibraryOpen: false
    property bool colorPanelOpen: false
    property bool filtersOpen: false
    property bool inputOpen: false        // preferências de gestos e atalhos (fase 6)
    property bool addOpen: false          // menu Adicionar (fase 7)
    property bool audioOpen: false        // painel do áudio (fase 7)
    property bool pickerMissing: false    // o seletor de arquivos do sistema não carregou
    // teclas livres para os atalhos: não está renomeando camada, gravando um atalho novo nem digitando um texto
    readonly property bool keysFree: root.visible && !sideLayers.editing && !overlayLayers.editing && keymap.recording === "" && !textPanel.typing && !root.exportOpen
    // Mínimos de cada região (o StageController não deixa o divisor espremer nenhuma delas abaixo disso).
    readonly property int minStageHeight: shortHeight ? 140 : (compact ? 330 : 220)
    readonly property int minTimelineHeight: shortHeight ? 150 : ((compact || lowHeight) ? 220 : 250)
    signal theaterRequested() // voltar ao Teatro (V.3 redesign)

    TextureItem { // a mesa do ateliê, atrás de tudo
        anchors.fill: parent
        z: -2
        kind: "madeira"
        color: root.theme.desk
        color2: root.theme.deskDark
        strength: 0.4
    }
    onMinStageHeightChanged: stage.setMinimumHeights(minStageHeight, minTimelineHeight)
    onMinTimelineHeightChanged: stage.setMinimumHeights(minStageHeight, minTimelineHeight)
    Component.onCompleted: stage.setMinimumHeights(minStageHeight, minTimelineHeight)

    color: root.theme.desk

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 8

        // ---------------------------------------------------------------- barra superior
        RowLayout {
            objectName: "topBar"
            visible: !stage.fullscreen // modo Flipbook: o Stage ocupa a área principal
            Layout.fillWidth: true
            Layout.preferredHeight: root.shortHeight ? 40 : 52
            spacing: 8

            ArtItem { // a logo (versão da interface); na tela estreita, só o símbolo
                objectName: "editorLogo"
                source: root.narrow ? "logo-simbolo.svg" : "logo-horizontal.svg"
                Layout.preferredHeight: 46
                Layout.preferredWidth: 46 * aspectRatio
                TapHandler { onTapped: root.theaterRequested() }
            }
            Text {
                visible: !root.compact
                Layout.leftMargin: 10
                Layout.fillWidth: true
                text: editor.projectName + (editor.modified ? "  •" : "")
                elide: Text.ElideRight
                font.pixelSize: 15
                color: root.theme.inkSoft
            }
            Item { visible: root.compact; Layout.fillWidth: true }

            FlipButton {
                objectName: "addButton"
                implicitWidth: root.topButton; implicitHeight: root.topButton
                icon: "plus"
                primary: true
                label: "Adicionar"
                active: root.addOpen
                onClicked: { root.addOpen = !root.addOpen; root.settingsOpen = false; root.exportOpen = false }
            }
            FlipButton {
                objectName: "projectsButton"
                implicitWidth: root.topButton; implicitHeight: root.topButton
                icon: "theater"
                label: "Teatro (projetos)"
                onClicked: root.theaterRequested()
            }
            FlipButton { objectName: "saveButton"; implicitWidth: root.topButton; implicitHeight: root.topButton; icon: "save"; onClicked: editor.saveProjectAsync() }
            FlipButton {
                objectName: "gridButton"
                visible: !root.narrow // em telas estreitas a grade e o onion skin ficam nos Ajustes
                implicitWidth: root.topButton; implicitHeight: root.topButton
                icon: "grid"
                active: editor.gridVisible
                onClicked: editor.gridVisible = !editor.gridVisible
            }
            FlipButton {
                objectName: "onionButton"
                visible: !root.narrow
                implicitWidth: root.topButton; implicitHeight: root.topButton
                icon: "onion"
                active: editor.onionSkin
                onClicked: editor.onionSkin = !editor.onionSkin
            }
            FlipButton {
                objectName: "exportButton"
                implicitWidth: root.topButton; implicitHeight: root.topButton
                icon: "export"
                active: root.exportOpen
                onClicked: { root.exportOpen = !root.exportOpen; root.settingsOpen = false }
            }
            FlipButton {
                objectName: "settingsButton"
                implicitWidth: root.topButton; implicitHeight: root.topButton
                icon: "settings"
                active: root.settingsOpen
                onClicked: { root.settingsOpen = !root.settingsOpen; root.exportOpen = false }
            }
            FlipButton {
                objectName: "layersButton"
                implicitWidth: root.topButton; implicitHeight: root.topButton
                icon: "layers"
                active: root.layersOpen
                onClicked: root.layersOpen = !root.layersOpen
            }
        }

        // ---------------------------------------------------------------- área de trabalho
        // Stage em cima, divisor arrastável no meio, timeline embaixo. As alturas vêm do StageController (que respeita os
        // mínimos e guarda a posição escolhida); na tela cheia o Stage ocupa tudo e a timeline some.
        Item {
            id: workArea
            objectName: "workArea"
            Layout.fillWidth: true
            Layout.fillHeight: true
            onHeightChanged: stage.setAvailableHeight(height)
            Component.onCompleted: stage.setAvailableHeight(height)

            GridLayout {
                id: stageRegion
                objectName: "stageRegion"
                x: 0
                y: 0
                width: parent.width
                height: stage.stageHeight
                columns: root.compact ? 1 : 4
                rowSpacing: 8
                columnSpacing: 10

                ToolPanel {
                    objectName: "toolPanel"
                    visible: !stage.fullscreen
                    horizontal: root.compact
                    filtersOpen: root.filtersOpen
                    onFiltersRequested: {
                        if (root.filtersOpen)
                            selection.cancelFilter() // fechar o painel descarta a pré-visualização
                        root.filtersOpen = !root.filtersOpen
                        root.settingsOpen = false
                        root.exportOpen = false
                    }
                    Layout.row: root.compact ? 1 : 0
                    Layout.column: root.compact ? 0 : (shell.leftHanded ? 3 : 0) // mão esquerda: ferramentas à direita
                    Layout.fillWidth: root.compact
                    Layout.fillHeight: !root.compact
                    Layout.preferredWidth: root.compact ? -1 : 104
                    Layout.preferredHeight: root.compact ? 64 : -1
                }
                BrushPanel {
                    objectName: "brushPanel"
                    visible: !stage.fullscreen
                    horizontal: root.compact
                    libraryOpen: root.brushLibraryOpen
                    colorOpen: root.colorPanelOpen
                    onLibraryRequested: { root.brushLibraryOpen = !root.brushLibraryOpen; root.colorPanelOpen = false }
                    onColorRequested: { root.colorPanelOpen = !root.colorPanelOpen; root.brushLibraryOpen = false }
                    Layout.row: root.compact ? 2 : 0
                    Layout.column: root.compact ? 0 : (shell.leftHanded ? 2 : 1)
                    Layout.fillWidth: root.compact
                    Layout.fillHeight: !root.compact
                    Layout.preferredWidth: root.compact ? -1 : 190
                    Layout.preferredHeight: root.compact ? 72 : -1
                }
                CanvasView {
                    objectName: "stageView"
                    Layout.row: 0
                    Layout.column: root.compact ? 0 : (shell.leftHanded ? 1 : 2)
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 100
                }
                LayerPanel {
                    id: sideLayers
                    objectName: "sideLayers"
                    visible: root.layersOpen && !root.compact && !root.lowHeight && !stage.fullscreen
                    Layout.row: 0
                    Layout.column: shell.leftHanded ? 0 : 3
                    Layout.fillHeight: true
                    Layout.preferredWidth: shell.layersPanelWidth
                    Item { // alça para alargar/estreitar o painel (computador): arrastar a borda voltada para o Stage
                        objectName: "layersResizeHandle"
                        property real startWidth: 0
                        x: shell.leftHanded ? parent.width - width / 2 : -width / 2
                        width: 14
                        height: parent.height
                        z: 5
                        Rectangle { anchors.centerIn: parent; width: 4; height: 36; radius: 2; color: root.theme.pencil; opacity: resize.active || resizeHover.hovered ? 0.9 : 0.35 }
                        HoverHandler { id: resizeHover; cursorShape: Qt.SizeHorCursor }
                        DragHandler {
                            id: resize
                            target: null
                            xAxis.enabled: true
                            yAxis.enabled: false
                            onActiveChanged: if (active) parent.startWidth = shell.layersPanelWidth
                            onTranslationChanged: if (active) shell.layersPanelWidth = parent.startWidth + (shell.leftHanded ? translation.x : -translation.x)
                        }
                    }
                }
            }

            StageDivider {
                objectName: "stageDivider"
                visible: !stage.fullscreen
                x: 0
                y: stage.stageHeight
                width: parent.width
                height: stage.dividerThickness
            }

            ColumnLayout {
                objectName: "timelineRegion"
                visible: !stage.fullscreen
                x: 0
                y: stage.stageHeight + stage.dividerThickness
                width: parent.width
                height: stage.timelineHeight
                spacing: 6
                PlaybackControls { objectName: "playback"; narrow: root.width < 540; buttonHeight: root.shortHeight ? 40 : 52; Layout.fillWidth: true }
                TimelinePanel {
                    objectName: "timelinePanel"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    onAudioRequested: root.audioOpen = true
                }
            }
        }
    }

    // Em telas estreitas o painel de camadas aparece sobre o canvas, quando ligado.
    LayerPanel {
        id: overlayLayers
        visible: root.layersOpen && (root.compact || root.lowHeight) && !stage.fullscreen
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: 70
        anchors.rightMargin: 10
        width: Math.min(250, root.width - 40)
        height: Math.min(470, root.height - 190)
    }


    // ---------------------------------------------------------------- pincéis e cores
    BrushLibraryPanel {
        objectName: "brushLibraryPanel"
        visible: root.brushLibraryOpen
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: 66
        anchors.leftMargin: root.compact ? 10 : 290
        width: Math.min(380, root.width - 20)
        height: Math.min(560, root.height - 80)
        z: 10
        onCloseRequested: root.brushLibraryOpen = false
    }
    ColorPanel {
        objectName: "colorPanel"
        visible: root.colorPanelOpen
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: 66
        anchors.leftMargin: root.compact ? 10 : 290
        width: Math.min(300, root.width - 20)
        height: Math.min(600, root.height - 80)
        z: 10
        onCloseRequested: root.colorPanelOpen = false
    }

    // ---------------------------------------------------------------- ajustes e exportação
    SettingsPanel {
        objectName: "settingsPanel"
        visible: root.settingsOpen
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 66
        anchors.rightMargin: 10
        width: Math.min(340, root.width - 20)
        z: 10
        onCloseRequested: root.settingsOpen = false
        onInputRequested: (tab) => { inputPanel.tab = tab; root.inputOpen = true; root.settingsOpen = false }
    }
    InputPanel {
        id: inputPanel
        objectName: "inputPanel"
        visible: root.inputOpen
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 66
        anchors.rightMargin: 10
        width: Math.min(380, root.width - 20)
        height: Math.min(640, root.height - 80)
        z: 10
        onCloseRequested: root.inputOpen = false
    }
    FilterPanel {
        objectName: "filterPanel"
        visible: root.filtersOpen
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 66
        anchors.rightMargin: 10
        width: Math.min(320, root.width - 20)
        height: Math.min(640, root.height - 80)
        z: 10
        onCloseRequested: { selection.cancelFilter(); root.filtersOpen = false }
    }
    MouseArea { // fundo da janela de exportação: segura os toques (o editor fica por trás)
        anchors.fill: parent
        visible: root.exportOpen
        z: 19
        Rectangle { anchors.fill: parent; color: "#55000000" }
    }
    ExportPanel {
        id: exportPanel
        objectName: "exportPanel"
        visible: root.exportOpen
        // computador/tablet: janela centralizada; celular: quase a tela inteira
        anchors.centerIn: parent
        width: root.narrow ? root.width - 12 : Math.min(1120, root.width - 24)
        height: root.narrow ? root.height - 12 : Math.min(780, root.height - 24)
        z: 20
        onCloseRequested: root.exportOpen = false
    }

    // ---------------------------------------------------------------- adicionar: menu, seletor, importação, texto, áudio (V.3 fase 7)
    AddMenu {
        objectName: "addMenu"
        visible: root.addOpen
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 66
        anchors.rightMargin: 10
        width: Math.min(320, root.width - 20)
        height: implicitHeight
        z: 12
        onCloseRequested: root.addOpen = false
        onChosen: (id) => {
            root.addOpen = false
            if (id === "text") {
                stage.selectTool("text")
            } else if (id === "audio") {
                root.audioOpen = true
            } else {
                picker.active = true
                root.pickerMissing = picker.item === null
                if (picker.item) { picker.item.kind = id; picker.item.open() }
            }
        }
    }
    Loader { // seletor de arquivos do sistema (QtQuick.Dialogs): se faltar o módulo, o resto continua
        id: picker
        objectName: "filePicker"
        active: false
        source: "ImportDialog.qml"
    }
    ImportPanel {
        objectName: "importPanel"
        visible: importer.mode !== ""
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 66
        width: Math.min(400, root.width - 20)
        height: Math.min(implicitHeight, root.height - 80)
        z: 14
    }
    TextPanel {
        id: textPanel
        objectName: "textPanel"
        visible: textTool.editing
        // celular: embaixo, deixando o Stage (em cima) à vista enquanto se digita
        // posição por y (sem trocar âncoras: com topo e base ancorados ao mesmo tempo o Qt fixaria a altura)
        y: root.narrow ? root.height - height - 10 : 66
        anchors.right: parent.right
        anchors.rightMargin: 10
        width: Math.min(330, root.width - 20)
        height: root.narrow ? Math.min(430, root.height * 0.52) : Math.min(660, root.height - 80)
        z: 11
        onFontImportRequested: {
            picker.active = true
            root.pickerMissing = picker.item === null
            if (picker.item) { picker.item.kind = "font"; picker.item.open() }
        }
    }
    AudioPanel {
        objectName: "audioPanel"
        visible: root.audioOpen
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 66
        anchors.rightMargin: 10
        width: Math.min(340, root.width - 20)
        height: Math.min(implicitHeight, root.height - 80)
        z: 11
        onCloseRequested: root.audioOpen = false
        onImportRequested: {
            picker.active = true
            root.pickerMissing = picker.item === null
            if (picker.item) { picker.item.kind = "audio"; picker.item.open() }
        }
    }
    DropArea { // computador: arrastar um arquivo para a janela importa (imagem, GIF, áudio ou fonte)
        objectName: "importDropArea"
        anchors.fill: parent
        z: -1
        onDropped: (drop) => { if (drop.hasUrls) importer.openFile(drop.urls[0].toString(), "file") }
    }
    Rectangle { // mensagens da importação, do texto e do áudio (toque para fechar)
        objectName: "importStatusBanner"
        readonly property string message: root.pickerMissing ? "O seletor de arquivos não está disponível nesta instalação: arraste o arquivo para a janela."
                                          : importer.status !== "" ? importer.status : textTool.status !== "" ? textTool.status : audioTrack.status
        visible: message !== ""
        z: 890
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: editor.notice !== "" ? 90 : 18
        width: Math.min(parent.width - 32, 560)
        height: statusText.implicitHeight + 24
        radius: 14
        color: "#EAF2FB"
        border.width: 1
        border.color: root.theme.blue
        Text {
            id: statusText
            anchors.fill: parent
            anchors.margins: 12
            text: parent.message + "  (toque para fechar)"
            wrapMode: Text.Wrap
            font.pixelSize: 13
            color: root.theme.ink
        }
        MouseArea { anchors.fill: parent; onClicked: { root.pickerMissing = false; importer.clearStatus(); textTool.clearStatus(); audioTrack.clearStatus() } }
    }


    // aviso informativo (ex.: o arquivo estava danificado e foi aberta a cópia de segurança)
    Rectangle {
        objectName: "noticeBanner"
        visible: editor.notice !== ""
        z: 900
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 18
        width: Math.min(parent.width - 32, 560)
        height: noticeText.implicitHeight + 28
        radius: 14
        color: "#FFF3CD"
        border.width: 1
        border.color: "#E6C24A"
        Text {
            id: noticeText
            anchors.fill: parent
            anchors.margins: 14
            text: editor.notice + "  (toque para fechar)"
            wrapMode: Text.Wrap
            font.pixelSize: 13
            color: root.theme.ink
        }
        MouseArea { anchors.fill: parent; onClicked: editor.clearNotice() }
    }

    // "Salvando…" / "Abrindo…": cobre a tela e engole toques e cliques enquanto a edição está bloqueada
    Rectangle {
        id: busyOverlay
        objectName: "busyOverlay"
        visible: editor.busy
        anchors.fill: parent
        z: 1000
        color: Qt.rgba(0.97, 0.95, 0.89, 0.72)
        MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: function(wheel) { wheel.accepted = true } }
        Rectangle {
            anchors.centerIn: parent
            width: 230
            height: 104
            radius: 20
            color: "white"
            border.width: 1
            border.color: root.theme.panelEdge
            Column {
                anchors.centerIn: parent
                spacing: 12
                Item {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 34
                    height: 34
                    Rectangle {
                        anchors.fill: parent
                        radius: 17
                        color: "transparent"
                        border.width: 4
                        border.color: root.theme.panelEdge
                        Rectangle { width: 10; height: 10; radius: 5; x: 12; y: -3; color: root.theme.ink }
                        RotationAnimator on rotation { from: 0; to: 360; duration: 900; loops: Animation.Infinite; running: busyOverlay.visible }
                    }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: editor.busyText
                    font.pixelSize: 16
                    font.bold: true
                    color: root.theme.ink
                }
            }
        }
    }

    // ---------------------------------------------------------------- atalhos de teclado
    // --- configuráveis (Preferências > Atalhos; V.3 fase 6) --------------------------------------------------------
    Shortcut { objectName: "scPlayPause"; sequences: keymap.allSequences.playPause; enabled: root.keysFree; onActivated: editor.togglePlayback() }
    Shortcut { sequences: keymap.allSequences.playFromStart; enabled: root.keysFree; onActivated: timeline.playFromStart() }
    Shortcut { sequences: keymap.allSequences.newFrame; enabled: root.keysFree; onActivated: timeline.addFrame() }
    Shortcut { sequences: keymap.allSequences.nextFrame; enabled: root.keysFree && !selection.transforming; onActivated: editor.nextFrame() }
    Shortcut { sequences: keymap.allSequences.previousFrame; enabled: root.keysFree && !selection.transforming; onActivated: editor.previousFrame() }
    Shortcut { sequences: keymap.allSequences.undo; enabled: root.keysFree; onActivated: editor.undo() }
    Shortcut { sequences: keymap.allSequences.redo; enabled: root.keysFree; onActivated: editor.redo() }
    Shortcut { sequences: keymap.allSequences.brush; enabled: root.keysFree; onActivated: stage.selectTool("pencil") }
    Shortcut { sequences: keymap.allSequences.eraser; enabled: root.keysFree; onActivated: stage.selectTool("eraser") }
    Shortcut { sequences: keymap.allSequences.select; enabled: root.keysFree; onActivated: stage.selectTool("select") }
    Shortcut { sequences: keymap.allSequences.transform; enabled: root.keysFree; onActivated: selection.beginTransform() }
    Shortcut { sequences: keymap.allSequences.zoomIn; enabled: root.keysFree; onActivated: stage.viewport.zoomIn() }
    Shortcut { sequences: keymap.allSequences.zoomOut; enabled: root.keysFree; onActivated: stage.viewport.zoomOut() }
    Shortcut { sequences: keymap.allSequences.fit; enabled: root.keysFree; onActivated: stage.viewport.fit() }
    Shortcut { sequences: keymap.allSequences.rotateReset; enabled: root.keysFree; onActivated: stage.viewport.resetRotation() }
    Shortcut { sequences: keymap.allSequences.fullscreen; enabled: root.keysFree; onActivated: stage.toggleFullscreen() }
    Shortcut {
        sequences: keymap.allSequences.theater // "Theater" = a galeria de projetos
        enabled: root.keysFree
        onActivated: { selection.cancelTransform(); stage.setFullscreen(false); root.theaterRequested() }
    }
    // --- fixos ------------------------------------------------------------------------------------------------------
    Shortcut { sequences: [StandardKey.Save]; enabled: root.visible && keymap.recording === ""; onActivated: editor.saveProjectAsync() }
    Shortcut { sequences: [StandardKey.Copy]; enabled: root.keysFree; onActivated: timeline.copySelection() }
    Shortcut { sequences: [StandardKey.Cut]; enabled: root.keysFree; onActivated: timeline.cutSelection() }
    Shortcut { sequences: [StandardKey.Paste]; enabled: root.keysFree; onActivated: timeline.paste() }
    Shortcut { sequences: [StandardKey.SelectAll]; enabled: root.keysFree; onActivated: timeline.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: root.keysFree; onActivated: timeline.duplicateSelection() }
    Shortcut { sequences: ["Delete", "Backspace"]; enabled: root.keysFree; onActivated: timeline.deleteSelection() }
    Shortcut { sequence: "Shift+Left"; enabled: root.keysFree && !selection.transforming; onActivated: timeline.extendSelection(-1) }
    Shortcut { sequence: "Shift+Right"; enabled: root.keysFree && !selection.transforming; onActivated: timeline.extendSelection(1) }
    Shortcut { sequence: "Alt+Left"; enabled: root.keysFree; onActivated: timeline.moveSelectionBy(-1) }
    Shortcut { sequence: "Alt+Right"; enabled: root.keysFree; onActivated: timeline.moveSelectionBy(1) }
    Shortcut { sequence: "Shift+H"; enabled: root.keysFree; onActivated: timeline.mirrorSelection(true) }
    Shortcut { sequence: "Shift+V"; enabled: root.keysFree; onActivated: timeline.mirrorSelection(false) }
    Shortcut { sequences: ["+", "="]; enabled: root.keysFree && !selection.transforming; onActivated: timeline.changeSelectionHold(1) }
    Shortcut { sequence: "-"; enabled: root.keysFree && !selection.transforming; onActivated: timeline.changeSelectionHold(-1) }
    Shortcut { sequence: "Home"; enabled: root.keysFree; onActivated: timeline.clickFrame(0) }
    Shortcut { sequence: "End"; enabled: root.keysFree; onActivated: timeline.clickFrame(editor.frameCount - 1) }
    Shortcut { sequence: "S"; enabled: root.keysFree; onActivated: stage.selectTool("smudge") }
    Shortcut { sequence: "I"; enabled: root.keysFree; onActivated: brushes.startEyedropper() }
    Shortcut { sequence: "["; enabled: root.keysFree; onActivated: brushes.sizeControl.step(-1) }
    Shortcut { sequence: "]"; enabled: root.keysFree; onActivated: brushes.sizeControl.step(1) }
    Shortcut { sequence: "V"; enabled: root.keysFree; onActivated: stage.selectTool("move") }
    Shortcut { sequence: "H"; enabled: root.keysFree; onActivated: stage.selectTool("hand") }
    Shortcut { sequence: "T"; enabled: root.keysFree; onActivated: stage.selectTool("text") }
    Shortcut { sequence: "Escape"; enabled: textTool.editing && keymap.recording === ""; onActivated: textTool.cancel() }
    Shortcut { sequence: "Escape"; enabled: importer.mode !== "" && !textTool.editing && keymap.recording === ""; onActivated: importer.cancel() }
    Shortcut { sequence: "Escape"; enabled: stage.fullscreen && !selection.transforming && !selection.filtering && keymap.recording === ""; onActivated: stage.setFullscreen(false) }
    // Android: o botão "voltar" sai do modo Flipbook, cancela a transformação/filtro ou fecha um painel
    Shortcut {
        sequence: "Back"
        enabled: root.visible
        onActivated: textTool.editing ? textTool.cancel()
                   : importer.mode !== "" ? importer.cancel()
                   : selection.transforming ? selection.cancelTransform()
                   : selection.filtering ? selection.cancelFilter()
                   : stage.fullscreen ? stage.setFullscreen(false)
                   : root.inputOpen ? root.inputOpen = false
                   : root.theaterRequested()
    }
    // --- seleção, transformação e filtros (V.3 fase 5) -------------------------------------------------------------
    Shortcut { sequence: "Ctrl+Shift+A"; enabled: root.keysFree; onActivated: selection.selectAll() }
    Shortcut { sequence: "Ctrl+Shift+D"; enabled: root.keysFree; onActivated: selection.clear() }
    Shortcut { sequence: "Ctrl+Shift+I"; enabled: root.keysFree; onActivated: selection.invert() }
    Shortcut { sequences: ["Return", "Enter"]; enabled: selection.transforming && keymap.recording === ""; onActivated: selection.confirmTransform() }
    Shortcut { sequence: "Escape"; enabled: selection.transforming && keymap.recording === ""; onActivated: selection.cancelTransform() }
    Shortcut { sequence: "Escape"; enabled: selection.filtering && !selection.transforming && keymap.recording === ""; onActivated: selection.cancelFilter() }
    // ajuste fino: setas = 1 px, Shift = 10 px; vírgula/ponto = girar 1°; + / - = escala 1%
    Shortcut { sequence: "Left"; enabled: selection.transforming; onActivated: selection.nudge(-1, 0) }
    Shortcut { sequence: "Right"; enabled: selection.transforming; onActivated: selection.nudge(1, 0) }
    Shortcut { sequence: "Up"; enabled: selection.transforming; onActivated: selection.nudge(0, -1) }
    Shortcut { sequence: "Down"; enabled: selection.transforming; onActivated: selection.nudge(0, 1) }
    Shortcut { sequence: "Shift+Left"; enabled: selection.transforming; onActivated: selection.nudge(-10, 0) }
    Shortcut { sequence: "Shift+Right"; enabled: selection.transforming; onActivated: selection.nudge(10, 0) }
    Shortcut { sequence: "Shift+Up"; enabled: selection.transforming; onActivated: selection.nudge(0, -10) }
    Shortcut { sequence: "Shift+Down"; enabled: selection.transforming; onActivated: selection.nudge(0, 10) }
    Shortcut { sequence: ","; enabled: selection.transforming; onActivated: selection.rotateBy(-1) }
    Shortcut { sequence: "."; enabled: selection.transforming; onActivated: selection.rotateBy(1) }
    Shortcut { sequences: ["+", "="]; enabled: selection.transforming; onActivated: selection.scaleBy(1.01) }
    Shortcut { sequence: "-"; enabled: selection.transforming; onActivated: selection.scaleBy(1 / 1.01) }
}
