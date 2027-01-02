import QtQuick
import QtQuick.Layouts

// Ajustes da interface (gravados nas preferências, não no projeto): timecode, botões de desfazer/refazer e o tamanho do
// Backstage (a margem de desenho fora do quadro).
Rectangle {
    id: root
    readonly property Theme theme: Theme {}
    PaperPanel { seedKey: "SettingsPanel" }
    signal closeRequested()
    signal inputRequested(string tab) // gestos ou atalhos (V.3 fase 6)
    property bool licensesOpen: false

    radius: theme.radius
    color: "transparent" // o papel é o PaperPanel (ateliê)
    border.width: 0
    border.color: theme.panelEdge
    implicitHeight: content.implicitHeight + 24

    Flickable { // janela baixa: os ajustes rolam (as licenças são longas)
        id: settingsFlick
        anchors.fill: parent
        anchors.margins: 12
        clip: true
        contentHeight: content.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
    ColumnLayout {
        id: content
        width: settingsFlick.width
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            FlipIcon { name: "settings"; size: 22; color: root.theme.ink }
            Text { Layout.fillWidth: true; text: "Ajustes da tela"; font.pixelSize: 17; font.bold: true; color: root.theme.ink }
            FlipButton { implicitWidth: 36; implicitHeight: 36; iconSize: 18; icon: "close"; onClicked: root.closeRequested() }
        }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            FlipButton {
                objectName: "settingsGridButton"
                implicitHeight: 44
                icon: "grid"
                iconSize: 22
                active: editor.gridVisible
                text: "Grade"
                onClicked: editor.gridVisible = !editor.gridVisible
            }
            FlipButton {
                objectName: "settingsOnionButton"
                implicitHeight: 44
                icon: "onion"
                iconSize: 22
                active: editor.onionSkin
                text: "Onion skin"
                onClicked: editor.onionSkin = !editor.onionSkin
            }
        }
        RowLayout {
            spacing: 8
            FlipButton {
                objectName: "toggleTimecodeButton"
                implicitHeight: 44
                active: stage.showTimecode
                text: stage.showTimecode ? "Timecode: visível" : "Timecode: oculto"
                onClicked: stage.showTimecode = !stage.showTimecode
            }
        }
        RowLayout {
            spacing: 8
            FlipButton {
                objectName: "toggleUndoRedoButton"
                implicitHeight: 44
                active: stage.showUndoRedo
                text: stage.showUndoRedo ? "Desfazer/refazer: visíveis" : "Desfazer/refazer: ocultos"
                onClicked: stage.showUndoRedo = !stage.showUndoRedo
            }
        }
        Flow {
            Layout.fillWidth: true
            spacing: 8
            FlipButton { objectName: "gesturePrefsButton"; implicitHeight: 44; icon: "hand"; iconSize: 22; text: "Gestos e toque"; onClicked: root.inputRequested("gestures") }
            FlipButton { objectName: "shortcutPrefsButton"; implicitHeight: 44; icon: "keyboard"; iconSize: 22; text: "Atalhos"; onClicked: root.inputRequested("shortcuts") }
        }
        Text { text: "Mão que desenha"; font.pixelSize: 14; font.bold: true; color: root.theme.ink }
        Flow { // as ferramentas ficam do lado oposto: a mão não as cobre enquanto desenha
            Layout.fillWidth: true
            spacing: 6
            FlipButton { objectName: "rightHandButton"; implicitHeight: 40; text: "Direita"; active: !shell.leftHanded; onClicked: shell.leftHanded = false }
            FlipButton { objectName: "leftHandButton"; implicitHeight: 40; text: "Esquerda"; active: shell.leftHanded; onClicked: shell.leftHanded = true }
        }
        FlipButton {
            objectName: "toggleSplashButton"
            implicitHeight: 44
            icon: "sparkle"
            iconSize: 20
            active: shell.splashEnabled
            text: shell.splashEnabled ? "Animação de abertura: ligada" : "Animação de abertura: desligada"
            onClicked: shell.splashEnabled = !shell.splashEnabled
        }
        FlipButton { // dez/2026: o protótipo 3D do editor (papercraft com volume de verdade), para aprovar
            objectName: "prototypeButton"
            Layout.fillWidth: true
            implicitHeight: 44
            icon: "sparkle"
            text: "Ver o protótipo 3D do editor"
            onClicked: shell.showPrototype()
        }
        Flow { // dez/2026: as quatro aberturas de papel (Brilho é a do vídeo de referência) ou uma diferente a cada vez
            objectName: "splashStyleChooser"
            Layout.fillWidth: true
            spacing: 6
            visible: shell.splashEnabled
            Repeater {
                model: shell.splashStyleNames.concat(["Alternar"])
                FlipButton {
                    required property int index
                    required property string modelData
                    readonly property int value: index < shell.splashStyleNames.length ? index : -1
                    objectName: "splashStyle" + (value < 0 ? "Alternar" : modelData)
                    implicitHeight: 40
                    active: shell.splashStyleChoice === value
                    text: modelData
                    onClicked: shell.splashStyleChoice = value
                }
            }
            FlipButton {
                objectName: "previewSplashButton"
                implicitHeight: 40
                icon: "play"
                iconSize: 16
                text: "Ver"
                onClicked: shell.previewSplashStyle(shell.splashStyleChoice >= 0 ? shell.splashStyleChoice
                                                    : (shell.splashStyle + 1) % shell.splashStyleNames.length)
            }
        }
        Text { text: "Backstage (margem fora do quadro)"; font.pixelSize: 14; font.bold: true; color: root.theme.ink }
        Flow {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: [ { label: "Sem", value: 0.0 }, { label: "½ quadro", value: 0.5 }, { label: "1 quadro", value: 1.0 }, { label: "2 quadros", value: 2.0 } ]
                FlipButton {
                    required property var modelData
                    objectName: "backstage" + Math.round(modelData.value * 10)
                    implicitHeight: 40
                    active: Math.abs(stage.workspaceExpansion - modelData.value) < 0.01
                    text: modelData.label
                    onClicked: stage.workspaceExpansion = modelData.value
                }
            }
        }
        Text {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: "Área de trabalho: " + stage.workspaceWidth + " × " + stage.workspaceHeight + " px. O que fica fora do quadro é salvo no projeto, mas não aparece na exportação. Diminuir a margem não apaga nada."
            font.pixelSize: 12
            color: root.theme.inkSoft
        }
        FlipButton {
            objectName: "settingsReduceMotion"
            implicitHeight: 40
            text: gestures.reduceMotion ? "Reduzir animações: ligado" : "Reduzir animações: desligado"
            active: gestures.reduceMotion
            onClicked: gestures.reduceMotion = !gestures.reduceMotion
        }
        // --- Mega Update, Parte 3: sobre o FlipPad e as licenças do que vai dentro do pacote
        Rectangle { Layout.fillWidth: true; height: 2; color: root.theme.panelEdge }
        Text { text: "Sobre"; font.pixelSize: 14; font.bold: true; color: root.theme.ink }
        Text {
            objectName: "aboutVersion"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: "FlipPad " + shell.version + "\n" + shell.buildInfo
            font.pixelSize: 12
            color: root.theme.inkSoft
        }
        FlipButton {
            objectName: "licensesButton"
            implicitHeight: 40
            icon: "book"
            iconSize: 18
            text: root.licensesOpen ? "Esconder as licenças" : "Licenças"
            active: root.licensesOpen
            onClicked: root.licensesOpen = !root.licensesOpen
        }
        FlipButton { // dez/2026: o registro da última abertura (etapas, tempos, erros do QML), para mandar a quem ajuda
            objectName: "copyStartupLogButton"
            implicitHeight: 40
            icon: "copy"
            iconSize: 18
            text: "Copiar registro da abertura"
            onClicked: shell.copyStartupLog()
        }
        Flickable {
            objectName: "licensesView"
            visible: root.licensesOpen
            Layout.fillWidth: true
            Layout.preferredHeight: 280
            clip: true
            contentHeight: licensesText.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            Text {
                id: licensesText
                width: parent.width
                wrapMode: Text.Wrap
                textFormat: Text.MarkdownText
                text: root.licensesOpen ? shell.licensesText() : ""
                font.pixelSize: 11
                color: root.theme.ink
            }
        }
    }
}
}
