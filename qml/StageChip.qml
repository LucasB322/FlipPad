import QtQuick
import FlipPad 1.0

// Etiqueta sobre o Stage (timecode, contador de quadros): papel pardo com letras claras, como nas imagens de referência
// (dez/2026). Outras cores (avisos) mantêm o texto legível sozinhas (claro em papel escuro, escuro em papel claro).
Item {
    id: root
    property alias text: label.text
    property bool monospace: false
    property color color: "#A99781" // papel pardo; avisos usam outra cor
    implicitWidth: label.implicitWidth + 22
    implicitHeight: 30
    PaperCard {
        anchors.fill: parent
        radius: 9
        color: root.color
        edgeColor: Qt.darker(root.color, 1.18)
        edgeWidth: 1.0
        wobble: 0
        shadow: 1.5
        thickness: 1.5
        seedKey: "etiqueta"
    }
    Text {
        id: label
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -1.5 // o centro da face (a espessura e a sombra ficam embaixo)
        color: root.color.r * 0.299 + root.color.g * 0.587 + root.color.b * 0.114 < 0.66 ? "#FFFDF6" : "#3A3128"
        font.pixelSize: 14
        font.weight: Font.DemiBold
        font.family: root.monospace ? "DejaVu Sans Mono" : ""
    }
}
