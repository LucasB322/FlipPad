import QtQuick
import FlipPad 1.0

// Botão FÍSICO de cartolina (protótipo 3D, dez/2026): tem espessura (a parede aparece embaixo), o ícone é um recorte
// colado por cima, sobe um pouco sob o ponteiro e AFUNDA quando apertado — a parede encolhe e a sombra encosta.
// `demoPress` >= 0 força o aperto (a demonstração gravada); -1 = o dedo manda.
CraftBox {
    id: btn
    property string icon: ""
    property string text: ""
    property color iconColor: "#2E5283"
    property color textColor: "#3A3128"
    property bool active: false
    property bool primary: false
    property real iconSize: Math.round(Math.min(width, height) * (text !== "" ? 0.42 : 0.52))
    property real demoPress: -1
    property real fontSize: 14
    readonly property bool down: tap.pressed
    signal clicked()

    material: "cartolina"
    color: primary ? "#3E7BC0" : (active ? "#D3E4F5" : "#FBF5E8")
    sideColor: primary ? "#2B5D97" : (active ? "#9DBDE0" : "#D9C9A8")
    thickness: Math.max(4, Math.min(9, Math.round(Math.min(width, height) / 5.2)))
    radius: Math.min(width, height) * 0.24
    elevation: hover.hovered && !down ? 2 : 0
    press: demoPress >= 0 ? demoPress : livePress

    property real livePress: down ? 1 : 0
    Behavior on livePress { NumberAnimation { duration: btn.down ? 70 : 240; easing.type: btn.down ? Easing.OutQuad : Easing.OutBack } }
    Behavior on elevation { NumberAnimation { duration: 140 } }

    Row {
        anchors.centerIn: parent
        spacing: 6
        CraftIcon {
            visible: btn.icon !== ""
            width: btn.iconSize + 6
            height: btn.iconSize + 6
            size: btn.iconSize
            name: btn.icon
            depth: btn.primary ? 1.6 : 1.3
            color: btn.primary ? "#FFFDF6" : (btn.active ? "#2F66A6" : btn.iconColor)
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            visible: btn.text !== ""
            text: btn.text
            font.pixelSize: btn.fontSize
            font.weight: Font.DemiBold
            color: btn.primary ? "#FFFDF6" : btn.textColor
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    HoverHandler { id: hover }
    TapHandler { id: tap; onTapped: btn.clicked() }
}
