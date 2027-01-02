import QtQuick
import QtQuick.Shapes
import FlipPad 1.0

// Controle deslizante ligado a um SliderControl (C++), que guarda o valor e faz as contas. Aceita:
//   - toque direto: tocar em qualquer ponto leva o valor para lá;      - arraste contínuo;
//   - ajuste fino: segurar parado (toque longo) ou clicar com o botão direito (trava/destrava) — o arraste anda 1/10;
//   - roda do mouse: um passo por "clique" da roda;                     - o valor aparece em número o tempo todo.
// `vertical`: o valor cresce para cima (painel lateral). Funciona com mouse, dedo e caneta (o Qt converte em mouse).
// Ateliê (V.3 redesign): `instrument` desenha o trilho como um instrumento — "tamanho" é uma pincelada que engrossa,
// "opacidade" é um tubo de vidro com a tinta atual (sobre o xadrez da transparência); sem ele, um sulco no papel.
Item {
    id: root
    property QtObject control: null
    property bool vertical: false
    property bool compact: false // sem o rótulo (só o número)
    property string instrument: ""  // "", "tamanho" ou "opacidade"
    property color inkColor: root.theme.ink
    readonly property Theme theme: Theme {}
    readonly property real position: control ? control.position : 0

    implicitWidth: vertical ? 62 : 180
    implicitHeight: vertical ? 180 : (compact ? 36 : 50)

    Text {
        id: caption
        visible: !root.compact
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: root.vertical ? parent.right : number.left
        horizontalAlignment: root.vertical ? Text.AlignHCenter : Text.AlignLeft
        text: root.control ? root.control.label : ""
        elide: Text.ElideRight
        font.pixelSize: root.vertical ? 10 : 11
        font.bold: true
        color: root.theme.inkSoft
    }
    Text {
        id: number
        objectName: "valueText"
        anchors.top: root.vertical && !root.compact ? caption.bottom : parent.top
        anchors.right: parent.right
        anchors.left: root.vertical ? parent.left : undefined
        horizontalAlignment: root.vertical ? Text.AlignHCenter : Text.AlignRight
        text: root.control ? root.control.text : ""
        font.pixelSize: 13
        font.bold: true
        color: root.control && root.control.fine ? root.theme.orange : root.theme.ink
    }

    Item {
        id: track
        objectName: "track"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.top: root.vertical ? number.bottom : undefined
        anchors.topMargin: 6
        height: root.vertical ? undefined : 26

        Rectangle { // trilho: sulco no papel (instrumento padrão)
            visible: root.instrument === ""
            anchors.centerIn: parent
            width: root.vertical ? 12 : parent.width
            height: root.vertical ? parent.height : 12
            radius: 6
            color: root.theme.tan // um sulco no papel
            border.width: 1
            border.color: root.control && root.control.fineLocked ? root.theme.orange : root.theme.tanDark
            Rectangle { // a sombra de dentro do sulco (em cima)
                x: 2; y: 1; width: parent.width - 4; height: 3; radius: 2
                color: "#1F5A3A1C"
                visible: !root.vertical
            }
        }
        Rectangle { // parte preenchida
            visible: root.instrument === ""
            x: root.vertical ? (parent.width - width) / 2 : 0
            y: root.vertical ? parent.height - height : (parent.height - height) / 2
            width: root.vertical ? 12 : handle.x + handle.width / 2
            height: root.vertical ? parent.height - handle.y - handle.height / 2 : 12
            radius: 6
            color: root.control && root.control.fine ? root.theme.orange : root.theme.blue
        }
        Shape { // "tamanho": uma pincelada que engrossa no sentido do valor; a parte até a alça fica em tinta
            id: taper
            visible: root.instrument === "tamanho"
            anchors.fill: parent
            readonly property real thin: 2
            readonly property real thick: 18
            readonly property real c: root.vertical ? width / 2 : height / 2
            readonly property real len: root.vertical ? height : width
            ShapePath {
                fillColor: "#D7B68A" // uma régua de madeira clara afinando (como na referência)
                strokeColor: root.control && root.control.fineLocked ? root.theme.orange : "#B08B60"
                strokeWidth: 1
                joinStyle: ShapePath.RoundJoin
                startX: root.vertical ? taper.c - taper.thin / 2 : 0
                startY: root.vertical ? taper.len : taper.c - taper.thin / 2
                PathLine { x: root.vertical ? taper.c + taper.thin / 2 : 0; y: root.vertical ? taper.len : taper.c + taper.thin / 2 }
                PathLine { x: root.vertical ? taper.c + taper.thick / 2 : taper.len; y: root.vertical ? 0 : taper.c + taper.thick / 2 }
                PathLine { x: root.vertical ? taper.c - taper.thick / 2 : taper.len; y: root.vertical ? 0 : taper.c - taper.thick / 2 }
                PathLine { x: root.vertical ? taper.c - taper.thin / 2 : 0; y: root.vertical ? taper.len : taper.c - taper.thin / 2 }
            }
            ShapePath { // a tinta até a alça
                readonly property real f: root.position
                readonly property real w: taper.thin + (taper.thick - taper.thin) * f
                fillColor: root.control && root.control.fine ? root.theme.orange : root.inkColor
                strokeColor: "transparent"
                startX: root.vertical ? taper.c - taper.thin / 2 : 0
                startY: root.vertical ? taper.len : taper.c - taper.thin / 2
                PathLine { x: root.vertical ? taper.c + taper.thin / 2 : 0; y: root.vertical ? taper.len : taper.c + taper.thin / 2 }
                PathLine { x: root.vertical ? taper.c + parent.w / 2 : taper.len * parent.f; y: root.vertical ? taper.len * (1 - parent.f) : taper.c + parent.w / 2 }
                PathLine { x: root.vertical ? taper.c - parent.w / 2 : taper.len * parent.f; y: root.vertical ? taper.len * (1 - parent.f) : taper.c - parent.w / 2 }
                PathLine { x: root.vertical ? taper.c - taper.thin / 2 : 0; y: root.vertical ? taper.len : taper.c - taper.thin / 2 }
            }
        }
        Item { // "opacidade": tubo de vidro com a tinta, do transparente (xadrez) ao cheio
            visible: root.instrument === "opacidade"
            anchors.centerIn: parent
            width: root.vertical ? 16 : parent.width
            height: root.vertical ? parent.height : 16
            PaperCard { anchors.fill: parent; radius: 8; texture: "xadrez"; color: "#FFFFFF"; color2: "#E3DACB"; edgeWidth: 0; shadow: 0; wobble: 0 }
            Rectangle {
                anchors.fill: parent
                anchors.margins: 1
                radius: 7
                gradient: Gradient {
                    orientation: root.vertical ? Gradient.Vertical : Gradient.Horizontal
                    GradientStop { position: 0; color: root.vertical ? Qt.rgba(root.inkColor.r, root.inkColor.g, root.inkColor.b, 1) : Qt.rgba(root.inkColor.r, root.inkColor.g, root.inkColor.b, 0) }
                    GradientStop { position: 1; color: root.vertical ? Qt.rgba(root.inkColor.r, root.inkColor.g, root.inkColor.b, 0) : Qt.rgba(root.inkColor.r, root.inkColor.g, root.inkColor.b, 1) }
                }
            }
            Rectangle { // contorno e reflexo do vidro
                anchors.fill: parent
                radius: 8
                color: "transparent"
                border.width: 1.5
                border.color: root.control && root.control.fineLocked ? root.theme.orange : root.theme.pencil
                Rectangle {
                    x: root.vertical ? 3 : 6
                    y: root.vertical ? 6 : 3
                    width: root.vertical ? 3 : parent.width - 12
                    height: root.vertical ? parent.height - 12 : 3
                    radius: 1.5
                    color: "white"
                    opacity: 0.55
                }
            }
        }
        Rectangle { // a sombrinha da alça (ela é um disco de papel por cima do trilho)
            x: handle.x + 0.5
            y: handle.y + 2
            width: handle.width
            height: handle.height
            radius: width / 2
            color: "#335A3A1C"
            scale: handle.scale
        }
        Rectangle {
            id: handle
            width: 26
            height: 26
            radius: 13
            x: root.vertical ? (parent.width - width) / 2 : (parent.width - width) * root.position
            y: root.vertical ? (parent.height - height) * (1 - root.position) : (parent.height - height) / 2
            color: "#FFFCF5"
            border.width: 2.2
            border.color: root.control && root.control.fine ? root.theme.orange : root.theme.blue
            scale: area.pressed ? 1.15 : 1.0
            Behavior on scale { enabled: !gestures.reduceMotion; NumberAnimation { duration: 150; easing.type: Easing.OutBack } }
            Rectangle { // amostra do valor: o tamanho da ponta ou a tinta com a opacidade escolhida
                visible: root.instrument !== ""
                anchors.centerIn: parent
                width: root.instrument === "tamanho" ? 4 + 12 * root.position : 14
                height: width
                radius: width / 2
                color: root.inkColor
                opacity: root.instrument === "opacidade" ? Math.max(0.08, root.position) : 1
            }
        }
        MouseArea {
            id: area
            anchors.fill: parent
            anchors.margins: -6
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            preventStealing: true
            pressAndHoldInterval: 450
            // posição do ponteiro ao longo do trilho (0..1 descontando a alça; fora disso vale no ajuste fino). Calculada
            // dentro de cada sinal, sem uma propriedade ligada a mouseX/mouseY (essa ligação vazava no Qt 6.4 — ASan).
            onPressed: (pressedButtons & Qt.RightButton) ? root.control.toggleFineLock()
                : root.control.press(root.vertical ? 1 - (mouseY - 19) / Math.max(1, track.height - 26) : (mouseX - 19) / Math.max(1, track.width - 26))
            onPositionChanged: if (pressed && (pressedButtons & Qt.LeftButton))
                root.control.moveTo(root.vertical ? 1 - (mouseY - 19) / Math.max(1, track.height - 26) : (mouseX - 19) / Math.max(1, track.width - 26))
            onReleased: if (root.control.dragging) root.control.release()
            onCanceled: if (root.control.dragging) root.control.release()
            onPressAndHold: if (pressedButtons & Qt.LeftButton) root.control.beginFine()
        }
        WheelHandler {
            id: wheel
            target: null
            property real last: 0
            onRotationChanged: { root.control.step(rotation > last ? 1 : -1); last = rotation }
        }
    }
}
