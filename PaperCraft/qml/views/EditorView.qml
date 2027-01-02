import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import FlipPad 1.0
import PaperCraft 1.0

// Tela principal do editor. Só organiza os painéis e repassa ações ao controlador (`editor`);
// nenhuma regra de desenho, camadas ou reprodução vive aqui.
//
// PAPERCRAFT (dez/2026). O editor é uma bancada de peças de papelão: a base, a bandeja do Stage com a moldura, o estojo de
// ferramentas e o pincel, a bandeja das camadas, o caderno da timeline e a barra de cima. Os painéis flutuantes são
// janelas de cartolina (PaperWindow): pegas pela aba, movidas, redimensionadas pela alça, recolhidas e empilhadas.
//
// DOIS MOVIMENTOS, bem separados:
//   - a MONTAGEM (AssemblyClock): uma vez, na primeira entrada no editor, as peças são postas na mesa na ordem em que se
//     monta uma maquete. Um relógio só; qualquer toque a termina na hora;
//   - o USO: abrir, fechar, mover e recolher é quase instantâneo (150 a 230 ms), sem quique, e cada propriedade tem um só
//     dono: PanelMotion nas janelas e painéis, SplitMotion na divisa entre o Stage e o caderno.
//
// O MODO do ateliê (Completo, Desenho, Animação, Tela limpa) decide o que fica à mão sem perder nada. Tudo o que decide
// (modos, lugares, alturas, ferramentas) continua nos controladores em C++ de sempre.
Rectangle {
    id: root
    readonly property Theme theme: Theme {}
    // Empilhado: o Stage ocupa a largura toda, com ferramentas e pincel em fileiras embaixo. Nos celulares e também nos
    // tablets EM PÉ, onde quatro colunas deixariam o Stage com um quarto da largura. No celular DEITADO, nunca: as fileiras
    // não cabem na altura (em 780 x 360 a divisa passava por cima das ferramentas); lá elas ficam ao lado do Stage.
    readonly property bool compact: !lying && (width < 800 || (width < 1100 && height > width * 1.2))
    readonly property bool lying: shortHeight && width > height * 1.3
    readonly property bool wholeScreen: compact || lying // no celular a base cobre a mesa inteira, sem parede em volta
    readonly property bool narrow: width < 560
    readonly property bool shortHeight: height < 520 // celular deitado (paisagem): tudo mais baixo para o Stage caber
    readonly property int topButton: Math.round(((shortHeight || narrow) ? 36 : 40) * Access.targetScale) // barra de cima: cabe com Adicionar e o Ateliê em 360 px
    // "Nomes nos ícones": mais largos e mais altos; se a barra não couber, ela rola
    readonly property int topW: Access.iconLabels ? Math.max(topButton, Math.round(38 + 26 * Access.textScale)) : topButton
    readonly property int topH: Access.iconLabels ? Math.max(topButton, Math.round(30 + 22 * Access.textScale)) : topButton
    readonly property int edge: wholeScreen ? 8 : 10 // margem das peças na base
    readonly property bool lowHeight: height < 680 // janela baixa: o painel de camadas vira sobreposição
    // quanta decoração cabe em volta do Stage: na tela grande a moldura é grossa; no celular deitado, só um filete
    readonly property real stageCraft: shortHeight ? 0.3 : (narrow ? 0.55 : ((compact || height < 820) ? 0.65 : 1))
    property bool layersOpen: !compact && !lowHeight
    readonly property bool layersInWindow: compact || lowHeight || CraftPrefs.layersFloating // camadas numa janela solta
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
    }
    // a divisa entre o Stage e o caderno: um número só, de onde saem a altura do Stage e o lugar do caderno
    SplitMotion {
        id: split
        objectName: "splitMotion"
        stage: root.stageController
        animated: root.animated
    }
    // as camadas encaixadas ao lado do Stage: entram e saem pela lateral, como uma gaveta
    PanelMotion {
        id: sideMotion
        open: root.layersOpen
        animated: root.animated && !root.settling
        openMs: 230
        closeMs: 200
    }
    // mudar o tamanho da janela (ou virar o aparelho) não é abrir nem fechar: o que muda por causa disso vai para o lugar na hora
    property bool settling: false
    readonly property var settle: () => { root.settling = true; root.settling = false }
    onWidthChanged: Qt.callLater(root.settle)
    onHeightChanged: Qt.callLater(root.settle)
    readonly property var stageController: stage
    // teclas livres para os atalhos: não está renomeando camada, gravando um atalho novo nem digitando um texto
    readonly property bool keysFree: root.visible && !sideLayers.editing && !overlayLayers.editing && keymap.recording === "" && !textPanel.typing && !root.exportOpen && Access.question === ""
    // Mínimos de cada região (o StageController não deixa o divisor espremer nenhuma delas abaixo disso).
    readonly property int minStageHeight: shortHeight ? (height < 385 ? 96 : 140) : (compact ? 318 : 220)
    // a capa, a espiral e as folhas do caderno; no celular em pé, o bastante para ver mais de uma camada
    readonly property int minTimelineHeight: (shortHeight ? 166 : (narrow ? 270 : ((compact || lowHeight) ? 248 : 272)))
                                             + (shortHeight ? 0 : (Access.bigTargets ? 24 : 0) + (Access.iconLabels ? 30 : 0))
    signal theaterRequested() // voltar ao Teatro (V.3 redesign)

    // ---------------------------------------------------------------- acessibilidade e tutorial
    // as Configurações numa aba (e num capítulo ou seção dela): vem da ajuda "?" e do fim de uma lição
    function openSettings(page, what) {
        root.exportOpen = false
        settingsPanel.show(page, what || "")
        root.settingsOpen = true
    }
    // a altura da timeline sem arrastar (Ctrl + setas, a barra de apoio e os botões da divisa): um degrau por vez
    function stepTimeline(step) {
        if (stage.timelineCollapsed) {
            if (step > 0)
                stage.setTimelineCollapsed(false)
            return
        }
        const before = stage.timelineHeight
        stage.setDividerRatio(stage.dividerRatio - step * 0.09)
        if (step < 0 && stage.timelineHeight === before) // já estava no menor tamanho: guarda
            stage.setTimelineCollapsed(true)
    }
    // excluir: com "Confirmar antes de excluir", pergunta; senão, na hora (desfazer traz de volta)
    function removeFrames() {
        const n = Math.max(1, timeline.selectionCount)
        Access.confirm(n === 1 ? qsTr("Excluir este quadro?") : qsTr("Excluir %n quadros?", "", n), qsTr("Excluir"), () => timeline.deleteSelection())
    }
    // o que está atrás de uma janela que cobre tudo fica desligado: nem o teclado nem o leitor de tela passeiam por lá
    // as janelas soltas, para o teclado e o leitor de tela entrarem nelas (EditorVoice)
    readonly property Item brushWindow: brushLibraryPanel
    readonly property Item colorWindow: colorPanel
    readonly property Item effectsWindow: filterPanel
    readonly property Item settingsWindow: settingsPanel
    readonly property Item viewWindow: timelineViewPanel
    readonly property Item onionWindow: onionPanel
    readonly property bool covered: root.exportOpen || root.audioOpen || Access.question !== ""
    readonly property bool assistShown: Access.assistBar && !split.fullscreen
    readonly property bool assistBelow: Access.assistSide === "embaixo" || root.narrow // num celular em pé, de lado ela apertaria todo o resto
    // a área em que o foco (ou o mouse) está, para o F1
    function helpHere() {
        const at = Guide.focusRegion
        Tutorial.showHelp(["stage", "timeline", "brushes", "layers", "effects"].indexOf(at) >= 0 ? at
                          : root.audioOpen ? "audio" : root.filtersOpen ? "effects" : timelinePanel.onionOpen ? "onion" : root.brushLibraryOpen ? "brushes" : "stage", null)
    }

    // ---------------------------------------------------------------- a base de papelão, sobre a mesa (a cor de fundo)
    Slab { // a base: a placa em que tudo é montado (no celular ela cobre a mesa inteira)
        id: board
        objectName: "craftBoard"
        x: root.wholeScreen ? 0 : 3
        y: root.wholeScreen ? 0 : 3
        width: root.width - (root.wholeScreen ? 0 : 6)
        height: root.height - (root.wholeScreen ? 0 : 5)
        material: "papelao"
        color: root.theme.board
        sideColor: root.theme.boardWall
        thickness: root.wholeScreen ? 0 : 9
        radius: root.wholeScreen ? 1 : 16
        roughness: root.wholeScreen ? 0 : 1.3
    }

    // ---------------------------------------------------------------- a montagem do ateliê (uma vez, ao entrar)
    AssemblyClock {
        id: assembly
        objectName: "assemblyClock"
        window: root.Window.window
        onFinished: CraftPrefs.assembled = true
    }
    readonly property alias assembling: assembly.active
    property bool shownBefore: false
    readonly property var enterEditor: () => {
        if (!CraftPrefs.assembled && CraftPrefs.assembly && root.animated)
            assembly.prepare()
        else if (root.shownBefore && root.animated)
            arrival.restart() // das outras vezes, só uma passagem curta
        root.shownBefore = true
    }
    onVisibleChanged: root.visible ? root.enterEditor() : assembly.finish()
    NumberAnimation { id: arrival; property real value: 1; target: arrival; property: "value"; from: 0; to: 1; duration: 200; easing.type: Easing.OutCubic }
    transform: Translate { y: 14 * (1 - arrival.value) }
    opacity: Math.min(1, 0.25 + arrival.value * 1.5)
    onAnimatedChanged: if (!root.animated) assembly.finish()
    // 1. a base  2. o Stage com a moldura  3. ferramentas e pincel  4. camadas  5. o caderno  6. barra e acessórios
    Placed { target: board; active: assembly.active; progress: assembly.base; fromY: 30; height3d: 26; shadowRadius: 18 }
    Placed { target: stageView; active: assembly.active; progress: assembly.frame; fromY: 8; height3d: 40 }
    Placed { id: toolsLanding; target: toolPanel; attach: false; active: assembly.active && !workspace.toolsFloating; progress: assembly.tools; fromX: shell.leftHanded ? 46 : -46; height3d: 26 }
    Placed { id: brushLanding; target: brushPanel; attach: false; active: assembly.active && !workspace.brushFloating; progress: assembly.tools; fromX: shell.leftHanded ? 34 : -34; height3d: 34 }
    Placed { target: sideLayers; active: assembly.active; progress: assembly.layers; fromX: shell.leftHanded ? -46 : 46; height3d: 28 }
    Placed { target: drawer; caster: notebook; active: assembly.active; progress: assembly.notebook; fromY: 46; height3d: 26 } // (no celular os controles ficam fora do caderno)
    Placed { target: topBar; active: assembly.active; progress: assembly.accessories; fromY: -22; height3d: 18; shadowRadius: 12 }
    Placed { target: stageDivider; active: assembly.active; progress: assembly.accessories; casts: false; fromY: 8; height3d: 0 }

    onMinStageHeightChanged: stage.setMinimumHeights(minStageHeight, minTimelineHeight)
    onMinTimelineHeightChanged: stage.setMinimumHeights(minStageHeight, minTimelineHeight)
    Component.onCompleted: {
        stage.setMinimumHeights(minStageHeight, minTimelineHeight)
        if (root.workMode === "desenho") // reaberto no modo Desenho: as camadas começam fechadas, como ficaram
            root.layersOpen = false
        root.ready = true
        if (root.visible)
            root.enterEditor()
    }

    color: root.theme.table

    ColumnLayout {
        id: mainColumn
        anchors.fill: parent
        anchors.margins: root.edge
        anchors.topMargin: root.wholeScreen ? 7 : 9
        anchors.bottomMargin: (root.wholeScreen ? 7 : 15) /* a parede da base */ + (root.assistShown && root.assistBelow ? assistBar.thick + 5 : 0)
        anchors.leftMargin: root.edge + (root.assistShown && !root.assistBelow && Access.assistSide === "esquerda" ? assistBar.thick + 5 : 0)
        anchors.rightMargin: root.edge + (root.assistShown && !root.assistBelow && Access.assistSide === "direita" ? assistBar.thick + 5 : 0)
        enabled: !root.covered
        spacing: root.wholeScreen ? 6 : 7

        // ---------------------------------------------------------------- barra superior: uma placa de papelão
        Slab {
            id: topBar
            objectName: "topBar"
            property string keyboardRegion: "topbar"
            visible: !stage.fullscreen // modo Flipbook: o Stage ocupa a área principal
            Layout.fillWidth: true
            Layout.preferredHeight: (root.shortHeight ? 7 : (root.narrow ? 10 : 11)) + root.topH
            material: "papelao"
            color: root.theme.kraft
            sideColor: root.theme.kraftWall
            thickness: (root.shortHeight || root.narrow) ? 6 : 8
            radius: root.compact ? 10 : 13
        Flickable { // com botões grandes numa tela estreita, a barra rola (no tamanho de sempre, tudo cabe)
            id: topFlick
            anchors.fill: parent
            anchors.leftMargin: root.narrow ? 6 : 10
            anchors.rightMargin: root.narrow ? 4 : 8
            property real wanted: 0 // a largura natural da fileira, lida depois de ela se arrumar (direto, uma largura dependeria da outra)
            Binding { target: topFlick; property: "wanted"; value: topRow.implicitWidth; delayed: true }
            contentWidth: Math.max(width, wanted)
            interactive: contentWidth > width + 1
            clip: interactive
            boundsBehavior: Flickable.StopAtBounds
        RowLayout {
            id: topRow
            width: topFlick.contentWidth
            height: topFlick.height
            spacing: Math.round((root.narrow ? 4 : 7) * Access.gap)

            ArtItem { // a logo (versão da interface); na tela estreita, só o símbolo
                objectName: "editorLogo"
                source: root.narrow ? "logo-simbolo.svg" : root.theme.night ? "logo-horizontal-fundo-escuro.svg" : "logo-horizontal.svg"
                Layout.preferredHeight: root.narrow || root.shortHeight ? 34 : 40
                Layout.preferredWidth: Layout.preferredHeight * aspectRatio
                TapHandler { onTapped: root.theaterRequested() }
            }
            Slab { // o nome do projeto numa ficha de papel
                visible: root.width >= 760
                Layout.leftMargin: 8
                Layout.preferredHeight: 32
                Layout.preferredWidth: Math.min(projectText.implicitWidth + 32, 340)
                Layout.maximumWidth: 340
                Layout.minimumWidth: 60
                material: "folha"
                color: root.theme.paper
                thickness: 4
                sheets: 2
                radius: 6
                Text {
                    id: projectText
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: Text.AlignHCenter
                    text: editor.projectName + (editor.modified ? "  •" : "")
                    elide: Text.ElideRight
                    font.pixelSize: Math.round(14 * Access.textScale)
                    font.weight: Font.DemiBold
                    color: root.theme.ink
                }
            }
            Item { Layout.fillWidth: true }

            FlipButton {
                objectName: "addButton"
                implicitWidth: root.topW; implicitHeight: root.topH; iconSize: root.topButton * 0.55
                icon: "plus"
                primary: true
                label: qsTr("Adicionar")
                opens: true
                active: root.addOpen
                onClicked: { root.addOpen = !root.addOpen; root.settingsOpen = false; root.exportOpen = false }
            }
            FlipButton {
                objectName: "projectsButton"
                implicitWidth: root.topW; implicitHeight: root.topH; iconSize: root.topButton * 0.55
                icon: "theater"
                iconColor: root.theme.iconFolder
                label: qsTr("Teatro (projetos)")
                caption: qsTr("Teatro")
                onClicked: root.theaterRequested()
            }
            FlipButton { objectName: "saveButton"; implicitWidth: root.topW; implicitHeight: root.topH; iconSize: root.topButton * 0.55; icon: "save"; iconColor: root.theme.iconSave; label: qsTr("Salvar"); onClicked: editor.saveProjectAsync() }

            FlipButton {
                objectName: "gridButton"
                visible: !root.narrow // em telas estreitas a grade e o onion skin ficam nos Ajustes
                implicitWidth: root.topW; implicitHeight: root.topH; iconSize: root.topButton * 0.55
                icon: "grid"
                iconColor: root.theme.iconGreen
                label: qsTr("Grade")
                active: editor.gridVisible
                onClicked: editor.gridVisible = !editor.gridVisible
            }
            FlipButton {
                objectName: "onionButton"
                visible: !root.narrow
                implicitWidth: root.topW; implicitHeight: root.topH; iconSize: root.topButton * 0.55
                icon: "onion"
                iconColor: root.theme.iconRed
                label: qsTr("Onion skin (quadros vizinhos)")
                caption: qsTr("Onion skin")
                active: editor.onionSkin
                onClicked: editor.onionSkin = !editor.onionSkin
            }
            FlipButton {
                objectName: "exportButton"
                implicitWidth: root.topW; implicitHeight: root.topH; iconSize: root.topButton * 0.55
                icon: "export"
                iconColor: root.theme.iconGreen
                label: qsTr("Exportar")
                opens: true
                active: root.exportOpen
                onClicked: { root.exportOpen = !root.exportOpen; root.settingsOpen = false }
            }
            FlipButton { // o ATELIÊ: modos de trabalho e a organização das janelas (dez/2026)
                objectName: "modeButton"
                implicitWidth: root.topW; implicitHeight: root.topH; iconSize: root.topButton * 0.55
                icon: root.workMode === "desenho" ? "modeDraw" : root.workMode === "animacao" ? "modeAnim" : "modeFull"
                label: qsTr("Ateliê: modo %1").arg(workspace.modeLabel(root.workMode))
                caption: qsTr("Ateliê")
                opens: true
                active: root.modeMenuOpen
                onClicked: { root.modeMenuMade = true; root.modeMenuOpen = !root.modeMenuOpen; root.addOpen = false }
            }
            FlipButton {
                objectName: "settingsButton"
                implicitWidth: root.topW; implicitHeight: root.topH; iconSize: root.topButton * 0.55
                icon: "gear"
                iconColor: root.theme.iconGear
                label: qsTr("Configurações")
                opens: true
                active: root.settingsOpen
                onClicked: { root.settingsOpen = !root.settingsOpen; root.exportOpen = false }
            }
            FlipButton {
                objectName: "layersButton"
                implicitWidth: root.topW; implicitHeight: root.topH; iconSize: root.topButton * 0.55
                icon: "layers"
                label: qsTr("Camadas")
                opens: true
                active: root.layersOpen
                onClicked: root.layersOpen = !root.layersOpen
            }
        }
        }
        }

        // ---------------------------------------------------------------- área de trabalho
        // Stage em cima, divisor arrastável no meio, o caderno embaixo. As alturas vêm do StageController (que respeita os
        // mínimos e guarda a posição escolhida), pelo SplitMotion; na tela cheia o Stage ocupa tudo e a timeline some.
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
                height: split.value
                columns: root.compact ? 1 : 4
                rowSpacing: 6
                columnSpacing: 7

                ToolPanel {
                    id: toolPanel
                    objectName: "toolPanel"
                    property string keyboardRegion: "tools"
                    // solta numa janela de papel (Ateliê > Ferramentas em janela): sai da grade e o Stage fica mais largo
                    parent: workspace.toolsFloating ? root : stageRegion
                    visible: !split.fullscreen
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
                    Layout.preferredWidth: root.compact ? -1 : wantedWidth
                    Layout.preferredHeight: root.compact ? wantedHeight : -1
                    rowSize: root.narrow ? 44 : 48
                }
                BrushPanel {
                    id: brushPanel
                    objectName: "brushPanel"
                    property string keyboardRegion: "brushes"
                    parent: workspace.brushFloating ? root : stageRegion
                    visible: !split.fullscreen
                    horizontal: root.compact && !workspace.brushFloating
                    libraryOpen: root.brushLibraryOpen
                    colorOpen: root.colorPanelOpen
                    onLibraryRequested: { root.brushLibraryOpen = !root.brushLibraryOpen; root.colorPanelOpen = false }
                    onColorRequested: { root.colorPanelOpen = !root.colorPanelOpen; root.brushLibraryOpen = false }
                    Layout.row: root.compact ? 2 : 0
                    Layout.column: root.compact ? 0 : (shell.leftHanded ? 2 : 1)
                    Layout.fillWidth: root.compact
                    Layout.fillHeight: !root.compact
                    Layout.preferredWidth: root.compact ? -1 : Math.round(184 * Math.min(1.3, 0.6 + 0.4 * Access.textScale))
                    Layout.preferredHeight: root.compact ? (root.narrow ? 62 : 68) + (Access.bigTargets ? 8 : 0) : -1
                }
                CanvasView {
                    id: stageView
                    objectName: "stageView"
                    property string keyboardRegion: "stage"
                    accessories: assembly.active ? assembly.accessories : 1
                    craft: root.stageCraft
                    assisted: root.assistShown && (root.narrow || root.lying)
                    counterNeeded: !(root.narrow && split.drawerShown)
                    Layout.row: 0
                    Layout.column: root.compact ? 0 : (shell.leftHanded ? 1 : 2)
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: root.shortHeight ? 80 : 100
                }
                Item { // o lugar das camadas ao lado do Stage: ao fechar, o painel sai pela lateral e o Stage ganha o espaço
                    id: sideSlot
                    visible: sideMotion.shown && !root.layersInWindow && !split.fullscreen
                    // o vão até o Stage encolhe junto (nada salta no fim)
                    readonly property real gap: -stageRegion.columnSpacing * (1 - sideMotion.progress)
                    Layout.row: 0
                    Layout.column: shell.leftHanded ? 0 : 3
                    Layout.fillHeight: true
                    Layout.preferredWidth: shell.layersPanelWidth * sideMotion.progress
                    Layout.leftMargin: shell.leftHanded ? 0 : gap
                    Layout.rightMargin: shell.leftHanded ? gap : 0
                    Item { // enquanto desliza, o painel some na beira da tela (com a folga das sombras em volta)
                        anchors.fill: parent
                        anchors.margins: -root.edge
                        clip: sideMotion.progress < 1
                        LayerPanel {
                            id: sideLayers
                            objectName: "sideLayers"
                            property string keyboardRegion: "layers"
                            x: root.edge - (shell.leftHanded ? shell.layersPanelWidth * (1 - sideMotion.progress) : 0)
                            width: shell.layersPanelWidth // não encolhe: desliza inteiro
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.topMargin: root.edge
                            anchors.bottomMargin: root.edge
                            Item { // alça para alargar/estreitar o painel (computador): arrastar a borda voltada para o Stage
                                objectName: "layersResizeHandle"
                                property real startWidth: 0
                                x: shell.leftHanded ? parent.width - width / 2 : -width / 2
                                width: 14
                                height: parent.height
                                z: 5
                                Rectangle { anchors.centerIn: parent; width: 4; height: 36; radius: 2; color: resize.active || resizeHover.hovered ? "#F2D27A" : root.theme.kraftWall; border.width: 1; border.color: "#7E5A30" }
                                HoverHandler { id: resizeHover; cursorShape: Qt.SizeHorCursor }
                                DragHandler {
                                    id: resize
                                    target: null
                                    xAxis.enabled: true
                                    yAxis.enabled: false
                                    onActiveChanged: if (active) parent.startWidth = shell.layersPanelWidth
                                    onTranslationChanged: if (active) shell.layersPanelWidth = parent.startWidth + (shell.leftHanded ? translation.x : -translation.x) / Access.scale
                                }
                            }
                        }
                    }
                }
            }

            StageDivider {
                id: stageDivider
                objectName: "stageDivider"
                compact: root.compact
                visible: !stage.fullscreen
                x: 0
                y: split.value
                z: 2
                width: parent.width
                height: stage.dividerThickness
                onStepRequested: (step) => root.stepTimeline(step)
            }

            Item { // o caderno da timeline: guardado, desce inteiro para fora da mesa; aberto, volta na mesma altura
                id: drawer
                objectName: "timelineRegion"
                property string keyboardRegion: "timeline"
                visible: !stage.fullscreen && split.drawerShown
                x: 0
                y: split.value + stage.dividerThickness
                width: parent.width
                height: split.drawerHeight
                Notebook {
                    id: notebook
                    objectName: "timelineNotebook"
                    readonly property real lead: root.compact ? playback.height + 5 : 0 // celular: os controles ficam fora
                    compact: root.compact || root.shortHeight
                    // âncoras, e não uma conta com parent.height: no Qt 6.5.3 a conta refeita no meio da troca de layout
                    // (compacto para largo) deixa de acompanhar a altura, e o caderno saía da janela
                    anchors.fill: parent
                    anchors.topMargin: lead
                    tabs: root.compact || root.width < 1000 || height < 250 ? [] : [
                        { id: "som", title: qsTr("Som"), color: "#F3C35B", active: root.audioOpen },
                        { id: "vista", title: qsTr("Vista"), color: "#9CCB8A", active: timelinePanel.viewOpen },
                        { id: "onion", title: qsTr("Onion"), color: "#EBA287", active: timelinePanel.onionOpen }
                    ]
                    onTabTapped: (id) => {
                        if (id === "som")
                            root.audioOpen = true
                        else if (id === "vista") {
                            timelinePanel.viewOpen = !timelinePanel.viewOpen
                            timelinePanel.onionOpen = false
                        } else {
                            timelinePanel.onionOpen = !timelinePanel.onionOpen
                            timelinePanel.viewOpen = false
                        }
                    }
                }
                ColumnLayout {
                    anchors.fill: parent
                    spacing: root.compact ? 5 : 0
                    PlaybackControls {
                        id: playback
                        objectName: "playback"
                        narrow: root.width < (root.compact && !root.lying ? 740 : 540) * (Access.bigTargets ? 1.2 : 1) * (Access.iconLabels ? 1.2 : 1)
                        tight: root.lying && root.width - (root.assistShown && !root.assistBelow ? assistBar.thick : 0) < 770
                        holders: !root.compact && !root.shortHeight
                        buttonHeight: Math.round((root.shortHeight ? 35 : (root.narrow ? 44 : (root.compact ? 46 : 37))) * Access.targetScale) + (Access.iconLabels && !root.shortHeight ? 14 : 0)
                        Layout.fillWidth: true
                        // no computador os controles ficam DENTRO do caderno, abaixo da espiral
                        Layout.topMargin: root.compact ? 0 : notebook.contentTop
                        Layout.leftMargin: root.compact ? 2 : notebook.contentLeft + (holders ? 6 : 4)
                        Layout.rightMargin: root.compact ? 2 : notebook.contentRight + (holders ? 6 : 4)
                    }
                    TimelinePanel {
                        id: timelinePanel
                        objectName: "timelinePanel"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.topMargin: root.compact ? notebook.contentTop : 0
                        Layout.leftMargin: notebook.contentLeft - 4
                        Layout.rightMargin: notebook.contentRight - 4
                        Layout.bottomMargin: notebook.contentBottom
                        onAudioRequested: root.audioOpen = true
                        onRemoveRequested: root.removeFrames()
                    }
                }
            }
        }
    }

    // ---------------------------------------------------------------- a mesa das janelas de papel (dez/2026)
    // Abaixo da barra de cima (na tela limpa, a tela toda); as janelas ficam sempre aqui dentro, com a aba em cima.
    Item {
        id: windowArea
        objectName: "windowArea"
        property string frontWindow: "" // a janela tocada por último (fica um pouco mais alta)
        x: 10
        y: stage.fullscreen ? 10 : mainColumn.y + topBar.height + 4
        width: root.width - 20
        height: Math.max(0, root.height - y - 12)
        readonly property real tabSpace: 32 // a aba da janela fica neste espaço, acima do painel
        readonly property real freeH: Math.max(0, height - tabSpace)
    }

    // ---------------------------------------------------------------- fichas da timeline: Onion skin e Vista
    // Apoiadas logo acima da divisa (`splitTop`), na camada das janelas: a divisa e o caderno ficam livres embaixo delas.
    readonly property real splitTop: mainColumn.y + workArea.y + stageDivider.y - 14 // o puxador sobra 6 px, e a folga do dedo
    readonly property real sheetRight: mainColumn.x + workArea.x + drawer.x + timelinePanel.x + timelinePanel.width - 2
    OnionPanel {
        id: onionPanel
        objectName: "onionPanel"
        z: 10.6 // acima das janelas de papel (10), abaixo dos menus e diálogos (11 em diante)
        preferWide: root.compact
        open: timelinePanel.onionOpen && !stage.fullscreen
        dividerTop: root.splitTop
        rightEdge: root.sheetRight
        onCloseRequested: timelinePanel.onionOpen = false
    }
    TimelineViewPanel {
        id: timelineViewPanel
        objectName: "timelineViewPanel"
        z: 10.6
        panel: timelinePanel
        open: timelinePanel.viewOpen && !stage.fullscreen && split.drawerShown // sem a timeline à vista não há o que ajustar
        dividerTop: root.splitTop
        rightEdge: root.sheetRight
    }

    // Em telas estreitas o painel de camadas aparece sobre o canvas, quando ligado (uma janela de papel).
    LayerPanel {
        id: overlayLayers
        objectName: "overlayLayers"
        property string keyboardRegion: "layers"
        enabled: !root.covered
    }


    // ---------------------------------------------------------------- pincéis e cores
    BrushLibraryPanel {
        id: brushLibraryPanel
        objectName: "brushLibraryPanel"
        property string keyboardRegion: "brushes"
        enabled: !root.covered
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
        property string keyboardRegion: "colors"
        enabled: !root.covered
        onCloseRequested: root.colorPanelOpen = false
    }

    // ---------------------------------------------------------------- configurações e exportação
    SettingsPanel {
        id: settingsPanel
        objectName: "settingsPanel"
        property string keyboardRegion: "settings"
        enabled: !root.covered
        onCloseRequested: root.settingsOpen = false
        onInputRequested: (tab) => { inputPanel.tab = tab; root.inputOpen = true; root.settingsOpen = false }
        onAssemblyRequested: { root.settingsOpen = false; assembly.prepare() }
    }
    InputPanel {
        id: inputPanel
        objectName: "inputPanel"
        property string keyboardRegion: "input"
        enabled: !root.covered
        onCloseRequested: root.inputOpen = false
    }
    FilterPanel {
        id: filterPanel
        objectName: "filterPanel"
        property string keyboardRegion: "effects"
        enabled: !root.covered
        onCloseRequested: { selection.cancelFilter(); root.filtersOpen = false }
    }
    MouseArea { // fundo da janela de exportação: segura os toques (o editor fica por trás); escurece suavemente
        anchors.fill: parent
        visible: opacity > 0.01
        opacity: root.exportOpen ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: root.theme.normal } }
        enabled: root.exportOpen // fechando, o fundo ainda some aos poucos, mas os toques já são do editor
        z: 19
        Rectangle { anchors.fill: parent; color: "#55301C08" }
    }
    ExportPanel {
        id: exportPanel
        objectName: "exportPanel"
        property bool keyboardScope: true
        enabled: Access.question === ""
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
        property bool keyboardScope: true
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: topBar.height + 16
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
        property bool keyboardScope: true
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: topBar.height + 16
        width: Math.min(400, root.width - 20)
        height: Math.min(implicitHeight, root.height - 80)
        z: 14
    }
    TextPanel {
        id: textPanel
        objectName: "textPanel"
        property string keyboardRegion: "text"
        // celular: embaixo, deixando o Stage (em cima) à vista enquanto se digita
        // posição por y (sem trocar âncoras: com topo e base ancorados ao mesmo tempo o Qt fixaria a altura)
        y: root.narrow ? root.height - height - 10 : topBar.height + 16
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
        property bool keyboardScope: true
        enabled: Access.question === ""
        headerExtra: Component { HelpButton { topic: "audio" } }
        askFirst: (name, run) => Access.ask(qsTr("Excluir o som \"%1\" da biblioteca? O arquivo é apagado; os projetos que já o usam continuam com ele.").arg(name), qsTr("Excluir"),
                                            () => { if (run()) Sounds.play("chocalho") })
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
                property bool keyboardScope: true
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
        tabSize: 31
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
    CraftCard { // bilhete de papel: mensagens da importação, do texto e do áudio (toque para fechar)
        id: statusBanner
        objectName: "importStatusBanner"
        readonly property string message: root.pickerMissing ? qsTr("O seletor de arquivos não está disponível nesta instalação: arraste o arquivo para a janela.")
                                          : importer.status !== "" ? importer.status : textTool.status !== "" ? textTool.status : audioTrack.status
        z: 890
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: editor.notice !== "" ? 90 : 18
        width: Math.min(parent.width - 32, 560)
        height: statusText.implicitHeight + 24
        radius: 12
        color: root.theme.contrast ? root.theme.paper : "#EAF2FB"
        edgeColor: root.theme.blue
        edgeWidth: 1.8
        wobble: 1.0
        shadow: 2.5
        seedKey: "bilheteStatus"
        Text {
            id: statusText
            anchors.fill: parent
            anchors.margins: 12
            text: parent.message + "  " + qsTr("(toque para fechar)")
            wrapMode: Text.Wrap
            font.pixelSize: Math.round(13 * Access.textScale)
            color: root.theme.ink
        }
        MouseArea { anchors.fill: parent; onClicked: { root.pickerMissing = false; importer.clearStatus(); textTool.clearStatus(); audioTrack.clearStatus() } }
    }


    // aviso informativo (ex.: o arquivo estava danificado e foi aberta a cópia de segurança): bilhete amarelo
    CraftCard {
        id: noticeBanner
        objectName: "noticeBanner"
        z: 900
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 18
        width: Math.min(parent.width - 32, 560)
        height: noticeText.implicitHeight + 28
        radius: 12
        color: root.theme.contrast ? root.theme.paper : "#FFF4C9"
        edgeColor: root.theme.contrast ? root.theme.ink : "#C9A227"
        edgeWidth: 1.8
        wobble: 1.0
        shadow: 2.5
        seedKey: "bilheteAviso"
        Text {
            id: noticeText
            anchors.fill: parent
            anchors.margins: 14
            text: editor.notice + "  " + qsTr("(toque para fechar)")
            wrapMode: Text.Wrap
            font.pixelSize: Math.round(13 * Access.textScale)
            color: root.theme.ink
        }
        MouseArea { anchors.fill: parent; onClicked: editor.clearNotice() }
    }

    AssistBar { // Configurações > Acessibilidade > Mobilidade
        id: assistBar
        objectName: "assistBar"
        visible: root.assistShown
        enabled: !root.covered
        upright: !root.assistBelow
        x: root.assistBelow ? 6 : Access.assistSide === "esquerda" ? 5 : root.width - width - 5
        y: root.assistBelow ? root.height - height - 6 : 8
        along: root.assistBelow ? root.width - 12 : root.height - 18
        across: root.assistBelow ? root.height : root.width
        z: 9.5
        onDescribeRequested: spokenNote.show(Reader.frame())
        onTimelineRequested: (step) => root.stepTimeline(step)
    }
    SpokenNote { id: spokenNote; objectName: "spokenNoteLayer"; z: 905; behind: root.frontOpen }
    ConfirmCard { objectName: "confirmLayer"; z: 910 }
    EditorVoice { view: root } // o que o leitor de tela ouve

    // "Salvando…" / "Abrindo…": cobre a tela e engole toques e cliques enquanto a edição está bloqueada
    Rectangle {
        id: busyOverlay
        objectName: "busyOverlay"
        visible: editor.busy
        anchors.fill: parent
        z: 1000
        color: root.theme.night ? "#B8101218" : Qt.rgba(0.97, 0.95, 0.89, 0.72)
        MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; onWheel: function(wheel) { wheel.accepted = true } }
        Slab { // uma ficha de cartolina com a estrela (o "trabalhando" do ateliê)
            anchors.centerIn: parent
            width: 230
            height: 134
            radius: 16
            color: root.theme.paper
            sideColor: root.theme.cardWall
            thickness: 8
            elevation: 12
            Column {
                anchors.centerIn: parent
                spacing: Math.round(8 * Access.gap)
                PaperLoader {
                    anchors.horizontalCenter: parent.horizontalCenter
                    size: 46
                    running: busyOverlay.visible
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: editor.busyText
                    font.pixelSize: Math.round(16 * Access.textScale)
                    font.bold: true
                    color: root.theme.ink
                }
            }
        }
    }

    // ---------------------------------------------------------------- janelas, painéis e menus
    // Tudo abre com um deslize curto a partir do lugar de encaixe e fecha pelo mesmo caminho (PanelMotion). As janelas
    // mudam de lugar pela aba e de tamanho pela alça; a cor da aba é a identidade de cada uma (a mesma na ficha recolhida).
    PaperWindow {
        target: overlayLayers; area: windowArea; windowId: "camadas"; title: qsTr("Camadas"); icon: "layers"; tabColor: "#C8E6A0"
        open: root.layersOpen && root.layersInWindow && !stage.fullscreen; entrance: "right"
        home: Qt.rect(windowArea.width - Math.min(250, root.width - 40), windowArea.tabSpace,
                      Math.min(250, root.width - 40), Math.min(470, Math.max(200, root.height - 220)))
        minWidth: 200; minHeight: 220; tuckPoint: tray.dropPoint
    }
    PaperWindow {
        target: brushLibraryPanel; area: windowArea; windowId: "pinceis"; title: qsTr("Pincéis"); icon: "brushes"; tabColor: "#FFC98A"
        open: root.brushLibraryOpen; pinnable: true
        home: Qt.rect(root.compact ? 0 : 280, windowArea.tabSpace, Math.min(380, windowArea.width), Math.min(560, windowArea.freeH))
        minWidth: 240; minHeight: 260; tuckPoint: tray.dropPoint
    }
    PaperWindow {
        target: colorPanel; area: windowArea; windowId: "cores"; title: qsTr("Cores"); icon: "palette"; tabColor: "#FFC2D1"
        open: root.colorPanelOpen; pinnable: true; entrance: "left"
        home: Qt.rect(root.compact ? 0 : 280, windowArea.tabSpace, Math.min(300, windowArea.width), Math.min(600, windowArea.freeH))
        minWidth: 240; minHeight: 260; tuckPoint: tray.dropPoint
    }
    PaperWindow {
        target: settingsPanel; area: windowArea; windowId: "ajustes"; title: qsTr("Configurações"); icon: "gear"; tabColor: "#CFE0F2"
        open: root.settingsOpen
        home: Qt.rect(windowArea.width - Math.min(600, windowArea.width), windowArea.tabSpace, Math.min(600, windowArea.width),
                      Math.min(settingsPanel.implicitHeight, windowArea.freeH))
        minWidth: 300; minHeight: 260; tuckPoint: tray.dropPoint
    }
    PaperWindow {
        target: inputPanel; area: windowArea; windowId: "gestos"; title: qsTr("Gestos e atalhos"); icon: "keyboard"; tabColor: "#E8E1D0"
        open: root.inputOpen
        home: Qt.rect(windowArea.width - Math.min(380, windowArea.width), windowArea.tabSpace, Math.min(380, windowArea.width),
                      Math.min(640, windowArea.freeH))
        minWidth: 260; minHeight: 240; tuckPoint: tray.dropPoint
    }
    PaperWindow {
        target: filterPanel; area: windowArea; windowId: "efeitos"; title: qsTr("Efeitos (VFX)"); icon: "filter"; tabColor: "#D9C8F5"; help: "effects"
        open: root.filtersOpen; entrance: "right"
        home: Qt.rect(windowArea.width - Math.min(320, windowArea.width), windowArea.tabSpace, Math.min(320, windowArea.width),
                      Math.min(640, windowArea.freeH))
        minWidth: 240; minHeight: 240; tuckPoint: tray.dropPoint
    }
    PaperWindow {
        target: mediaPanel; area: windowArea; windowId: "midia"; title: qsTr("Imagem ou vídeo"); icon: "image"; tabColor: "#BFE6E0"
        open: mediaLayer.panelVisible && !root.audioOpen && !selection.transforming; entrance: "right"; baseZ: 11
        home: Qt.rect(windowArea.width - Math.min(300, windowArea.width), windowArea.tabSpace, Math.min(300, windowArea.width),
                      Math.min(mediaPanel.implicitHeight, windowArea.freeH))
        minWidth: 220; minHeight: 160; tuckPoint: tray.dropPoint
    }
    PaperWindow { // Ateliê > Ferramentas em janela
        target: toolPanel; area: windowArea; windowId: "ferramentas"; title: qsTr("Ferramentas"); icon: "pencil"; tabColor: "#FFE9A8"
        active: workspace.toolsFloating; open: !stage.fullscreen; entrance: "left"; baseZ: 9
        offsetX: toolsLanding.dx; offsetY: toolsLanding.dy
        home: Qt.rect(workspace.brushFloating || root.compact ? 0 : 200, windowArea.tabSpace, Math.min(114, windowArea.width),
                      Math.min(560, windowArea.freeH))
        minWidth: 100; minHeight: 200; tuckPoint: tray.dropPoint
    }
    PaperWindow { // Ateliê > Pincel em janela
        target: brushPanel; area: windowArea; windowId: "pincel"; title: qsTr("Pincel"); icon: "brushes"; tabColor: "#FFE0B8"
        active: workspace.brushFloating; open: !stage.fullscreen; entrance: "left"; baseZ: 9
        offsetX: brushLanding.dx; offsetY: brushLanding.dy
        home: Qt.rect(Math.min(122, Math.max(0, windowArea.width - 200)), windowArea.tabSpace, Math.min(200, windowArea.width),
                      Math.min(560, windowArea.freeH))
        minWidth: 170; minHeight: 240; tuckPoint: tray.dropPoint
    }
    Timer { id: brushPickClose; interval: 260; onTriggered: if (!workspace.isPinned("pinceis")) root.brushLibraryOpen = false }
    PaperMotion { target: exportPanel; open: root.exportOpen; from: "center" }
    PaperMotion { target: addMenu; open: root.addOpen; from: "top" }
    PaperMotion { target: importPanel; open: importer.mode !== ""; from: "top"; foldOnClose: false }
    PaperMotion { target: textPanel; open: textTool.editing; from: root.narrow ? "bottom" : "right" }
    PaperMotion { target: modeMenuLoader.item; open: root.modeMenuOpen && !stage.fullscreen; from: "top" }
    PaperMotion { target: audioArea; open: root.audioOpen; from: "bottom" }
    PaperMotion { target: statusBanner; open: statusBanner.message !== ""; from: "bottom"; foldOnClose: false }
    PaperMotion { target: noticeBanner; open: editor.notice !== ""; from: "bottom"; foldOnClose: false }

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
    Shortcut { sequences: ["Delete", "Backspace"]; enabled: root.keysFree; onActivated: root.removeFrames() }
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
    Shortcut { sequence: "Escape"; enabled: stage.fullscreen && !root.frontOpen && !selection.transforming && !selection.filtering && keymap.recording === ""; onActivated: stage.setFullscreen(false) }
    // Esc fecha o que está na frente, uma coisa por vez; quem está no teclado fecha primeiro a janela em que está
    readonly property bool frontOpen: root.modeMenuOpen || root.addOpen || root.exportOpen || root.audioOpen || root.inputOpen || root.settingsOpen || root.colorPanelOpen
                                      || root.brushLibraryOpen || root.filtersOpen || timelinePanel.onionOpen || timelinePanel.viewOpen
    function closeFront() {
        const here = Guide.focusRegion
        if (root.exportOpen) { if (!exporter.busy) root.exportOpen = false }
        else if (root.addOpen) root.addOpen = false
        else if (root.modeMenuOpen) root.modeMenuOpen = false
        else if (root.audioOpen) root.audioOpen = false
        else if (here === "colors" && root.colorPanelOpen) root.colorPanelOpen = false
        else if (here === "brushes" && root.brushLibraryOpen) root.brushLibraryOpen = false
        else if (root.inputOpen) root.inputOpen = false
        else if (root.settingsOpen) root.settingsOpen = false
        else if (timelinePanel.onionOpen) timelinePanel.onionOpen = false
        else if (timelinePanel.viewOpen) timelinePanel.viewOpen = false
        else if (root.colorPanelOpen) root.colorPanelOpen = false
        else if (root.brushLibraryOpen) root.brushLibraryOpen = false
        else if (root.filtersOpen) root.filtersOpen = false
        else return false
        return true
    }
    Shortcut {
        sequence: "Escape"
        enabled: root.visible && root.frontOpen && !textTool.editing && importer.mode === "" && !selection.transforming && !selection.filtering && !sideLayers.editing && !overlayLayers.editing
                 && Access.question === "" && Tutorial.helpTopic === "" && (spokenNote.text === "" || Access.readerActive) && keymap.recording === ""
        onActivated: { spokenNote.text = ""; root.closeFront() }
    }
    // Android: o botão "voltar" sai do modo Flipbook, cancela a transformação/filtro ou fecha um painel
    Shortcut {
        sequence: "Back"
        enabled: root.visible && Access.question === ""
        onActivated: Tutorial.helpTopic !== "" ? Tutorial.closeHelp()
                   : root.exportOpen || root.addOpen || root.modeMenuOpen || root.audioOpen ? root.closeFront()
                   : textTool.editing ? textTool.cancel()
                   : importer.mode !== "" ? importer.cancel()
                   : selection.transforming ? selection.cancelTransform()
                   : selection.filtering ? selection.cancelFilter()
                   : root.closeFront() ? 0
                   : stage.fullscreen ? stage.setFullscreen(false)
                   : root.theaterRequested()
    }
    // --- ateliê (dez/2026): modos e a timeline ----------------------------------------------------------------------
    Shortcut { objectName: "scModeFull"; sequence: "Ctrl+1"; enabled: root.keysFree; onActivated: workspace.mode = "completo" }
    Shortcut { sequence: "Ctrl+2"; enabled: root.keysFree; onActivated: workspace.mode = "desenho" }
    Shortcut { sequence: "Ctrl+3"; enabled: root.keysFree; onActivated: workspace.mode = "animacao" }
    Shortcut { sequence: "Ctrl+4"; enabled: root.keysFree; onActivated: workspace.mode = "limpa" }
    Shortcut { sequence: "Ctrl+J"; enabled: root.keysFree && !stage.fullscreen; onActivated: stage.toggleTimeline() }
    // --- acessibilidade: ajuda, consulta em palavras, camadas e a altura da timeline sem arrastar -------------------
    Shortcut { sequence: "F1"; enabled: root.visible && keymap.recording === ""; onActivated: root.helpHere() }
    Shortcut { sequence: "F2"; enabled: root.visible && keymap.recording === ""; onActivated: spokenNote.show(Reader.frame()) }
    Shortcut { sequence: "F3"; enabled: root.visible && keymap.recording === ""; onActivated: spokenNote.show(Reader.timeline()) }
    Shortcut { sequence: "F4"; enabled: root.visible && keymap.recording === ""; onActivated: spokenNote.show(Reader.tool()) }
    Shortcut { sequence: "Alt+Up"; enabled: root.keysFree; onActivated: Reader.stepLayer(1) }
    Shortcut { sequence: "Alt+Down"; enabled: root.keysFree; onActivated: Reader.stepLayer(-1) }
    Shortcut { sequence: "Ctrl+Up"; enabled: root.keysFree && !stage.fullscreen; onActivated: root.stepTimeline(1) }
    Shortcut { sequence: "Ctrl+Down"; enabled: root.keysFree && !stage.fullscreen; onActivated: root.stepTimeline(-1) }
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
