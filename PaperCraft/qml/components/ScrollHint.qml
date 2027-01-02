import QtQuick
import PaperCraft 1.0

// Uma tira fina ao lado de uma lista que não coube inteira: mostra que há mais embaixo e onde se está. Só aparece quando há o que
// rolar; com "Botões no lugar de arrastar", ganha setas para subir e descer.
Item {
    id: root
    property Flickable target: null
    readonly property bool needed: root.target !== null && root.target.contentHeight > root.target.height + 2
    readonly property real reach: root.needed ? root.target.contentHeight - root.target.height : 1
    readonly property Theme theme: Theme {}
    visible: root.needed && root.target.visible
    x: root.target ? root.target.x + root.target.width + 1 : 0
    y: root.target ? root.target.y : 0
    width: 5
    height: root.target ? root.target.height : 0
    Rectangle { anchors.fill: parent; radius: 2.5; color: root.theme.panelEdge; opacity: 0.6 }
    Rectangle {
        width: parent.width
        radius: 2.5
        height: Math.max(26, root.height * root.height / Math.max(1, root.target ? root.target.contentHeight : 1))
        y: root.needed ? (root.height - height) * Math.max(0, Math.min(1, root.target.contentY / root.reach)) : 0
        color: root.theme.kraftWall
    }
    function page(way) { root.target.contentY = Math.max(0, Math.min(root.reach, root.target.contentY + way * root.target.height * 0.8)) }
    Column {
        visible: Access.stepButtons
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        spacing: 6
        FlipButton { implicitWidth: 44; implicitHeight: 40; icon: "chevronUp"; iconSize: 18; label: qsTr("Rolar para cima"); enabled: root.needed && root.target.contentY > 1; onClicked: root.page(-1) }
        FlipButton { implicitWidth: 44; implicitHeight: 40; icon: "chevronDown"; iconSize: 18; label: qsTr("Rolar para baixo"); enabled: root.needed && root.target.contentY < root.reach - 1; onClicked: root.page(1) }
    }
}
