import QtQuick

// Controle deslizante simples (0..1). O valor vem de fora; `moved` informa o novo valor
// durante o arraste e `released` avisa quando o arraste termina.
Item {
    id: root
    property real value: 1.0
    property string title: "" // o nome falado (leitor de tela)
    Accessible.role: Accessible.Slider
    Accessible.name: root.title
    readonly property Theme theme: Theme {}
    signal moved(real value)
    signal released()

    implicitHeight: 30
    implicitWidth: 160

    Rectangle {
        id: track
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: 10
        radius: 5
        color: root.theme.creamDark
        border.width: 1
        border.color: root.theme.panelEdge
    }
    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: handle.x + handle.width / 2
        height: 10
        radius: 5
        color: root.theme.blue
    }
    Rectangle {
        id: handle
        anchors.verticalCenter: parent.verticalCenter
        width: 24
        height: 24
        radius: 12
        x: (root.width - width) * Math.max(0, Math.min(1, root.value))
        color: "white"
        border.width: 3
        border.color: root.theme.blue
        scale: area.pressed ? 1.2 : 1.0
        Behavior on scale { enabled: !gestures.reduceMotion; NumberAnimation { duration: 150; easing.type: Easing.OutBack } }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        function update(x) {
            var span = root.width - handle.width
            root.moved(span > 0 ? Math.max(0, Math.min(1, (x - handle.width / 2) / span)) : 0)
        }
        onPressed: function (mouse) { update(mouse.x) }
        onPositionChanged: function (mouse) { if (pressed) update(mouse.x) }
        onReleased: root.released()
    }
}
