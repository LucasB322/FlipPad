import QtQuick
import PaperCraft 1.0

// Controle deslizante simples (0..1): um rasgo no papel e uma alça de cartolina. O valor vem de fora; `moved` informa o
// novo valor durante o arraste e `released` avisa quando o arraste termina.
Item {
    id: root
    property real value: 1.0
    property string title: ""  // o nome falado (e o que o teclado muda: 5% por passo)
    readonly property Theme theme: Theme {}
    signal moved(real value)
    signal released()

    implicitHeight: Math.round(30 * Access.targetScale)
    implicitWidth: 160
    activeFocusOnTab: true
    Accessible.role: Accessible.Slider
    Accessible.name: root.title !== "" ? root.title + ", " + Math.round(root.value * 100) + "%" : Math.round(root.value * 100) + "%"
    Accessible.focusable: true
    Accessible.onIncreaseAction: root.nudge(0.05)
    Accessible.onDecreaseAction: root.nudge(-0.05)
    function nudge(by) {
        root.moved(Math.max(0, Math.min(1, root.value + by)))
        root.released()
    }

    CraftSurface {
        id: track
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: 13
        material: "cartolina"
        color: root.theme.tan
        floorColor: root.theme.tanDark
        thickness: 0
        shadow: 0
        radius: 6
        recess: 2.4
        rim: 2.4
    }
    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        x: 3
        width: Math.max(0, handle.x + handle.width / 2 - 3)
        height: 7
        radius: 3.5
        color: root.theme.blue
    }
    Slab {
        id: handle
        anchors.verticalCenter: parent.verticalCenter
        width: 24 * Access.targetScale
        height: 24 * Access.targetScale
        x: (root.width - width) * Math.max(0, Math.min(1, root.value))
        color: "#FFFCF5"
        sideColor: root.theme.cardWall
        accent: root.theme.blue
        accentWidth: 1.6
        thickness: 4
        radius: 8
        press: area.pressed ? 0.7 : 0
        Behavior on press { enabled: !gestures.reduceMotion; NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        anchors.topMargin: -Access.touchMargin
        anchors.bottomMargin: -Access.touchMargin
        preventStealing: true
        function update(x) {
            var span = root.width - handle.width
            root.moved(span > 0 ? Math.max(0, Math.min(1, (x - handle.width / 2) / span)) : 0)
        }
        onPressed: function (mouse) { update(mouse.x) }
        onPositionChanged: function (mouse) { if (pressed) update(mouse.x) }
        onReleased: root.released()
    }
}
