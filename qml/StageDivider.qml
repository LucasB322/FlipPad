import QtQuick

// Divisor entre o Stage (em cima) e a timeline (embaixo). Arrastar com mouse, dedo ou caneta muda o espaço de cada
// região; toque duplo volta à posição padrão. A conta (limites, fração, persistência) é do StageController.
Item {
    id: root
    readonly property Theme theme: Theme {}
    implicitHeight: stage.dividerThickness

    Rectangle { // trilho
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: 2
        color: drag.active || hover.hovered ? root.theme.blue : root.theme.panelEdge
    }
    Rectangle { // pegador
        anchors.centerIn: parent
        width: 64
        height: 14
        radius: 7
        color: drag.active ? root.theme.blue : (hover.hovered ? root.theme.blueSoft : "white")
        border.width: 2
        border.color: drag.active || hover.hovered ? root.theme.blue : root.theme.panelEdge
        Row {
            anchors.centerIn: parent
            spacing: 4
            Repeater {
                model: 3
                Rectangle { width: 4; height: 4; radius: 2; color: drag.active ? "white" : root.theme.inkSoft }
            }
        }
    }

    HoverHandler { id: hover; cursorShape: Qt.SizeVerCursor }
    DragHandler { // mouse, toque e caneta
        id: drag
        target: null
        xAxis.enabled: false
        onActiveChanged: active ? stage.beginDividerDrag() : stage.endDividerDrag()
        onCentroidChanged: if (active) stage.dragDividerBy(centroid.scenePosition.y - centroid.scenePressPosition.y)
    }
    TapHandler { onDoubleTapped: stage.resetDivider() }
}
