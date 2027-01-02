import QtQuick
import QtQuick.Layouts
import FlipPad 1.0

// O MENU DO ATELIÊ (dez/2026): os quatro modos de trabalho são cartões de papel na folha — o do modo atual fica
// erguido, com sombra; os outros, assentados. Embaixo, a organização: soltar
// as ferramentas e o pincel em janelas, recolher ou abrir a timeline, desdobrar as abas recolhidas e restaurar tudo.
// Trocar de modo nunca perde trabalho (quadro, camada, ferramenta e vista ficam).
Rectangle {
    id: root
    signal closeRequested()
    readonly property Theme theme: Theme {}
    readonly property bool animated: !gestures.reduceMotion
    readonly property var pieces: [
        { id: "completo", name: "Completo", icon: "modeFull", color: "#FFE9A8", text: "Tudo à mão: ferramentas, camadas e timeline." },
        { id: "desenho", name: "Desenho", icon: "modeDraw", color: "#FFC98A", text: "O Stage cresce; a timeline espera na aba." },
        { id: "animacao", name: "Animação", icon: "modeAnim", color: "#BFE6E0", text: "Timeline larga para cronometrar quadros." },
        { id: "limpa", name: "Tela limpa", icon: "modeClean", color: "#D9C8F5", text: "Só o desenho; ferramentas num disco." }
    ]
    PaperPanel { seedKey: "ModeMenu" }
    color: "transparent"
    radius: theme.radius
    implicitHeight: content.implicitHeight + 30

    Flickable {
        anchors.fill: parent
        anchors.margins: 12
        anchors.bottomMargin: 16
        clip: true
        contentHeight: content.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        ColumnLayout {
            id: content
            width: parent.width
            spacing: 10
            RowLayout {
                Layout.fillWidth: true
                FlipIcon { name: "modeFull"; size: 22; color: root.theme.ink }
                Text { Layout.fillWidth: true; text: "Ateliê"; font.pixelSize: 17; font.bold: true; color: root.theme.ink }
                FlipButton { objectName: "modeMenuClose"; implicitWidth: 36; implicitHeight: 36; iconSize: 18; icon: "close"; label: "Fechar"; onClicked: root.closeRequested() }
            }
            Text { text: "Modo de trabalho"; font.pixelSize: root.theme.textCaption; font.bold: true; color: root.theme.inkSoft }
            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 8
                rowSpacing: 8
                Repeater {
                    model: root.pieces
                    Item { // a peça recortada do modo
                        id: piece
                        objectName: "mode_" + modelData.id
                        readonly property string spokenName: "Modo " + modelData.name
                        readonly property bool current: workspace.mode === modelData.id
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: spokenName
                        Accessible.checked: current
                        Accessible.onPressAction: { workspace.mode = modelData.id; root.closeRequested() }
                        Layout.fillWidth: true
                        Layout.preferredHeight: 86
                        // as peças chegam uma a uma, pulando para a folha
                        scale: root.visible || !root.animated ? 1 : 0.6
                        Behavior on scale { enabled: root.animated; SequentialAnimation { PauseAnimation { duration: 40 * index } NumberAnimation { duration: 260; easing.type: Easing.OutBack; easing.overshoot: 2.2 } } }
                        PaperCard {
                            anchors.fill: parent
                            radius: 12
                            color: piece.current ? modelData.color : Qt.tint(modelData.color, "#AAFFFFFF")
                            edgeColor: "#231F20"
                            edgeWidth: 1
                            wobble: 0
                            thickness: 3
                            press: tap.pressed ? 1 : (piece.current ? 0 : 0.5)
                            Behavior on press { enabled: root.animated; NumberAnimation { duration: tap.pressed ? 50 : 170; easing.type: Easing.OutBack } }
                            shadow: piece.current ? 3 : 1.2
                            highlight: true
                            seedKey: "modo" + modelData.id
                            ColumnLayout {
                                x: 10
                                y: 7 + parent.press * 5
                                width: parent.width - 20
                                spacing: 2
                                RowLayout {
                                    spacing: 6
                                    FlipIcon { name: modelData.icon; size: 20; color: root.theme.ink }
                                    Text { text: modelData.name; font.pixelSize: 14; font.bold: true; color: root.theme.ink }
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.text
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                    font.pixelSize: 11
                                    color: root.theme.inkSoft
                                }
                            }
                        }
                        TapHandler { id: tap; onTapped: { workspace.mode = modelData.id; root.closeRequested() } }
                    }
                }
            }
            Rectangle { Layout.fillWidth: true; height: 2; color: root.theme.panelEdge }
            Text { text: "Organização"; font.pixelSize: root.theme.textCaption; font.bold: true; color: root.theme.inkSoft }
            Flow {
                Layout.fillWidth: true
                spacing: 8
                FlipButton {
                    objectName: "toolsWindowButton"
                    implicitHeight: 40
                    icon: workspace.toolsFloating ? "dock" : "float"
                    text: workspace.toolsFloating ? "Encaixar ferramentas" : "Ferramentas em janela"
                    active: workspace.toolsFloating
                    onClicked: workspace.toolsFloating = !workspace.toolsFloating
                }
                FlipButton {
                    objectName: "brushWindowButton"
                    implicitHeight: 40
                    icon: workspace.brushFloating ? "dock" : "float"
                    text: workspace.brushFloating ? "Encaixar o pincel" : "Pincel em janela"
                    active: workspace.brushFloating
                    onClicked: workspace.brushFloating = !workspace.brushFloating
                }
                FlipButton {
                    objectName: "timelineToggleButton"
                    implicitHeight: 40
                    icon: stage.timelineCollapsed ? "pullUp" : "chevronDown"
                    text: stage.timelineCollapsed ? "Abrir a timeline" : "Recolher a timeline"
                    onClicked: stage.toggleTimeline()
                }
                FlipButton {
                    objectName: "restoreTabsButton"
                    implicitHeight: 40
                    visible: workspace.tray.length > 0
                    icon: "expand"
                    text: "Abrir abas (" + workspace.tray.length + ")"
                    onClicked: workspace.restoreAll()
                }
                FlipButton {
                    objectName: "resetLayoutButton"
                    implicitHeight: 40
                    icon: "restore"
                    text: "Restaurar organização"
                    onClicked: { workspace.resetLayout(); root.closeRequested() }
                }
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: "Janelas: puxe pela aba para mover, pelo canto dobrado para mudar o tamanho; dois toques na aba recolhem. Atalhos: Ctrl+1 a Ctrl+4 (modos), Ctrl+J (timeline)."
                font.pixelSize: 11
                color: root.theme.inkSoft
            }
        }
    }
}
