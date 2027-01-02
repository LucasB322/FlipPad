import QtQuick
import PaperCraft 1.0

// Controle deslizante compacto (Área de Áudio), um rasgo no papel com a alça de cartolina: o valor vem de fora (binding) e cada movimento avisa `moved(valor,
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
    implicitHeight: Math.round(32 + (Access.textScale - 1) * 12)
    activeFocusOnTab: true
    Accessible.role: Accessible.Slider
    Accessible.name: s.text
    Accessible.focusable: true
    Accessible.onIncreaseAction: s.nudge(1)
    Accessible.onDecreaseAction: s.nudge(-1)
    function nudge(way) {
        s.moved(Math.max(s.from, Math.min(s.to, s.value + way * (s.to - s.from) / 20)), false)
    }
    readonly property real position: to > from ? Math.max(0, Math.min(1, (value - from) / (to - from))) : 0

    Text { Accessible.ignored: true; x: 0; y: 0; text: s.text; font.pixelSize: Math.round(10 * Access.textScale); color: s.theme.inkSoft }
    CraftSurface {
        id: track
        x: 0
        y: s.height - 16
        width: s.width
        height: 10
        material: "cartolina"
        color: s.theme.tan
        floorColor: s.theme.tanDark
        thickness: 0
        shadow: 0
        radius: 5
        recess: 2
        rim: 2
    }
    Rectangle { x: 2; y: track.y + 2.5; width: Math.max(0, track.width * s.position - 2); height: 5; radius: 2.5; color: s.theme.blue }
    Slab {
        x: track.width * s.position - width / 2
        y: track.y + track.height / 2 - height / 2
        width: 17
        height: 17
        color: s.theme.paper
        sideColor: s.theme.cardWall
        accent: s.theme.blueDark
        accentWidth: 1.4
        thickness: 3
        radius: 6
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
