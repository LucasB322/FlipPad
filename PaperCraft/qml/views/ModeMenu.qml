import QtQuick
import QtQuick.Layouts
import PaperCraft 1.0

// O MENU DO ATELIÊ (PaperCraft): os quatro modos de trabalho são fichas de cartolina; a do modo atual fica encaixada, com
// a sua cor cheia. Embaixo, a organização: soltar as ferramentas, o pincel e as camadas em janelas, recolher ou abrir a
// timeline, trazer de volta as janelas recolhidas e restaurar tudo.
// Trocar de modo nunca perde trabalho (quadro, camada, ferramenta e vista ficam).
Item {
    id: root
    signal closeRequested()
    readonly property Theme theme: Theme {}
    readonly property bool animated: !gestures.reduceMotion
    readonly property var pieces: [
        { id: "completo", name: qsTr("Completo"), icon: "modeFull", color: "#FFE9A8", text: qsTr("Tudo à mão: ferramentas, camadas e timeline.") },
        { id: "desenho", name: qsTr("Desenho"), icon: "modeDraw", color: "#FFC98A", text: qsTr("O Stage cresce; a timeline espera na aba.") },
        { id: "animacao", name: qsTr("Animação"), icon: "modeAnim", color: "#BFE6E0", text: qsTr("Timeline larga para cronometrar quadros.") },
        { id: "limpa", name: qsTr("Tela limpa"), icon: "modeClean", color: "#D9C8F5", text: qsTr("Só o desenho; ferramentas num disco.") }
    ]
    PaperPanel { }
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
            spacing: Math.round(10 * Access.gap)
            RowLayout {
                Layout.fillWidth: true
                FlipIcon { name: "modeFull"; size: 22; color: root.theme.ink }
                Text { Layout.fillWidth: true; text: qsTr("Ateliê"); font.pixelSize: Math.round(17 * Access.textScale); font.bold: true; color: root.theme.ink }
                FlipButton { objectName: "modeMenuClose"; implicitWidth: Math.round(36 * Access.targetScale); implicitHeight: Math.round(36 * Access.targetScale); iconSize: 18; icon: "close"; label: qsTr("Fechar"); onClicked: root.closeRequested() }
            }
            Text { text: qsTr("Modo de trabalho"); font.pixelSize: root.theme.textCaption; font.bold: true; color: root.theme.inkSoft }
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
                        readonly property string spokenName: qsTr("Modo %1").arg(modelData.name)
                        readonly property bool current: workspace.mode === modelData.id
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: spokenName
                        Accessible.checkable: true
                        Accessible.checked: current
                        Accessible.description: modelData.text
                        Accessible.focusable: true
                        Accessible.onPressAction: piece.choose()
                        function choose() { Sounds.play("rascunho"); workspace.mode = modelData.id; root.closeRequested() }
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.max(Math.round(86 * (0.4 + 0.6 * Access.textScale)), words.implicitHeight + 20)
                        Slab {
                            anchors.fill: parent
                            radius: 10
                            color: root.theme.contrast ? (piece.current ? root.theme.blueSoft : root.theme.paper) : (piece.current ? modelData.color : Qt.tint(modelData.color, "#99FFFDF6"))
                            accent: piece.current ? root.theme.blue : "transparent"
                            accentWidth: piece.current ? (Access.strongOutlines ? 3 : 1.6) : 0
                            thickness: 6
                            press: tap.pressed ? 1 : (piece.current ? 0.42 : 0)
                            Behavior on press { enabled: root.animated; NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
                            ColumnLayout {
                                id: words
                                x: 10
                                y: 7
                                width: parent.width - 20
                                spacing: Math.round(2 * Access.gap)
                                RowLayout {
                                    spacing: Math.round(6 * Access.gap)
                                    FlipIcon { name: modelData.icon; size: 19; color: root.theme.ink }
                                    Text { Accessible.ignored: true; text: modelData.name; font.pixelSize: Math.round(14 * Access.textScale); font.bold: true; font.underline: piece.current && root.theme.contrast; color: root.theme.ink }
                                }
                                Text {
                                    Accessible.ignored: true
                                    Layout.fillWidth: true
                                    text: modelData.text
                                    wrapMode: Text.Wrap
                                    maximumLineCount: 4
                                    elide: Text.ElideRight
                                    font.pixelSize: Math.round(11 * Access.textScale)
                                    color: root.theme.contrast ? root.theme.ink : "#5E4F3C"
                                }
                            }
                        }
                        TapHandler { id: tap; onTapped: piece.choose() }
                    }
                }
            }
            Groove { Layout.fillWidth: true; length: 10 }
            Text { text: qsTr("Organização"); font.pixelSize: root.theme.textCaption; font.bold: true; color: root.theme.inkSoft }
            Flow {
                Layout.fillWidth: true
                spacing: Math.round(8 * Access.gap)
                FlipButton {
                    objectName: "toolsWindowButton"
                    implicitHeight: Math.round(40 * Access.targetScale)
                    icon: workspace.toolsFloating ? "dock" : "float"
                    text: workspace.toolsFloating ? qsTr("Encaixar ferramentas") : qsTr("Ferramentas em janela")
                    active: workspace.toolsFloating
                    onClicked: workspace.toolsFloating = !workspace.toolsFloating
                }
                FlipButton {
                    objectName: "brushWindowButton"
                    implicitHeight: Math.round(40 * Access.targetScale)
                    icon: workspace.brushFloating ? "dock" : "float"
                    text: workspace.brushFloating ? qsTr("Encaixar o pincel") : qsTr("Pincel em janela")
                    active: workspace.brushFloating
                    onClicked: workspace.brushFloating = !workspace.brushFloating
                }
                FlipButton { // PaperCraft: as camadas também soltam numa janela
                    objectName: "layersWindowButton"
                    implicitHeight: Math.round(40 * Access.targetScale)
                    icon: CraftPrefs.layersFloating ? "dock" : "float"
                    text: CraftPrefs.layersFloating ? qsTr("Encaixar as camadas") : qsTr("Camadas em janela")
                    active: CraftPrefs.layersFloating
                    onClicked: CraftPrefs.layersFloating = !CraftPrefs.layersFloating
                }
                FlipButton {
                    objectName: "timelineToggleButton"
                    implicitHeight: Math.round(40 * Access.targetScale)
                    icon: stage.timelineCollapsed ? "pullUp" : "chevronDown"
                    text: stage.timelineCollapsed ? qsTr("Abrir a timeline") : qsTr("Recolher a timeline")
                    onClicked: stage.toggleTimeline()
                }
                FlipButton {
                    objectName: "restoreTabsButton"
                    implicitHeight: Math.round(40 * Access.targetScale)
                    visible: workspace.tray.length > 0
                    icon: "expand"
                    text: qsTr("Abrir abas (%1)").arg(workspace.tray.length)
                    onClicked: workspace.restoreAll()
                }
                FlipButton {
                    objectName: "resetLayoutButton"
                    implicitHeight: Math.round(40 * Access.targetScale)
                    icon: "restore"
                    text: qsTr("Restaurar organização")
                    onClicked: { CraftPrefs.layersFloating = false; workspace.resetLayout(); root.closeRequested() }
                }
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("Janelas: puxe pela aba para mover, pela alça do canto para mudar o tamanho; dois toques na aba recolhem. Atalhos: Ctrl+1 a Ctrl+4 (modos), Ctrl+J (timeline).")
                font.pixelSize: Math.round(11 * Access.textScale)
                color: root.theme.inkSoft
            }
        }
    }
}
