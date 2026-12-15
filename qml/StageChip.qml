import QtQuick
import FlipPad 1.0

// Etiqueta translúcida sobre o Stage (timecode, contador de quadros, zoom), no estilo do contador do Flipnote.
Item { // dez/2026: etiqueta de papel (era um retângulo cinza genérico por cima do Stage)
    id: root
    property alias text: label.text
    property bool monospace: false
    property color color: "#F2FFFDF7" // papel; avisos usam outra cor (o texto clareia sozinho em papel escuro)
    implicitWidth: label.implicitWidth + 22
    implicitHeight: 30
    PaperCard {
        anchors.fill: parent
        radius: 9
        color: root.color
        edgeColor: "#231F20"
        edgeWidth: 1.4
        wobble: 0.5
        shadow: 1.5
        seedKey: "etiqueta"
    }
    Text {
        id: label
        anchors.centerIn: parent
        color: root.color.r * 0.299 + root.color.g * 0.587 + root.color.b * 0.114 < 0.6 ? "white" : "#2A2F45"
        font.pixelSize: 15
        font.bold: true
        font.family: root.monospace ? "DejaVu Sans Mono" : ""
    }
}
