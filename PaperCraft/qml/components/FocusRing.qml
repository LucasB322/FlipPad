import QtQuick
import PaperCraft 1.0

// O ANEL do teclado: um contorno grosso de duas cores (escuro por fora, claro por dentro), que aparece sobre qualquer papel. Só para
// quem está usando o teclado (Guide.navigating). Muda de lugar na hora: um anel que voa pela tela atrapalha quem amplia a tela.
Item {
    id: root
    readonly property rect at: Guide.ring
    readonly property real pad: 4
    objectName: "focusRing"
    visible: Guide.navigating && at.width > 0
    x: at.x - pad
    y: at.y - pad
    width: at.width + 2 * pad
    height: at.height + 2 * pad
    Rectangle { anchors.fill: parent; anchors.margins: -3; radius: 13; color: "transparent"; border.width: 3; border.color: "#10131C" }
    Rectangle { anchors.fill: parent; radius: 10; color: "transparent"; border.width: 3; border.color: "#FFD84A" }
}
