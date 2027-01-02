import QtQuick
import PaperCraft 1.0

// Um cartão de papel com um grupo de opções e, se houver, a etiqueta com o nome do grupo.
Item {
    id: root
    default property alias content: column.data
    property string title: ""
    property real gap: 2
    readonly property Theme theme: Theme {}
    width: parent ? parent.width : 320
    implicitHeight: column.implicitHeight + (label.visible ? label.height + 8 : 0) + 24
    height: implicitHeight
    Slab {
        anchors.fill: parent
        color: root.theme.paper
        sideColor: root.theme.cardWall
        thickness: 4
        radius: 12
        roughness: 0.4
    }
    Rectangle { // a etiqueta colada no canto
        id: label
        visible: root.title !== ""
        x: 12
        y: 10
        width: Math.min(parent.width - 24, labelText.implicitWidth + 18)
        height: labelText.implicitHeight + 6
        radius: 4
        color: root.theme.blueSoft
        border.width: root.theme.contrast ? 1.5 : 0
        border.color: root.theme.ink
        Text {
            id: labelText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, root.width - 42)
            elide: Text.ElideRight
            text: root.title
            font.pixelSize: root.theme.textTool
            font.bold: true
            color: root.theme.blueDark
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
    }
    Column {
        id: column
        x: 10
        y: (label.visible ? label.y + label.height + 6 : 10)
        width: parent.width - 21
        spacing: Math.round(root.gap * Access.gap)
    }
}
