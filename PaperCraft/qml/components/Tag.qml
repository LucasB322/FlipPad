import QtQuick
import PaperCraft 1.0

// Um rótulo pequeno: tira de papel creme com letras escuras, colada no fundo das bandejas (o texto direto no papelão
// escuro teria pouco contraste).
Rectangle {
    id: root
    property alias text: caption.text
    property int pixelSize: 10
    implicitWidth: caption.implicitWidth + 10
    implicitHeight: caption.implicitHeight + 3
    radius: 2.5
    color: "#F7EEDB"
    border.width: 1
    border.color: "#40503A1C"
    Text {
        id: caption
        Accessible.role: Accessible.StaticText
        Accessible.name: text
        anchors.centerIn: parent
        font.pixelSize: Math.round((root.pixelSize) * Access.textScale)
        font.weight: Font.DemiBold
        color: "#5A4A36"
    }
}
