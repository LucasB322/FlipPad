import QtQuick

// Campo de texto curto da janela de exportação (números em px/ms ou texto livre). Confirma ao sair do campo ou com Enter.
Rectangle {
    id: root
    property string text: ""
    property string suffix: ""
    property bool numeric: true
    property int minimum: 0
    property int maximum: 99999
    property string placeholder: ""
    property string title: "" // o nome falado (leitor de tela)
    readonly property bool typing: input.activeFocus
    readonly property Theme theme: Theme {}
    signal committed(string value)

    implicitWidth: numeric ? 92 : 220
    implicitHeight: 34
    radius: 8
    color: "white"
    border.width: input.activeFocus ? 2 : 1
    border.color: input.activeFocus ? theme.blue : theme.panelEdge
    opacity: enabled ? 1 : 0.45

    TextInput {
        id: input
        Accessible.role: Accessible.EditableText
        Accessible.name: (root.title !== "" ? root.title : root.placeholder) + (root.suffix !== "" ? " (" + root.suffix.trim() + ")" : "")
        anchors.left: parent.left
        anchors.right: unit.left
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 8
        anchors.rightMargin: 4
        text: root.text
        clip: true
        font.pixelSize: 14
        color: root.theme.ink
        selectByMouse: true
        validator: root.numeric ? range : null
        inputMethodHints: root.numeric ? Qt.ImhDigitsOnly : Qt.ImhNone
        onEditingFinished: root.committed(text)
        Keys.onEscapePressed: { text = root.text; focus = false }
        IntValidator { id: range; bottom: 0; top: root.maximum }
        Text {
            visible: input.text === "" && !input.activeFocus
            text: root.placeholder
            font.pixelSize: 13
            color: root.theme.inkSoft
        }
    }
    Text {
        id: unit
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        text: root.suffix
        font.pixelSize: 12
        color: root.theme.inkSoft
    }
}
