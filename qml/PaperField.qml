import QtQuick
import FlipPad 1.0

// Campo de texto do ateliê: uma tira de papel com borda a lápis, o texto em tinta e uma dica quando vazio.
Item {
    id: root
    property alias text: input.text
    property alias input: input
    property string placeholder: ""
    property string label: "" // o nome do campo para leitores de tela, quando a dica é só um exemplo
    property string icon: ""
    readonly property Theme theme: Theme {}
    signal accepted()
    implicitWidth: 240
    implicitHeight: 44

    PaperCard {
        anchors.fill: parent
        color: root.theme.paper
        edgeColor: input.activeFocus ? root.theme.blue : root.theme.panelEdge
        edgeWidth: input.activeFocus ? 2.2 : 1.6
        radius: 12
        shadow: 1
        seedKey: root.objectName + "campo"
    }
    FlipIcon {
        id: lead
        visible: root.icon !== ""
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        name: root.icon
        size: 20
        color: root.theme.inkSoft
    }
    TextInput {
        id: input
        anchors.left: lead.visible ? lead.right : parent.left
        anchors.leftMargin: lead.visible ? 8 : 12
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        font.pixelSize: 16
        color: root.theme.ink
        selectByMouse: true
        clip: true
        onAccepted: root.accepted()
        Text {
            anchors.fill: parent
            visible: input.text === "" && !input.activeFocus
            text: root.placeholder
            font.pixelSize: 16
            color: root.theme.inkSoft
            elide: Text.ElideRight
        }
    }
    TapHandler { onTapped: input.forceActiveFocus() }
}
