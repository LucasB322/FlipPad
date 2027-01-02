import QtQuick
import PaperCraft 1.0

// Campo de texto (PaperCraft): um vão raso na cartolina com a folha no fundo; o texto em tinta e uma dica quando vazio.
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
    implicitHeight: Math.round(44 * Math.max(Access.targetScale, 0.4 + 0.6 * Access.textScale))

    CraftSurface { // um vão raso na cartolina, com a folha no fundo
        anchors.fill: parent
        material: "cartolina"
        color: input.activeFocus ? root.theme.blueSoft : root.theme.tan
        floorColor: root.theme.night ? root.theme.creamDark : "#FFFDF6"
        thickness: 0
        shadow: 0
        radius: 11
        recess: 3
        rim: 3.5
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
        Accessible.role: Accessible.EditableText
        Accessible.name: root.label !== "" ? root.label : root.placeholder
        anchors.left: lead.visible ? lead.right : parent.left
        anchors.leftMargin: lead.visible ? 8 : 12
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        font.pixelSize: Math.round(16 * Access.textScale)
        color: root.theme.ink
        selectByMouse: true
        clip: true
        onAccepted: root.accepted()
        Text {
            Accessible.ignored: true
            anchors.fill: parent
            visible: input.text === "" && !input.activeFocus
            text: root.placeholder
            font.pixelSize: Math.round(16 * Access.textScale)
            color: root.theme.inkSoft
            elide: Text.ElideRight
        }
    }
    TapHandler { onTapped: input.forceActiveFocus() }
}
