import QtQuick
import FlipPad 1.0

// Controle deslizante compacto (Área de Áudio): o valor vem de fora (binding) e cada movimento avisa `moved(valor,
// arrastando)`; ao soltar, `released()` fecha o passo do histórico (o arraste inteiro vira UM passo).
Item {
    id: s
    readonly property Theme theme: Theme {}
    property real from: 0
    property real to: 1
    property real value: 0
    property string text: ""
    signal moved(real value, bool dragging)
    signal released()
    implicitWidth: 160
    implicitHeight: 32
    Accessible.role: Accessible.Slider
    Accessible.name: s.text
    readonly property real position: to > from ? Math.max(0, Math.min(1, (value - from) / (to - from))) : 0

    Text { x: 0; y: 0; text: s.text; font.pixelSize: 10; color: s.theme.inkSoft }
    Rectangle {
        id: track
        x: 0
        y: 18
        width: s.width
        height: 6
        radius: 3
        color: s.theme.creamDark
        Rectangle { width: track.width * s.position; height: parent.height; radius: 3; color: s.theme.blue }
    }
    Rectangle {
        x: track.width * s.position - width / 2
        y: track.y + track.height / 2 - height / 2
        width: 14
        height: 14
        radius: 7
        color: s.theme.paper
        border.width: 2
        border.color: s.theme.blueDark
    }
    MouseArea {
        anchors.fill: parent
        anchors.topMargin: 10
        preventStealing: true
        onPressed: (m) => s.moved(s.from + Math.max(0, Math.min(1, m.x / Math.max(1, s.width))) * (s.to - s.from), true)
        onPositionChanged: (m) => { if (pressed) s.moved(s.from + Math.max(0, Math.min(1, m.x / Math.max(1, s.width))) * (s.to - s.from), true) }
        onReleased: s.released()
        onWheel: (w) => { s.moved(Math.max(s.from, Math.min(s.to, s.value + (w.angleDelta.y > 0 ? 1 : -1) * (s.to - s.from) / 50)), false) }
    }
}
