import QtQuick
import FlipPad 1.0

// Campo de número inteiro (Área de Áudio: quadro e ajuste fino em ms). Enter ou sair do campo confirma.
Rectangle {
    id: f
    readonly property Theme theme: Theme {}
    property int value: 0
    property int minimum: 0
    property int maximum: 100000
    property string suffix: ""
    property string title: "" // o nome falado (leitor de tela)
    signal committed(int value)
    implicitWidth: input.contentWidth + unit.implicitWidth + 22
    width: Math.max(56, implicitWidth)
    height: 28
    radius: 6
    color: f.theme.cream
    border.width: 1
    border.color: input.activeFocus ? f.theme.blue : f.theme.panelEdge
    TextInput {
        id: input
        Accessible.role: Accessible.EditableText
        Accessible.name: f.title + (f.suffix !== "" ? " (" + f.suffix.trim() + ")" : "")
        x: 6
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(30, contentWidth)
        text: String(f.value)
        font.pixelSize: 13
        color: f.theme.ink
        validator: IntValidator { bottom: f.minimum; top: f.maximum }
        inputMethodHints: Qt.ImhFormattedNumbersOnly
        onEditingFinished: {
            const v = Math.max(f.minimum, Math.min(f.maximum, parseInt(text)))
            if (!isNaN(v) && v !== f.value) f.committed(v)
            text = Qt.binding(() => String(f.value))
        }
    }
    Text { id: unit; anchors.left: input.right; anchors.verticalCenter: parent.verticalCenter; text: f.suffix; font.pixelSize: 12; color: f.theme.inkSoft }
}
