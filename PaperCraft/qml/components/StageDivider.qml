import QtQuick
import PaperCraft 1.0

// Divisor entre o Stage (em cima) e a timeline (embaixo). Arrastar com mouse, dedo ou caneta muda o espaço de cada
// região; toque duplo volta à posição padrão. A conta (limites, fração, persistência) é do StageController.
//
// PaperCraft: o divisor é o TRILHO do caderno — um rasgo no papelão com o puxador de cartolina no meio, que segue o dedo
// sem atraso. Arrastar além do fim guarda o caderno (o puxador avisa "Solte para recolher"); guardado, sobra só o trilho:
// tocar ou puxar para cima o traz de volta, na mesma altura. O botão à direita guarda e abre com um toque.
Item {
    id: root
    readonly property Theme theme: Theme {}
    property bool compact: false // celular: a aba não encosta nos botões logo abaixo
    readonly property bool collapsed: stage.timelineCollapsed
    readonly property bool warn: stage.releaseCollapses // soltar agora deixa (ou mantém) a timeline recolhida
    implicitHeight: stage.dividerThickness
    signal stepRequested(int step) // +1: timeline mais alta; -1: mais baixa

    CraftSurface { // o trilho: um rasgo comprido no papelão
        x: 2
        y: (parent.height - height) / 2
        width: parent.width - 4
        height: 12
        material: "papelao"
        color: root.theme.board
        floorColor: root.theme.kraftFloor
        thickness: 0
        shadow: 0
        recess: 4
        rim: 2
        radius: 6
        roughness: 0.4
    }
    Item { // a aba de puxar
        id: tab
        objectName: "timelinePullTab"
        readonly property string spokenName: root.collapsed ? qsTr("Abrir a timeline") : qsTr("Arrastar para mudar o tamanho da timeline")
        Accessible.role: Accessible.Grip
        Accessible.name: spokenName
        Accessible.onPressAction: stage.toggleTimeline()
        anchors.horizontalCenter: parent.horizontalCenter
        y: -6
        width: root.collapsed || root.warn ? Math.max(150, tabText.implicitWidth + 58) : 88
        Behavior on width { enabled: !gestures.reduceMotion; NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        height: parent.height + (root.compact ? 6 : 10)
        Slab {
            anchors.fill: parent
            color: root.warn ? "#F2B994" : drag.active || hover.hovered ? "#F9DF9E" : "#F3D48C" // cartolina amarela
            sideColor: root.warn ? "#C98A5E" : "#C9A256"
            thickness: 6
            radius: 8
            press: drag.active ? 0.5 : 0
            Behavior on press { enabled: !gestures.reduceMotion; NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
        }
        Row {
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -2
            spacing: Math.round(5 * Access.gap)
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
                text: root.warn ? (root.collapsed ? qsTr("Puxe mais para abrir") : qsTr("Solte para recolher")) : qsTr("Timeline")
                font.pixelSize: Math.round(12 * Access.textScale)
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
        implicitWidth: Math.round(32 * Access.targetScale)
        implicitHeight: Math.round(24 * Access.targetScale)
        iconSize: 14
        icon: root.collapsed ? "chevronUp" : "chevronDown"
        label: root.collapsed ? qsTr("Abrir a timeline") : qsTr("Recolher a timeline")
        onClicked: stage.toggleTimeline()
    }

    Row { // "Botões no lugar de arrastar" (Configurações > Acessibilidade > Mobilidade)
        visible: Access.stepButtons && !root.collapsed
        anchors.left: parent.left
        anchors.leftMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: 1
        spacing: Math.round(8 * Access.gap)
        FlipButton { objectName: "timelineTaller"; implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(28 * Access.targetScale); iconSize: 15; icon: "chevronUp"; label: qsTr("Timeline mais alta"); onClicked: root.stepRequested(1) }
        FlipButton { objectName: "timelineShorter"; implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(28 * Access.targetScale); iconSize: 15; icon: "chevronDown"; label: qsTr("Timeline mais baixa"); onClicked: root.stepRequested(-1) }
    }

    HoverHandler { id: hover; cursorShape: Qt.SizeVerCursor }
    DragHandler { // mouse, toque e caneta (também pela aba, que sobra um pouco acima e abaixo da borda)
        id: drag
        target: null
        margin: 6
        xAxis.enabled: false
        onActiveChanged: active ? stage.beginDividerDrag() : stage.endDividerDrag()
        onCentroidChanged: if (active) stage.dragDividerBy((centroid.scenePosition.y - centroid.scenePressPosition.y) / Access.scale)
    }
    TapHandler { onDoubleTapped: stage.resetDivider() }
}
