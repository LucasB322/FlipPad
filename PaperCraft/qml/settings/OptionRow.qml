import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// Uma opção de ligar e desligar, numa linha inteira que se toca: ícone, nome, uma frase do que muda e a chave.
Item {
    id: root
    property string icon: ""
    property string title: ""
    property string detail: ""
    property bool checked: false
    readonly property bool active: checked // (o nome que os testes e os botões usam)
    readonly property Theme theme: Theme {}
    signal toggled(bool on)
    width: parent ? parent.width : 320
    implicitHeight: Math.max(Math.round(46 * Access.targetScale), words.implicitHeight + 12)
    height: implicitHeight
    opacity: enabled || (parent && !parent.enabled) ? 1 : 0.45

    activeFocusOnTab: true
    Accessible.role: Accessible.CheckBox
    Accessible.name: root.title
    Accessible.description: root.detail
    Accessible.checkable: true
    Accessible.checked: root.checked
    Accessible.focusable: true
    Accessible.onPressAction: root.activate()
    Accessible.onToggleAction: root.activate()
    function activate() {
        if (!root.enabled)
            return
        Sounds.play("rascunho")
        root.toggled(!root.checked)
    }

    Rectangle { anchors.fill: parent; radius: 9; color: area.containsMouse ? root.theme.blueSoft : "transparent"; opacity: 0.55 }
    FlipIcon {
        id: mark
        visible: root.icon !== ""
        x: 6
        anchors.verticalCenter: parent.verticalCenter
        name: root.icon
        size: 24 * Access.targetScale
        color: root.checked ? root.theme.blueDark : root.theme.iconInk
    }
    Column {
        id: words
        anchors.left: mark.visible ? mark.right : parent.left
        anchors.leftMargin: mark.visible ? 12 : 6
        anchors.right: knob.left
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 1
        Text { Accessible.ignored: true; width: parent.width; text: root.title; wrapMode: Text.Wrap; font.pixelSize: root.theme.textSubtitle; font.weight: Font.DemiBold; color: root.theme.ink }
        Text { Accessible.ignored: true; width: parent.width; visible: text !== ""; text: root.detail; wrapMode: Text.Wrap; font.pixelSize: root.theme.textTool; color: root.theme.inkSoft }
    }
    PaperSwitch {
        id: knob
        anchors.right: parent.right
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        scale: Access.targetScale
        transformOrigin: Item.Right
        on: root.checked
        held: area.pressed
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.activate()
    }
}
