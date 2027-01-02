import QtQuick
import QtQuick.Layouts
import FlipPad 1.0

// Tela principal do editor. Só organiza os painéis e repassa ações ao controlador (`editor`);
// nenhuma regra de desenho, camadas ou reprodução vive aqui.
//
// Ateliê de papel 3D (dez/2026): os painéis flutuantes são JANELAS DE PAPEL (PaperWindow) — pegas pela aba, movidas,
// redimensionadas pelo canto dobrado, recolhidas em abas e trazidas para a frente com um toque. O MODO do ateliê
// (Completo, Desenho, Animação, Tela limpa) decide o que fica à mão sem perder nada; a timeline recolhe na aba do
// divisor e volta na mesma altura. A organização fica no `workspace` (WorkspaceLayout).
Rectangle {
    id: root
    readonly property Theme theme: Theme {}
    readonly property bool compact: width < 800
    readonly property bool narrow: width < 560
    readonly property bool shortHeight: height < 520 // celular deitado (paisagem): tudo mais baixo para o Stage caber
    readonly property int topButton: (shortHeight || narrow) ? 36 : 46 // barra de cima: cabe com Adicionar e o Ateliê em 360 px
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
    property bool modeMenuOpen: false     // o menu do ateliê: modos e organização (dez/2026)
    property bool modeMenuMade: false     // o menu só é montado na primeira vez que abre (abertura do app mais leve)
    readonly property bool animated: !gestures.reduceMotion
    // o modo do ateliê decide o que fica à mão (nada se perde: só abre e fecha). Desenho: camadas fecham, a timeline
    // recolhe (WorkspaceLayout) e o Stage cresce; Completo volta tudo.
    readonly property string workMode: workspace.mode
    property bool ready: false // só as trocas de modo de verdade mexem nos painéis (não o valor inicial)
    onWorkModeChanged: {
        if (!root.ready)
            return
        if (root.workMode === "desenho")
            root.layersOpen = false
        else if (root.workMode === "completo") // volta a seguir o tamanho da tela, como na abertura
            root.layersOpen = Qt.binding(() => !root.compact && !root.lowHeight)
        root.timelineMoving = root.animated
        timelineMove.restart()
    }
    // a timeline abrindo ou recolhendo (ou trocando de modo): só então as alturas animam (arrastar segue o dedo)
    property bool timelineMoving: false
    readonly property bool timelineCollapsed: stage.timelineCollapsed
    onTimelineCollapsedChanged: { root.timelineMoving = root.animated; timelineMove.restart() }
    Timer { id: timelineMove; interval: 320; onTriggered: root.timelineMoving = false }
    // teclas livres para os atalhos: não está renomeando camada, gravando um atalho novo nem digitando um texto
    readonly property bool keysFree: root.visible && !sideLayers.editing && !overlayLayers.editing && keymap.recording === "" && !textPanel.typing && !root.exportOpen
    // Mínimos de cada região (o StageController não deixa o divisor espremer nenhuma delas abaixo disso).
    readonly property int minStageHeight: shortHeight ? 140 : (compact ? 330 : 220)
    // + a espiral do caderno; no celular em pé, o bastante para ver mais de uma camada (as referências mostram quatro)
    readonly property int minTimelineHeight: shortHeight ? 165 : (narrow ? 262 : ((compact || lowHeight) ? 240 : 270))
    signal theaterRequested() // voltar ao Teatro (V.3 redesign)

    TextureItem { // a mesa do ateliê, atrás de tudo: papelão kraft com fibras (as imagens de referência, dez/2026)
        anchors.fill: parent
        z: -2
        kind: "papel"
        color: root.theme.desk
        color2: root.theme.desk
        strength: 1.0
    }
    onMinStageHeightChanged: stage.setMinimumHeights(minStageHeight, minTimelineHeight)
    onMinTimelineHeightChanged: stage.setMinimumHeights(minStageHeight, minTimelineHeight)
    Component.onCompleted: {
        stage.setMinimumHeights(minStageHeight, minTimelineHeight)
        if (root.workMode === "desenho") // reaberto no modo Desenho: as camadas começam fechadas, como ficaram
            root.layersOpen = false
        root.ready = true
    }

    color: root.theme.desk

    ColumnLayout {
        id: mainColumn
        anchors.fill: parent
        anchors.margins: 10
        spacing: 8

        // ---------------------------------------------------------------- barra superior
        RowLayout {
            objectName: "topBar"
            visible: !stage.fullscreen // modo Flipbook: o Stage ocupa a área principal
            Layout.fillWidth: true
            Layout.preferredHeight: root.shortHeight ? 40 : 52
            spacing: root.narrow ? 4 : 8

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
                font.weight: Font.Medium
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
                iconColor: root.theme.iconFolder
                label: "Teatro (projetos)"
                onClicked: root.theaterRequested()
            }
            FlipButton { objectName: "saveButton"; implicitWidth: root.topButton; implicitHeight: root.topButton; icon: "save"; iconColor: root.theme.iconSave; label: "Salvar"; onClicked: editor.saveProjectAsync() }

            FlipButton {
                objectName: "gridButton"
                visible: !root.narrow // em telas estreitas a grade e o onion skin ficam nos Ajustes
                implicitWidth: root.topButton; implicitHeight: root.topButton
                icon: "grid"
                iconColor: root.theme.iconGreen
                label: "Grade"
                active: editor.gridVisible
                onClicked: editor.gridVisible = !editor.gridVisible
            }
            FlipButton {
                objectName: "onionButton"
                visible: !root.narrow
                implicitWidth: root.topButton; implicitHeight: root.topButton
                icon: "onion"
                iconColor: root.theme.iconRed
                label: "Onion skin (quadros vizinhos)"
                active: editor.onionSkin
                onClicked: editor.onionSkin = !editor.onionSkin
            }
            FlipButton {
                objectName: "exportButton"
                implicitWidth: root.topButton; implicitHeight: root.topButton
                icon: "export"
                iconColor: root.theme.iconGreen
                label: "Exportar"
                active: root.exportOpen
                onClicked: { root.exportOpen = !root.exportOpen; root.settingsOpen = false }
            }
            FlipButton { // o ATELIÊ: modos de trabalho e a organização das janelas (dez/2026)
                objectName: "modeButton"
                implicitWidth: root.topButton; implicitHeight: root.topButton
                icon: root.workMode === "desenho" ? "modeDraw" : root.workMode === "animacao" ? "modeAnim" : "modeFull"
                label: "Ateliê: modo " + workspace.modeLabel(root.workMode)
                active: root.modeMenuOpen
                onClicked: { root.modeMenuMade = true; root.modeMenuOpen = !root.modeMenuOpen; root.addOpen = false }
            }
            FlipButton {
                objectName: "settingsButton"
                implicitWidth: root.topButton; implicitHeight: root.topButton
                icon: "settings"
                iconColor: root.theme.iconGear
                label: "Ajustes"
                active: root.settingsOpen
                onClicked: { root.settingsOpen = !root.settingsOpen; root.exportOpen = false }
            }
            FlipButton {
                objectName: "layersButton"
                implicitWidth: root.topButton; implicitHeight: root.topButton
                icon: "layers"
                label: "Camadas"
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
                Behavior on height { enabled: root.timelineMoving; NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
                columns: root.compact ? 1 : 4
                rowSpacing: 8
                columnSpacing: 10

                ToolPanel {
                    id: toolPanel
                    objectName: "toolPanel"
                    // solta numa janela de papel (Ateliê > Ferramentas em janela): sai da grade e o Stage fica mais largo
                    parent: workspace.toolsFloating ? root : stageRegion
                    visible: !stage.fullscreen
                    horizontal: root.compact && !workspace.toolsFloating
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
                    Layout.preferredHeight: root.compact ? (root.narrow ? 58 : 64) : -1
                    rowSize: root.narrow ? 44 : 48
                }
                BrushPanel {
                    id: brushPanel
                    objectName: "brushPanel"
                    parent: workspace.brushFloating ? root : stageRegion
                    visible: !stage.fullscreen
                    horizontal: root.compact && !workspace.brushFloating
                    libraryOpen: root.brushLibraryOpen
                    colorOpen: root.colorPanelOpen
                    onLibraryRequested: { root.brushLibraryOpen = !root.brushLibraryOpen; root.colorPanelOpen = false }
                    onColorRequested: { root.colorPanelOpen = !root.colorPanelOpen; root.brushLibraryOpen = false }
                    Layout.row: root.compact ? 2 : 0
                    Layout.column: root.compact ? 0 : (shell.leftHanded ? 2 : 1)
                    Layout.fillWidth: root.compact
                    Layout.fillHeight: !root.compact
                    Layout.preferredWidth: root.compact ? -1 : 190
                    Layout.preferredHeight: root.compact ? (root.narrow ? 64 : 72) : -1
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
                id: stageDivider
                objectName: "stageDivider"
                visible: !stage.fullscreen
                x: 0
                y: stage.stageHeight
                Behavior on y { enabled: root.timelineMoving; NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
                z: 2
                width: parent.width
                height: stage.dividerThickness
            }

            PaperNotebook { // a timeline é um caderno de espiral (as imagens de referência, dez/2026)
                id: notebook
                objectName: "timelineNotebook"
                visible: timelineRegion.visible
                readonly property real lead: root.compact ? playback.height + timelineRegion.spacing : 0 // celular: os controles ficam fora
                x: 0
                y: timelineRegion.y + lead
                width: parent.width
                height: Math.max(0, timelineRegion.height - lead)
                color: root.theme.page
                metal: root.compact ? "cobre" : "aco"
                ringPitch: root.compact ? 21 : 25
                ringRise: root.compact ? 12 : 14
                pages: 2
                radius: 14
            }
            ColumnLayout { // a gaveta da timeline: recolhida, some (fica a aba no divisor) e volta na mesma altura
                id: timelineRegion
                objectName: "timelineRegion"
                visible: !stage.fullscreen && height > 1
                clip: root.timelineMoving
                x: 0
                y: stage.stageHeight + stage.dividerThickness
                Behavior on y { enabled: root.timelineMoving; NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
                width: parent.width
                height: stage.timelineHeight
                Behavior on height { enabled: root.timelineMoving; NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
                spacing: 6
                PlaybackControls {
                    id: playback
                    objectName: "playback"
                    narrow: root.width < 540
                    buttonHeight: root.shortHeight ? 40 : (root.narrow ? 44 : (root.compact ? 48 : 46))
                    Layout.fillWidth: true
                    // no computador os controles ficam DENTRO do caderno, abaixo da espiral
                    Layout.topMargin: root.compact ? 0 : notebook.contentTop - 4
                    Layout.leftMargin: root.compact ? 0 : 12
                    Layout.rightMargin: root.compact ? 0 : 12
                }
                TimelinePanel {
                    objectName: "timelinePanel"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.topMargin: root.compact ? notebook.contentTop - 6 : -4
                    Layout.leftMargin: 4
                    Layout.rightMargin: 4
                    Layout.bottomMargin: notebook.contentBottom
                    onAudioRequested: root.audioOpen = true
                }
            }
        }
    }

    // ---------------------------------------------------------------- a mesa das janelas de papel (dez/2026)
    // Abaixo da barra de cima (na tela limpa, a tela toda); as janelas ficam sempre aqui dentro, com a aba em cima.
    Item {
        id: windowArea
        objectName: "windowArea"
        x: 10
        y: stage.fullscreen ? 10 : mainColumn.y + (root.shortHeight ? 40 : 52) + 4
        width: root.width - 20
        height: Math.max(0, root.height - y - 12)
        readonly property real tabSpace: 32 // a aba da janela fica neste espaço, acima do painel
        readonly property real freeH: Math.max(0, height - tabSpace)
    }

    // Em telas estreitas o painel de camadas aparece sobre o canvas, quando ligado (uma janela de papel).
    LayerPanel {
        id: overlayLayers
        objectName: "overlayLayers"
    }


    // ---------------------------------------------------------------- pincéis e cores
    BrushLibraryPanel {
        id: brushLibraryPanel
        objectName: "brushLibraryPanel"
        onCloseRequested: root.brushLibraryOpen = false
        // escolher um pincel devolve ao desenho: a biblioteca dobra (fixada na aba, continua aberta)
        onPicked: if (!workspace.isPinned("pinceis")) brushPickClose.restart()
        onTipImportRequested: { // Mega Update: PNG como ponta de pincel (o seletor de arquivos do sistema)
            picker.active = true
            root.pickerMissing = picker.item === null
            if (picker.item) { picker.item.kind = "brushTip"; picker.item.open() }
        }
    }
    ColorPanel {
        id: colorPanel
        objectName: "colorPanel"
        onCloseRequested: root.colorPanelOpen = false
    }

    // ---------------------------------------------------------------- ajustes e exportação
    SettingsPanel {
        id: settingsPanel
        objectName: "settingsPanel"
        onCloseRequested: root.settingsOpen = false
        onInputRequested: (tab) => { inputPanel.tab = tab; root.inputOpen = true; root.settingsOpen = false }
    }
    InputPanel {
        id: inputPanel
        objectName: "inputPanel"
        onCloseRequested: root.inputOpen = false
    }
    FilterPanel {
        id: filterPanel
        objectName: "filterPanel"
        onCloseRequested: { selection.cancelFilter(); root.filtersOpen = false }
    }
    MouseArea { // fundo da janela de exportação: segura os toques (o editor fica por trás); escurece suavemente
        anchors.fill: parent
        visible: opacity > 0.01
        opacity: root.exportOpen ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: root.theme.normal } }
        z: 19
        Rectangle { anchors.fill: parent; color: "#55201A10" }
    }
    ExportPanel {
        id: exportPanel
        objectName: "exportPanel"
        // computador/tablet: janela centralizada; celular: quase a tela inteira
        anchors.centerIn: parent
        width: root.narrow ? root.width - 12 : Math.min(1120, root.width - 24)
        height: root.narrow ? root.height - 12 : Math.min(780, root.height - 24)
        z: 20
        onCloseRequested: root.exportOpen = false
    }

    // ---------------------------------------------------------------- adicionar: menu, seletor, importação, texto, áudio (V.3 fase 7)
    AddMenu {
        id: addMenu
        objectName: "addMenu"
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
        id: importPanel
        objectName: "importPanel"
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
    MediaLayerPanel { // Mega Update: a camada de imagem/vídeo atual
        id: mediaPanel
        onTransformRequested: selection.beginTransform()
    }
    AudioArea { // Mega Update: a Área de Áudio ocupa o editor enquanto aberta
        id: audioArea
        anchors.fill: parent
        z: 40
        onVisibleChanged: if (visible) forceActiveFocus()
        onCloseRequested: root.audioOpen = false
        onImportRequested: {
            picker.active = true
            root.pickerMissing = picker.item === null
            if (picker.item) { picker.item.kind = "audio"; picker.item.open() }
        }
        onLibraryImportRequested: {
            picker.active = true
            root.pickerMissing = picker.item === null
            if (picker.item) { picker.item.kind = "library"; picker.item.open() }
        }
    }
    // ---------------------------------------------------------------- o ateliê: modos, abas recolhidas, disco da tela limpa
    Loader { // o menu do ateliê, montado na primeira vez que abre
        id: modeMenuLoader
        z: 13
        active: root.modeMenuMade || root.modeMenuOpen
        sourceComponent: Component {
            ModeMenu {
                objectName: "modeMenu"
                x: Math.min(root.width - width - 10, 10 + (root.narrow ? 40 : 60))
                y: windowArea.y
                width: Math.min(360, root.width - 20)
                height: Math.min(implicitHeight, root.height - y - 12)
                onCloseRequested: root.modeMenuOpen = false
            }
        }
    }
    PaperTray { // janelas recolhidas: abas de papel presas na borda do divisor (na tela limpa, acima da barra do flipbook)
        id: tray
        objectName: "windowTray"
        readonly property point dropPoint: Qt.point(x - windowArea.x, y - windowArea.y)
        x: mainColumn.x + 14
        y: stage.fullscreen ? root.height - height - 96 : mainColumn.y + workArea.y + stageDivider.y + (stageDivider.height - height) / 2
        z: 8
        tabSize: 30
    }
    Loader { // tela limpa: as ferramentas só quando precisa, num disco de papel na borda (montado só na tela limpa)
        z: 15
        active: stage.fullscreen
        sourceComponent: Component {
            CleanPuck {
                objectName: "cleanPuck"
                visible: !root.audioOpen
                x: shell.leftHanded ? root.width - width - 6 : 6
                y: Math.max(10, (root.height - height) / 2 - 40)
                onBrushesRequested: root.brushLibraryOpen = !root.brushLibraryOpen
                onColorsRequested: root.colorPanelOpen = !root.colorPanelOpen
            }
        }
    }
    DropArea { // computador: arrastar um arquivo para a janela importa (imagem, GIF, áudio ou fonte)
        objectName: "importDropArea"
        anchors.fill: parent
        z: -1
        onDropped: (drop) => { if (drop.hasUrls) importer.openFile(drop.urls[0].toString(), "file") }
    }
    PaperCard { // bilhete de papel: mensagens da importação, do texto e do áudio (toque para fechar)
        id: statusBanner
        objectName: "importStatusBanner"
        readonly property string message: root.pickerMissing ? "O seletor de arquivos não está disponível nesta instalação: arraste o arquivo para a janela."
                                          : importer.status !== "" ? importer.status : textTool.status !== "" ? textTool.status : audioTrack.status
        z: 890
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: editor.notice !== "" ? 90 : 18
        width: Math.min(parent.width - 32, 560)
        height: statusText.implicitHeight + 24
        radius: 12
        color: "#EAF2FB"
        edgeColor: root.theme.blue
        edgeWidth: 1.8
        wobble: 1.0
        shadow: 2.5
        seedKey: "bilheteStatus"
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


    // aviso informativo (ex.: o arquivo estava danificado e foi aberta a cópia de segurança): bilhete amarelo
    PaperCard {
        id: noticeBanner
        objectName: "noticeBanner"
        z: 900
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 18
        width: Math.min(parent.width - 32, 560)
        height: noticeText.implicitHeight + 28
        radius: 12
        color: "#FFF4C9"
        edgeColor: "#C9A227"
        edgeWidth: 1.8
        wobble: 1.0
        shadow: 2.5
        seedKey: "bilheteAviso"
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
        PaperCard { // um cartão de papel com a estrela pulando (o "trabalhando" do ateliê)
            anchors.centerIn: parent
            width: 230
            height: 132
            radius: 18
            color: root.theme.paper
            edgeColor: root.theme.cutInk
            edgeWidth: 2
            shadow: 3
            seedKey: "ocupado"
            rotation: -1.2
            Column {
                anchors.centerIn: parent
                spacing: 8
                PaperLoader {
                    anchors.horizontalCenter: parent.horizontalCenter
                    size: 46
                    running: busyOverlay.visible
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

    // ---------------------------------------------------------------- movimento de papel (dez/2026)
    // Cada painel, janela, menu e bilhete abre desdobrando e fecha dobrando (PaperMotion), sempre do mesmo jeito.
    // As janelas de papel: abrem desdobrando (ou saindo como gaveta), fecham dobrando, mudam de lugar pela aba e de tamanho
    // pelo canto dobrado. A cor da aba é a identidade de cada uma (a mesma nas abas recolhidas).
    PaperWindow {
        target: overlayLayers; area: windowArea; windowId: "camadas"; title: "Camadas"; icon: "layers"; tabColor: "#C8E6A0"
        open: root.layersOpen && (root.compact || root.lowHeight) && !stage.fullscreen; entrance: "right"
        home: Qt.rect(windowArea.width - Math.min(250, root.width - 40), windowArea.tabSpace,
                      Math.min(250, root.width - 40), Math.min(470, Math.max(200, root.height - 220)))
        minWidth: 200; minHeight: 220; tuckPoint: tray.dropPoint
    }
    PaperWindow {
        target: brushLibraryPanel; area: windowArea; windowId: "pinceis"; title: "Pincéis"; icon: "brushes"; tabColor: "#FFC98A"
        open: root.brushLibraryOpen; pinnable: true
        home: Qt.rect(root.compact ? 0 : 280, windowArea.tabSpace, Math.min(380, windowArea.width), Math.min(560, windowArea.freeH))
        minWidth: 240; minHeight: 260; tuckPoint: tray.dropPoint
    }
    PaperWindow {
        target: colorPanel; area: windowArea; windowId: "cores"; title: "Cores"; icon: "palette"; tabColor: "#FFC2D1"
        open: root.colorPanelOpen; pinnable: true; entrance: "left"
        home: Qt.rect(root.compact ? 0 : 280, windowArea.tabSpace, Math.min(300, windowArea.width), Math.min(600, windowArea.freeH))
        minWidth: 240; minHeight: 260; tuckPoint: tray.dropPoint
    }
    PaperWindow {
        target: settingsPanel; area: windowArea; windowId: "ajustes"; title: "Ajustes"; icon: "settings"; tabColor: "#CFE0F2"
        open: root.settingsOpen
        home: Qt.rect(windowArea.width - Math.min(340, windowArea.width), windowArea.tabSpace, Math.min(340, windowArea.width),
                      Math.min(settingsPanel.implicitHeight, windowArea.freeH))
        minWidth: 240; minHeight: 200; tuckPoint: tray.dropPoint
    }
    PaperWindow {
        target: inputPanel; area: windowArea; windowId: "gestos"; title: "Gestos e atalhos"; icon: "keyboard"; tabColor: "#E8E1D0"
        open: root.inputOpen
        home: Qt.rect(windowArea.width - Math.min(380, windowArea.width), windowArea.tabSpace, Math.min(380, windowArea.width),
                      Math.min(640, windowArea.freeH))
        minWidth: 260; minHeight: 240; tuckPoint: tray.dropPoint
    }
    PaperWindow {
        target: filterPanel; area: windowArea; windowId: "efeitos"; title: "Efeitos (VFX)"; icon: "filter"; tabColor: "#D9C8F5"
        open: root.filtersOpen; entrance: "right"
        home: Qt.rect(windowArea.width - Math.min(320, windowArea.width), windowArea.tabSpace, Math.min(320, windowArea.width),
                      Math.min(640, windowArea.freeH))
        minWidth: 240; minHeight: 240; tuckPoint: tray.dropPoint
    }
    PaperWindow {
        target: mediaPanel; area: windowArea; windowId: "midia"; title: "Imagem ou vídeo"; icon: "image"; tabColor: "#BFE6E0"
        open: mediaLayer.panelVisible && !root.audioOpen && !selection.transforming; entrance: "right"; baseZ: 11
        home: Qt.rect(windowArea.width - Math.min(300, windowArea.width), windowArea.tabSpace, Math.min(300, windowArea.width),
                      Math.min(mediaPanel.implicitHeight, windowArea.freeH))
        minWidth: 220; minHeight: 160; tuckPoint: tray.dropPoint
    }
    PaperWindow { // Ateliê > Ferramentas em janela
        target: toolPanel; area: windowArea; windowId: "ferramentas"; title: "Ferramentas"; icon: "pencil"; tabColor: "#FFE9A8"
        active: workspace.toolsFloating; open: !stage.fullscreen; entrance: "left"; baseZ: 9
        home: Qt.rect(workspace.brushFloating || root.compact ? 0 : 200, windowArea.tabSpace, Math.min(112, windowArea.width),
                      Math.min(560, windowArea.freeH))
        minWidth: 100; minHeight: 200; tuckPoint: tray.dropPoint
    }
    PaperWindow { // Ateliê > Pincel em janela
        target: brushPanel; area: windowArea; windowId: "pincel"; title: "Pincel"; icon: "brushes"; tabColor: "#FFE0B8"
        active: workspace.brushFloating; open: !stage.fullscreen; entrance: "left"; baseZ: 9
        home: Qt.rect(Math.min(122, Math.max(0, windowArea.width - 200)), windowArea.tabSpace, Math.min(200, windowArea.width),
                      Math.min(560, windowArea.freeH))
        minWidth: 170; minHeight: 240; tuckPoint: tray.dropPoint
    }
    Timer { id: brushPickClose; interval: 260; onTriggered: if (!workspace.isPinned("pinceis")) root.brushLibraryOpen = false }
    PaperMotion { target: exportPanel; open: root.exportOpen; from: "center"; tilt: 1.2 }
    PaperMotion { target: addMenu; open: root.addOpen; from: "top" }
    PaperMotion { target: importPanel; open: importer.mode !== ""; from: "top"; foldOnClose: false }
    PaperMotion { target: textPanel; open: textTool.editing; from: root.narrow ? "bottom" : "right" }
    PaperMotion { target: modeMenuLoader.item; open: root.modeMenuOpen && !stage.fullscreen; from: "top"; tilt: -1.6 }
    PaperMotion { target: audioArea; open: root.audioOpen; from: "bottom"; tilt: 0.8 }
    PaperMotion { target: statusBanner; open: statusBanner.message !== ""; from: "bottom"; tilt: -1.5; foldOnClose: false }
    PaperMotion { target: noticeBanner; open: editor.notice !== ""; from: "bottom"; tilt: 1.5; foldOnClose: false }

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
        onActivated: root.modeMenuOpen ? root.modeMenuOpen = false
                   : textTool.editing ? textTool.cancel()
                   : importer.mode !== "" ? importer.cancel()
                   : selection.transforming ? selection.cancelTransform()
                   : selection.filtering ? selection.cancelFilter()
                   : stage.fullscreen ? stage.setFullscreen(false)
                   : root.inputOpen ? root.inputOpen = false
                   : root.theaterRequested()
    }
    // --- ateliê (dez/2026): modos e a timeline ----------------------------------------------------------------------
    Shortcut { objectName: "scModeFull"; sequence: "Ctrl+1"; enabled: root.keysFree; onActivated: workspace.mode = "completo" }
    Shortcut { sequence: "Ctrl+2"; enabled: root.keysFree; onActivated: workspace.mode = "desenho" }
    Shortcut { sequence: "Ctrl+3"; enabled: root.keysFree; onActivated: workspace.mode = "animacao" }
    Shortcut { sequence: "Ctrl+4"; enabled: root.keysFree; onActivated: workspace.mode = "limpa" }
    Shortcut { sequence: "Ctrl+J"; enabled: root.keysFree && !stage.fullscreen; onActivated: stage.toggleTimeline() }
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
