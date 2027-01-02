import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// Uma aba das Configurações: uma etiqueta de cartolina com a figura e o nome da categoria. A aberta avança sobre a folha e
// clareia; as outras ficam para trás, na cor delas. Sem lugar para o nome (tela estreita), só a figura; o nome da categoria
// aberta está no título da folha.
Item {
    id: root
    property string title: ""
    property string art: ""
    property color tint: "#CFE0F2"
    property bool current: false
    property bool named: true      // com o nome ao lado
    readonly property bool keyboardStart: root.current // as Configurações abrem com o foco na aba aberta
    property bool below: false     // o nome embaixo da figura (tela estreita com "Nomes nos ícones")
    readonly property Theme theme: Theme {}
    signal chosen()
    readonly property real nameSpace: Math.round(root.theme.textCaption * 2.35) // duas linhas do nome, embaixo da figura
    implicitHeight: root.below ? 58 + root.nameSpace : Math.round(52 * Access.targetScale)
    implicitWidth: 58

    activeFocusOnTab: true
    Accessible.role: Accessible.PageTab
    Accessible.name: root.title
    Accessible.checkable: true
    Accessible.checked: root.current
    Accessible.selectable: true
    Accessible.selected: root.current
    Accessible.focusable: true
    Accessible.onPressAction: root.press()
    function press() {
        if (root.current)
            return
        Sounds.play("rascunho")
        root.chosen()
    }

    Slab {
        anchors.fill: parent
        color: root.current ? root.theme.paper : (root.theme.contrast ? root.theme.panel : Qt.tint(root.tint, area.containsMouse ? "#40FFFFFF" : "#00FFFFFF"))
        sideColor: root.current ? root.theme.cardWall : (root.theme.contrast ? root.theme.cardWall : Qt.darker(root.tint, 1.38))
        accent: root.current ? root.theme.actionWall : "transparent"
        accentWidth: root.current ? (Access.strongOutlines ? 3 : 1.8) : 0
        thickness: 5
        radius: 10
        press: area.pressed ? 1 : (root.current ? 0 : 0.35)
        elevation: root.current ? 3 : 0
        Behavior on press { enabled: !gestures.reduceMotion; NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
        ArtItem {
            id: figure
            x: root.named && !root.below ? 8 : (parent.width - width) / 2
            y: root.below ? 5 : (parent.height - height) / 2
            width: Math.min(root.below ? 42 : parent.height - 10, 44)
            height: width
            source: root.art
        }
        Text {
            Accessible.ignored: true
            id: caption
            visible: root.named
            x: root.below ? 2 : figure.x + figure.width + 8
            width: root.below ? parent.width - 4 : parent.width - x - 6
            y: root.below ? figure.y + figure.height + 2 : 3
            height: root.below ? root.nameSpace : parent.height - 6
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: root.below ? Text.AlignHCenter : Text.AlignLeft
            fontSizeMode: Text.Fit // um nome comprido (outros idiomas) diminui um pouco em vez de quebrar no meio
            minimumPixelSize: 9
            text: root.title
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
            lineHeight: 0.92
            font.pixelSize: root.below ? root.theme.textCaption : root.theme.textBody
            font.weight: root.current ? Font.Bold : Font.DemiBold
            font.underline: root.current && root.theme.contrast
            color: root.current || root.theme.contrast ? root.theme.ink : "#2E2A24"
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.press()
    }
}
