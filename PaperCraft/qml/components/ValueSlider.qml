import QtQuick
import PaperCraft 1.0

// Controle deslizante ligado a um SliderControl (C++), que guarda o valor e faz as contas. Aceita:
//   - toque direto: tocar em qualquer ponto leva o valor para lá;      - arraste contínuo;
//   - ajuste fino: segurar parado (toque longo) ou clicar com o botão direito (trava/destrava) — o arraste anda 1/10;
//   - roda do mouse: um passo por "clique" da roda;                     - o valor aparece em número o tempo todo.
// `vertical`: o valor cresce para cima (painel lateral). Funciona com mouse, dedo e caneta (o Qt converte em mouse).
// PaperCraft: o trilho é um RASGO no papel (a mesma bandeja das peças, em miniatura) e a alça, um botão de cartolina que
// afunda ao ser segurado. `instrument` mostra o que o valor faz: "tamanho" é uma régua que engrossa, "opacidade" é a tinta
// atual sobre o xadrez da transparência.
Item {
    id: root
    property QtObject control: null
    property bool vertical: false
    property bool compact: false // sem o rótulo (só o número)
    property bool inline: false  // deitada numa linha só: a régua e o número ao lado (painéis baixos)
    property string instrument: ""  // "", "tamanho" ou "opacidade"
    property color inkColor: root.theme.ink
    readonly property Theme theme: Theme {}
    readonly property real position: control ? control.position : 0

    implicitWidth: vertical ? 62 : 180
    implicitHeight: (vertical ? 180 : (inline ? 28 : (compact ? 36 : 50)))
                    + (vertical ? 0 : Math.round((Access.textScale - 1) * (inline ? 6 : 22))) + (vertical || !Access.bigTargets ? 0 : 6)
    activeFocusOnTab: true
    Accessible.role: Accessible.Slider
    Accessible.name: root.control ? root.control.label + ", " + root.control.text : ""
    Accessible.focusable: true
    Accessible.onIncreaseAction: root.nudge(1)
    Accessible.onDecreaseAction: root.nudge(-1)
    function nudge(way) { if (root.control) root.control.step(way) }
    function press(way) { root.nudge(way); if (root.control) Announce.say(root.control.label + ", " + root.control.text, "valor") } // pelos botões: quem não vê ouve o valor novo

    Text {
        id: caption
        Accessible.ignored: true
        visible: !root.compact && !root.inline
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: root.vertical ? parent.right : number.left
        anchors.leftMargin: root.vertical ? -7 : 0 // em pé há folga dos lados, e alguns idiomas têm palavras compridas
        anchors.rightMargin: anchors.leftMargin
        horizontalAlignment: root.vertical ? Text.AlignHCenter : Text.AlignLeft
        text: root.control ? root.control.label : ""
        elide: Text.ElideRight
        fontSizeMode: Text.HorizontalFit // com letras maiores, encolhe até caber antes de cortar
        minimumPixelSize: 8 // ("Непрозрачность")
        font.pixelSize: Math.round((root.vertical ? 10 : 11) * Access.textScale)
        font.bold: true
        color: root.theme.inkSoft
    }
    Text {
        id: number
        objectName: "valueText"
        Accessible.ignored: true
        anchors.top: root.vertical && !root.compact ? caption.bottom : parent.top
        anchors.topMargin: root.inline ? 5 : 0
        anchors.right: parent.right
        anchors.left: root.vertical || root.keysOnly ? parent.left : undefined
        horizontalAlignment: root.vertical || root.keysOnly ? Text.AlignHCenter : Text.AlignRight
        text: root.control ? root.control.text : ""
        font.pixelSize: Math.round(13 * Access.textScale)
        font.bold: true
        color: root.control && root.control.fine ? root.theme.orange : root.theme.ink
    }

    // "Botões no lugar de arrastar" (Configurações > Acessibilidade > Mobilidade): menos e mais nas pontas da régua
    readonly property bool stepped: Access.stepButtons && (root.vertical ? root.height > 150 : root.width > 130)
    readonly property real stepSide: Math.round(30 * Access.targetScale)
    // deitada e estreita demais para um trilho útil entre os botões: fica "menos, número, mais"
    readonly property bool keysOnly: root.stepped && root.inline && root.width - 2 * (root.stepSide + 4) - Math.round(54 * Access.textScale) < 70
    FlipButton {
        objectName: "valueMinus"
        visible: root.stepped
        x: root.vertical ? (root.width - width) / 2 : 0
        y: root.vertical ? root.height - height : track.y + (track.height - height) / 2
        implicitWidth: root.stepSide; implicitHeight: root.stepSide; iconSize: 14; silent: true
        icon: "minus"
        label: root.control ? qsTr("%1: diminuir").arg(root.control.label) : ""
        onClicked: root.press(-1)
    }
    FlipButton {
        objectName: "valuePlus"
        visible: root.stepped
        x: root.vertical ? (root.width - width) / 2 : (root.keysOnly ? root.width - width : track.x + track.width + 4)
        y: root.vertical ? number.y + number.height + 4 : track.y + (track.height - height) / 2
        implicitWidth: root.stepSide; implicitHeight: root.stepSide; iconSize: 14; silent: true
        icon: "plus"
        label: root.control ? qsTr("%1: aumentar").arg(root.control.label) : ""
        onClicked: root.press(1)
    }

    Item {
        id: track
        objectName: "track"
        visible: !root.keysOnly
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.stepped && !root.vertical ? root.stepSide + 4 : 0
        anchors.rightMargin: (root.inline ? Math.round(54 * Access.textScale) : 0) + (root.stepped && !root.vertical ? root.stepSide + 4 : 0)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.stepped && root.vertical ? root.stepSide + 5 : 0
        anchors.top: root.vertical ? number.bottom : undefined
        anchors.topMargin: 6 + (root.stepped && root.vertical ? root.stepSide + 4 : 0)
        height: root.vertical ? undefined : (Access.bigTargets ? 32 : 26)

        CraftSurface { // trilho: um rasgo no papel (instrumento padrão)
            visible: root.instrument === ""
            anchors.centerIn: parent
            width: root.vertical ? 14 : parent.width
            height: root.vertical ? parent.height : 14
            material: "cartolina"
            color: root.control && root.control.fineLocked ? root.theme.orangeSoft : root.theme.tan
            thickness: 0
            shadow: 0
            radius: 7
            recess: 2.6
            rim: 2.5
            floorColor: root.theme.tanDark
        }
        Rectangle { // parte preenchida
            visible: root.instrument === ""
            x: root.vertical ? (parent.width - width) / 2 : 0
            y: root.vertical ? parent.height - height : (parent.height - height) / 2
            width: root.vertical ? 8 : handle.x + handle.width / 2
            height: root.vertical ? parent.height - handle.y - handle.height / 2 : 8
            radius: 4
            color: root.control && root.control.fine ? root.theme.orange : root.theme.blue
        }
        CraftWedge { // "tamanho": uma cunha de madeira que engrossa no sentido do valor; a parte até a alça fica em tinta
            visible: root.instrument === "tamanho"
            anchors.fill: parent
            vertical: root.vertical
            position: root.position
            ink: root.control && root.control.fine ? root.theme.orange : root.inkColor
            edge: root.control && root.control.fineLocked ? root.theme.orange : "#B08B60"
        }
        Item { // "opacidade": tubo de vidro com a tinta, do transparente (xadrez) ao cheio
            visible: root.instrument === "opacidade"
            anchors.centerIn: parent
            width: root.vertical ? 16 : parent.width
            height: root.vertical ? parent.height : 16
            CraftCard { anchors.fill: parent; radius: 8; texture: "xadrez"; color: "#FFFFFF"; color2: "#E3DACB"; edgeWidth: 0; shadow: 0; wobble: 0 }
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
        Slab { // a alça: um botão de cartolina (afunda enquanto é segurado)
            id: handle
            width: Access.bigTargets ? 32 : 26
            height: width
            x: root.vertical ? (parent.width - width) / 2 : (parent.width - width) * root.position
            y: root.vertical ? (parent.height - height) * (1 - root.position) : (parent.height - height) / 2
            material: "cartolina"
            color: root.theme.paper
            sideColor: root.theme.cardWall
            accent: root.control && root.control.fine ? root.theme.orange : root.theme.blue
            accentWidth: 1.8
            thickness: 4
            radius: 9
            press: area.pressed ? 0.7 : 0
            Behavior on press { enabled: !gestures.reduceMotion; NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
            Rectangle { // amostra do valor: o tamanho da ponta ou a tinta com a opacidade escolhida
                anchors.centerIn: parent
                width: root.instrument === "tamanho" ? 3 + 11 * root.position : (root.instrument === "opacidade" ? 13 : 9)
                height: root.instrument === "" ? 3 : width
                radius: height / 2
                color: root.instrument === "" ? (root.control && root.control.fine ? root.theme.orange : root.theme.blue) : root.inkColor
                opacity: root.instrument === "opacidade" ? Math.max(0.08, root.position) : 1
            }
        }
        MouseArea {
            id: area
            anchors.fill: parent
            anchors.margins: -6 - (Access.touchMargin > 0 ? 4 : 0)
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            preventStealing: true
            pressAndHoldInterval: 450
            // posição do ponteiro ao longo do trilho (0..1 descontando a alça; fora disso vale no ajuste fino). Calculada
            // dentro de cada sinal, sem uma propriedade ligada a mouseX/mouseY (essa ligação vazava no Qt 6.4 — ASan).
            onPressed: (pressedButtons & Qt.RightButton) ? root.control.toggleFineLock()
                : root.control.press(root.vertical ? 1 - (mouseY + area.anchors.margins - handle.height / 2) / Math.max(1, track.height - handle.height) : (mouseX + area.anchors.margins - handle.width / 2) / Math.max(1, track.width - handle.width))
            onPositionChanged: if (pressed && (pressedButtons & Qt.LeftButton))
                root.control.moveTo(root.vertical ? 1 - (mouseY + area.anchors.margins - handle.height / 2) / Math.max(1, track.height - handle.height) : (mouseX + area.anchors.margins - handle.width / 2) / Math.max(1, track.width - handle.width))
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
