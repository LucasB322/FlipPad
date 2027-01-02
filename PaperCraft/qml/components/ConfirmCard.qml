import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// "Confirmar antes de excluir" (Configurações > Acessibilidade > Geral): a pergunta, com o que vai acontecer escrito no botão. O foco
// começa em Cancelar, e Esc cancela.
Item {
    id: root
    anchors.fill: parent
    readonly property Theme theme: Theme {}
    readonly property bool open: Access.question !== ""
    property string question: ""
    property string action: ""
    onOpenChanged: {
        if (!root.open)
            return
        root.question = Access.question
        root.action = Access.questionAction
        Announce.sayNow(root.question)
        Guide.focusOn(no)
    }
    Shortcut { sequences: ["Escape", "Back"]; enabled: root.open; onActivated: Access.answer(false) }
    MouseArea { anchors.fill: parent; visible: root.open; hoverEnabled: true; onClicked: Access.answer(false); onWheel: (wheel) => wheel.accepted = true; Rectangle { anchors.fill: parent; color: "#55301C08" } }
    Item {
        id: card
        objectName: "confirmCard"
        property bool keyboardScope: true
        anchors.centerIn: parent
        width: Math.min(root.width - 32, Math.round(340 * (0.6 + 0.4 * Access.textScale)))
        height: words.implicitHeight + 40
        Accessible.role: Accessible.AlertMessage
        Accessible.name: root.question
        Slab { anchors.fill: parent; color: root.theme.paper; sideColor: root.theme.cardWall; thickness: 8; radius: 14; elevation: 12 }
        Column {
            id: words
            x: 18
            y: 16
            width: parent.width - 36
            spacing: 14
            Text { width: parent.width; wrapMode: Text.Wrap; text: root.question; font.pixelSize: root.theme.textSubtitle; font.weight: Font.DemiBold; color: root.theme.ink }
            Flow {
                width: parent.width
                spacing: Math.round(10 * Access.gap)
                layoutDirection: Qt.RightToLeft
                FlipButton { objectName: "confirmYes"; implicitHeight: Math.round(44 * Access.targetScale); danger: true; icon: "trash"; iconSize: 18; text: root.action; onClicked: Access.answer(true) }
                FlipButton { id: no; objectName: "confirmNo"; implicitHeight: Math.round(44 * Access.targetScale); text: qsTr("Cancelar"); onClicked: Access.answer(false) }
            }
        }
    }
    PaperMotion { target: card; open: root.open; from: "center" }
}
