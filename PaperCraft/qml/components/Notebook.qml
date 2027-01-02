import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// O CADERNO DE ANIMAÇÃO (PaperCraft): a capa de papelão ondulado, a pilha de folhas (as bordas aparecem embaixo) e a
// espiral de arame. Só o objeto: a timeline é escrita na folha por quem usa, a partir de `contentTop`, dentro de
// `contentLeft` e `contentRight`, até `contentBottom`. À direita, divisórias de cartolina (`tabs`) saem de baixo da folha.
Item {
    id: root
    property bool compact: false
    property var tabs: []           // [{ id, title, color, active }]
    signal tabTapped(string id)
    readonly property Theme theme: Theme {}
    readonly property real rise: compact ? 9 : 11       // quanto o arame sobe acima da folha
    readonly property real side: compact ? 6 : 7
    readonly property real tabSpace: tabs.length > 0 ? 24 : 0
    readonly property real contentTop: rise + (compact ? 13 : 14)
    readonly property real contentLeft: side + 4
    readonly property real contentRight: side + 6 + tabSpace + cover.wallX
    readonly property real contentBottom: cover.wallY + side + sheet.wallY + 1

    Slab { // a capa
        id: cover
        x: 0
        y: root.rise + (root.compact ? 3 : 5)
        width: parent.width
        height: parent.height - y
        material: "papelao"
        color: root.theme.kraft
        sideColor: root.theme.kraftWall
        thickness: root.compact ? 7 : 9
        radius: root.compact ? 12 : 15
    }
    Repeater { // as divisórias (a folha cobre a base delas)
        model: root.tabs
        Item {
            id: divider
            required property var modelData
            required property int index
            objectName: "notebookTab_" + modelData.id
            readonly property string spokenName: modelData.title
            Accessible.role: Accessible.Button
            Accessible.name: spokenName
            Accessible.checkable: true
            Accessible.checked: modelData.active
            Accessible.focusable: true
            Accessible.onPressAction: divider.press()
            function press() { Sounds.play("rascunho"); root.tabTapped(divider.modelData.id) }
            x: sheet.x + sheet.surface.width - 14
            y: sheet.y + 18 + index * 56
            width: 42
            height: 50
            Slab {
                anchors.fill: parent
                color: divider.modelData.color
                thickness: 4
                radius: 8
                press: divider.modelData.active ? 0.45 : (tap.pressed ? 1 : 0)
                Behavior on press { enabled: !gestures.reduceMotion; NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
                Text {
                    Accessible.ignored: true
                    x: 24 - width / 2
                    anchors.verticalCenter: parent.verticalCenter
                    text: divider.modelData.title
                    rotation: 90
                    font.pixelSize: Math.round(11 * Math.min(1.25, Access.textScale))
                    font.weight: Font.DemiBold
                    color: "#4A3B28"
                }
            }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
            TapHandler { id: tap; onTapped: divider.press() }
        }
    }
    Slab { // as folhas
        id: sheet
        x: root.side
        y: root.rise
        width: parent.width - 2 * root.side - cover.wallX - root.tabSpace
        height: parent.height - y - cover.wallY - root.side
        material: "folha"
        color: root.theme.page
        thickness: root.compact ? 4 : 5
        sheets: root.compact ? 3 : 4
        radius: root.compact ? 8 : 10
    }
    CraftSpiral {
        x: sheet.x + 4
        y: 0
        width: sheet.surface.width - 8
        height: root.rise + 16
        pitch: root.compact ? 25 : 30
        holeY: root.rise + 8
        edgeY: root.rise
        wire: root.compact ? 2.6 : 3
        metal: root.compact ? "cobre" : "aco"
        holeColor: "#7A5A34"
    }
}
