import QtQuick
import FlipPad 1.0

// Divisor entre o Stage (em cima) e a timeline (embaixo). Arrastar com mouse, dedo ou caneta muda o espaço de cada
// região; toque duplo volta à posição padrão. A conta (limites, fração, persistência) é do StageController.
//
// Ateliê de papel 3D (dez/2026): o divisor é a BORDA DA GAVETA da timeline — uma tira de papelão com a aba de puxar no
// meio. Arrastar além do fim recolhe a timeline inteira (a aba avisa "Solte para recolher"); recolhida, sobra só esta
// borda: tocar ou puxar a aba para cima a abre de novo, na mesma altura. A dobra à direita recolhe e abre com um toque.
Item {
    id: root
    readonly property Theme theme: Theme {}
    readonly property bool collapsed: stage.timelineCollapsed
    readonly property bool warn: stage.releaseCollapses // soltar agora deixa (ou mantém) a timeline recolhida
    implicitHeight: stage.dividerThickness

    PaperCard { // a borda da gaveta: uma tira de papelão com espessura
        x: 4
        y: 3
        width: parent.width - 8
        height: parent.height - 3
        radius: 7
        color: root.collapsed ? "#EEDFC2" : "#E9D7B8" // um trilho de papel bege, rebaixado
        edgeColor: root.theme.tanDark
        edgeWidth: 1
        thickness: 2
        press: 1
        shadow: 0.8
        textured: true
        seedKey: "bordaGaveta"
    }
    Item { // a aba de puxar
        id: tab
        objectName: "timelinePullTab"
        readonly property string spokenName: root.collapsed ? "Abrir a timeline" : "Arrastar para mudar o tamanho da timeline"
        Accessible.role: Accessible.Grip
        Accessible.name: spokenName
        Accessible.onPressAction: stage.toggleTimeline()
        anchors.horizontalCenter: parent.horizontalCenter
        y: -6
        width: root.collapsed || root.warn ? Math.max(150, tabText.implicitWidth + 58) : 88
        Behavior on width { enabled: !gestures.reduceMotion; NumberAnimation { duration: 180; easing.type: Easing.OutBack } }
        height: parent.height + 10
        PaperCard {
            anchors.fill: parent
            radius: 9
            color: root.warn ? "#F6C9A8" : drag.active || hover.hovered ? "#F7E2AE" : "#F3D9A2" // a aba de papel amarelo
            edgeColor: "#CFAE6E"
            edgeWidth: 1
            wobble: 0
            thickness: 2.5
            press: drag.active ? 0.6 : 0
            shadow: drag.active ? 2.6 : 1.4
            highlight: true
            seedKey: "abaTimeline"
        }
        Row {
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -2
            spacing: 5
            FlipIcon {
                anchors.verticalCenter: parent.verticalCenter
                name: root.warn ? "chevronDown" : root.collapsed ? "pullUp" : "grip"
                size: 14
                color: "#6A4E2C"
                rotation: root.collapsed || root.warn ? 0 : 90
            }
            Text {
                id: tabText
                visible: root.collapsed || root.warn
                anchors.verticalCenter: parent.verticalCenter
                text: root.warn ? (root.collapsed ? "Puxe mais para abrir" : "Solte para recolher") : "Timeline"
                font.pixelSize: 12
                font.bold: true
                color: "#6A4E2C"
            }
        }
        TapHandler { // recolhida: um toque na aba abre a timeline
            enabled: root.collapsed
            onTapped: stage.setTimelineCollapsed(false)
        }
    }
    FlipButton { // a dobra: recolhe e abre a timeline com um toque
        objectName: "timelineFoldButton"
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: 1
        implicitWidth: 30
        implicitHeight: 22
        iconSize: 14
        icon: root.collapsed ? "chevronUp" : "chevronDown"
        label: root.collapsed ? "Abrir a timeline" : "Recolher a timeline"
        onClicked: stage.toggleTimeline()
    }

    HoverHandler { id: hover; cursorShape: Qt.SizeVerCursor }
    DragHandler { // mouse, toque e caneta (também pela aba, que sobra um pouco acima e abaixo da borda)
        id: drag
        target: null
        margin: 6
        xAxis.enabled: false
        onActiveChanged: active ? stage.beginDividerDrag() : stage.endDividerDrag()
        onCentroidChanged: if (active) stage.dragDividerBy(centroid.scenePosition.y - centroid.scenePressPosition.y)
    }
    TapHandler { onDoubleTapped: stage.resetDivider() }
}
