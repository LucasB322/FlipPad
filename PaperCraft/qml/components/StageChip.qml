import QtQuick
import PaperCraft 1.0

// Etiqueta sobre o Stage (timecode, contador de quadros, avisos): cartolina escura com letras claras, com espessura.
// Outras cores mantêm o texto legível sozinhas (claro em papel escuro, escuro em papel claro).
Item {
    id: root
    property alias text: label.text
    property bool monospace: false
    property bool small: false
    property color color: "#5B5148"
    property string label: "" // o que o leitor de tela diz (vazio: o próprio texto)
    Accessible.role: Accessible.StaticText
    Accessible.name: root.label !== "" ? root.label : root.text
    implicitWidth: label.implicitWidth + (small ? 16 : 24)
    implicitHeight: Math.round((small ? 30 : 32) * (0.5 + 0.5 * Access.textScale))
    Slab {
        id: card
        anchors.fill: parent
        radius: 7
        color: Qt.rgba(root.color.r, root.color.g, root.color.b, 1)
        sideColor: Qt.darker(Qt.rgba(root.color.r, root.color.g, root.color.b, 1), 1.4)
        thickness: 4
        elevation: 3
    }
    Text {
        id: label
        Accessible.ignored: true
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -card.wallY / 2 // o centro da face
        anchors.horizontalCenterOffset: -card.wallX / 2
        color: root.color.r * 0.299 + root.color.g * 0.587 + root.color.b * 0.114 < 0.66 ? "#FFFDF6" : "#3A3128"
        font.pixelSize: Math.round((root.small ? 11 : 14) * Access.textScale)
        font.weight: Font.DemiBold
        font.family: root.monospace ? "DejaVu Sans Mono" : ""
    }
}
