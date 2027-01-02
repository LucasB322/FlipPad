import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// PREFERÊNCIAS GERAIS: o que não é idioma, som, acessibilidade nem tutorial. Três seções curtas: o editor, a abertura e o "sobre".
// Tudo é gravado nas preferências, não no projeto.
Column {
    id: root
    property bool inEditor: false
    property string section: "editor"
    property bool licensesOpen: false
    readonly property Theme theme: Theme {}
    signal inputRequested(string tab)
    signal assemblyRequested()
    function show(what) { root.section = what }
    spacing: Math.round(12 * Access.gap)

    SectionTabs {
        model: [{ id: "editor", title: qsTr("Editor") }, { id: "abertura", title: qsTr("Abertura") }, { id: "sobre", title: qsTr("Sobre") }]
        current: root.section
        onChosen: (id) => root.section = id
    }

    // ---------------------------------------------------------------- editor
    SectionCard {
        visible: root.section === "editor"
        title: qsTr("No Stage")
        OptionRow { visible: root.inEditor; objectName: "settingsGridButton"; icon: "grid"; title: qsTr("Grade"); checked: editor.gridVisible; onToggled: (on) => editor.gridVisible = on }
        OptionRow { visible: root.inEditor; objectName: "settingsOnionButton"; icon: "onion"; title: qsTr("Onion skin"); checked: editor.onionSkin; onToggled: (on) => editor.onionSkin = on }
        OptionRow { objectName: "toggleTimecodeButton"; icon: "clock"; title: qsTr("Mostrar o timecode"); checked: stage.showTimecode; onToggled: (on) => stage.showTimecode = on }
        OptionRow { objectName: "toggleUndoRedoButton"; icon: "undo"; title: qsTr("Mostrar desfazer e refazer"); checked: stage.showUndoRedo; onToggled: (on) => stage.showUndoRedo = on }
    }
    SectionCard {
        visible: root.section === "editor"
        title: qsTr("Mãos e teclas")
        gap: 4
        OptionChoice { // as ferramentas ficam do lado oposto: a mão não as cobre enquanto desenha
            title: qsTr("Mão que desenha")
            model: [{ value: false, label: qsTr("Direita"), name: "rightHandButton" }, { value: true, label: qsTr("Esquerda"), name: "leftHandButton" }]
            current: shell.leftHanded
            onChosen: (v) => shell.leftHanded = v
        }
        Flow {
            x: 6
            width: parent.width - 12
            spacing: Math.round(8 * Access.gap)
            topPadding: 2
            bottomPadding: 4
            FlipButton { objectName: "gesturePrefsButton"; implicitHeight: Math.round(42 * Access.targetScale); icon: "hand"; iconSize: 20; text: qsTr("Gestos e toque"); onClicked: root.inputRequested("gestures") }
            FlipButton { objectName: "shortcutPrefsButton"; implicitHeight: Math.round(42 * Access.targetScale); icon: "keyboard"; iconSize: 20; text: qsTr("Atalhos"); label: qsTr("Atalhos do teclado"); onClicked: root.inputRequested("shortcuts") }
        }
    }
    SectionCard {
        visible: root.section === "editor"
        title: qsTr("Backstage")
        OptionChoice {
            title: qsTr("Margem fora do quadro")
            detail: qsTr("O que fica fora do quadro é salvo no projeto, mas não aparece na exportação. Diminuir a margem não apaga nada.")
            model: [{ value: 0.0, label: qsTr("Sem"), name: "backstage0" }, { value: 0.5, label: qsTr("½ quadro"), name: "backstage5" },
                    { value: 1.0, label: qsTr("1 quadro"), name: "backstage10" }, { value: 2.0, label: qsTr("2 quadros"), name: "backstage20" }]
            current: Math.round(stage.workspaceExpansion * 2) / 2
            onChosen: (v) => stage.workspaceExpansion = v
        }
        Text {
            x: 6
            width: parent.width - 12
            visible: root.inEditor
            wrapMode: Text.Wrap
            text: qsTr("Área de trabalho agora: %1 × %2 px.").arg(stage.workspaceWidth).arg(stage.workspaceHeight)
            font.pixelSize: root.theme.textTool
            color: root.theme.inkSoft
        }
    }

    // ---------------------------------------------------------------- abertura
    SectionCard {
        visible: root.section === "abertura"
        title: qsTr("Quando o FlipPad abre")
        gap: 4
        OptionRow {
            objectName: "toggleSplashButton"
            icon: "sparkle"
            title: qsTr("Animação de abertura")
            checked: shell.splashEnabled
            onToggled: (on) => shell.splashEnabled = on
        }
        Column { // a maquete 3D, uma das quatro de folha ou (alternar) uma folha diferente a cada vez
            id: styles
            objectName: "splashStyleChooser"
            visible: shell.splashEnabled
            x: 6
            width: parent.width - 12
            spacing: 6
            bottomPadding: 4
            Flow {
                width: parent.width
                spacing: Math.round(7 * Access.gap)
                FlipButton {
                    objectName: "splashStyleMaquete"
                    implicitHeight: Math.round(40 * Access.targetScale)
                    active: CraftPrefs.maquette
                    text: qsTr("Maquete")
                    onClicked: CraftPrefs.maquette = true
                }
                Repeater {
                    model: shell.splashStyleNames.length + 1
                    FlipButton {
                        required property int index
                        readonly property int value: index < shell.splashStyleNames.length ? index : -1
                        // (os nomes de fábrica, em português, são os dos testes: não mudam com o idioma)
                        objectName: "splashStyle" + ["Brilho", "Folheando", "Capa", "Dobradura", "Alternar"][index]
                        implicitHeight: Math.round(40 * Access.targetScale)
                        active: !CraftPrefs.maquette && shell.splashStyleChoice === value
                        text: value < 0 ? qsTr("Alternar") : shell.splashStyleNames[index]
                        hint: value < 0 ? qsTr("Uma abertura diferente a cada vez") : ""
                        onClicked: { CraftPrefs.maquette = false; shell.splashStyleChoice = value }
                    }
                }
            }
            FlipButton {
                objectName: "previewSplashButton"
                implicitHeight: Math.round(40 * Access.targetScale)
                icon: "play"
                iconSize: 16
                text: qsTr("Ver a abertura")
                onClicked: shell.previewSplashStyle(shell.splashStyleChoice >= 0 ? shell.splashStyleChoice
                                                    : (shell.splashStyle + 1) % shell.splashStyleNames.length)
            }
        }
    }
    SectionCard {
        visible: root.section === "abertura"
        title: qsTr("Quando o editor abre")
        gap: 4
        OptionRow { // uma vez, ao entrar no editor
            objectName: "toggleAssemblyButton"
            icon: "layers"
            title: qsTr("Montagem do ateliê")
            detail: qsTr("As peças do editor chegam à mesa uma vez, na primeira entrada.")
            checked: CraftPrefs.assembly
            onToggled: (on) => CraftPrefs.assembly = on
        }
        FlipButton {
            objectName: "previewAssemblyButton"
            visible: root.inEditor
            x: 6
            implicitHeight: Math.round(40 * Access.targetScale)
            icon: "play"
            iconSize: 16
            text: qsTr("Ver a montagem")
            enabled: !gestures.reduceMotion
            onClicked: root.assemblyRequested()
        }
    }

    // ---------------------------------------------------------------- sobre o FlipPad e as licenças do que vai no pacote
    SectionCard {
        visible: root.section === "sobre"
        gap: 8
        ArtItem { x: 6; source: root.theme.night ? "logo-horizontal-fundo-escuro.svg" : "logo-horizontal.svg"; width: Math.min(parent.width - 12, 190); height: width / Math.max(1, aspectRatio) }
        Text {
            objectName: "aboutVersion"
            x: 6
            width: parent.width - 12
            wrapMode: Text.Wrap
            text: "FlipPad " + (Qt.application.version || shell.version) + "\n" + shell.buildInfo
            font.pixelSize: root.theme.textTool
            color: root.theme.inkSoft
        }
        Flow {
            x: 6
            width: parent.width - 12
            spacing: Math.round(8 * Access.gap)
            FlipButton {
                objectName: "licensesButton"
                implicitHeight: Math.round(40 * Access.targetScale)
                icon: "book"
                iconSize: 18
                text: root.licensesOpen ? qsTr("Esconder as licenças") : qsTr("Licenças")
                active: root.licensesOpen
                onClicked: root.licensesOpen = !root.licensesOpen
            }
            FlipButton { // o registro da última abertura (etapas, tempos, erros do QML), para mandar a quem ajuda
                objectName: "copyStartupLogButton"
                implicitHeight: Math.round(40 * Access.targetScale)
                icon: "copy"
                iconSize: 18
                text: qsTr("Copiar registro da abertura")
                onClicked: shell.copyStartupLog()
            }
        }
        Flickable {
            id: licenses
            objectName: "licensesView"
            visible: root.licensesOpen
            x: 6
            width: parent.width - 12
            height: 300
            clip: true
            contentHeight: licensesText.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            Text {
                id: licensesText
                width: licenses.width - 6
                wrapMode: Text.Wrap
                textFormat: Text.MarkdownText
                text: root.licensesOpen ? shell.licensesText() : ""
                font.pixelSize: root.theme.textCaption
                color: root.theme.ink
            }
        }
    }
}
