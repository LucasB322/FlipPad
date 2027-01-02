import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// Um valor de 0 a 100% (os volumes): a régua, o número e os botões de menos e mais (para quem não quer ou não pode arrastar).
Item {
    id: root
    property string title: ""
    property real value: 0
    property real step: 0.1
    readonly property int percent: Math.round(root.value * 100)
    readonly property Theme theme: Theme {}
    signal moved(real value)
    signal settled() // soltou, ou apertou um dos botões
    width: parent ? parent.width : 320
    implicitHeight: name.implicitHeight + 6 + Math.max(less.height, bar.height)
    height: implicitHeight
    opacity: enabled || (parent && !parent.enabled) ? 1 : 0.45
    function change(by) {
        root.moved(Math.max(0, Math.min(1, Math.round((root.value + by) * 100) / 100)))
        root.settled()
        Announce.say(root.title + ", " + root.percent + "%", "valor")
    }
    Text { id: name; Accessible.ignored: true; x: 6; text: root.title; font.pixelSize: root.theme.textBody; font.weight: Font.DemiBold; color: root.theme.ink }
    Text {
        Accessible.ignored: true
        objectName: root.objectName + "Text"
        anchors.right: parent.right
        anchors.rightMargin: 6
        text: root.percent + "%"
        font.pixelSize: root.theme.textBody
        font.bold: true
        color: root.theme.ink
    }
    FlipButton {
        id: less
        objectName: root.objectName + "Minus"
        anchors.left: parent.left
        anchors.leftMargin: 6
        anchors.bottom: parent.bottom
        implicitWidth: Math.round(38 * Access.targetScale)
        implicitHeight: Math.round(36 * Access.targetScale)
        icon: "minus"
        iconSize: 16
        silent: true
        label: qsTr("%1: diminuir").arg(root.title)
        enabled: root.value > 0
        onClicked: root.change(-root.step)
    }
    FlipSlider {
        id: bar
        objectName: root.objectName + "Slider"
        anchors.left: less.right
        anchors.right: more.left
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        anchors.verticalCenter: less.verticalCenter
        value: root.value
        title: root.title
        onMoved: (v) => root.moved(Math.round(v * 100) / 100)
        onReleased: root.settled()
    }
    FlipButton {
        id: more
        objectName: root.objectName + "Plus"
        anchors.right: parent.right
        anchors.rightMargin: 6
        anchors.bottom: parent.bottom
        implicitWidth: Math.round(38 * Access.targetScale)
        implicitHeight: Math.round(36 * Access.targetScale)
        icon: "plus"
        iconSize: 16
        silent: true
        label: qsTr("%1: aumentar").arg(root.title)
        enabled: root.value < 1
        onClicked: root.change(root.step)
    }
}
