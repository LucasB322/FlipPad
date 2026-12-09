import QtQuick

// Etiqueta translúcida sobre o Stage (timecode, contador de quadros, zoom), no estilo do contador do Flipnote.
Rectangle {
    id: root
    property alias text: label.text
    property bool monospace: false
    implicitWidth: label.implicitWidth + 20
    implicitHeight: 30
    radius: 8
    color: "#CC8C93A5"
    Text {
        id: label
        anchors.centerIn: parent
        color: "white"
        font.pixelSize: 15
        font.bold: true
        font.family: root.monospace ? "DejaVu Sans Mono" : ""
    }
}
