import QtQuick

// Amostra de cor: uma GOTA DE TINTA na paleta (ateliê, V.3 redesign), com reflexo e a borda um tom mais escuro.
// Tocar escolhe a cor (e volta ao pincel se a borracha estava ligada); ARRASTAR a amostra e soltar sobre
// o desenho preenche a região sob o ponto com essa cor (no Stage ou no Backstage). Toque longo = `removeRequested`.
Item {
    id: root
    property color swatchColor: "black"
    property bool selected: false
    property real size: 32
    readonly property Theme theme: Theme {}
    property point dropPoint: Qt.point(0, 0)
    signal removeRequested()

    implicitWidth: size
    implicitHeight: size

    Rectangle { // anel da cor escolhida (por fora da gota)
        anchors.fill: parent
        anchors.margins: -3
        radius: width / 2
        visible: root.selected
        color: "transparent"
        border.width: 2.5
        border.color: root.theme.ink
    }
    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: root.swatchColor
        border.width: 1.5
        border.color: Qt.darker(root.swatchColor, root.swatchColor.hslLightness > 0.85 ? 1.35 : 1.4)
        scale: tap.pressed ? 0.86 : (root.selected ? 1.06 : 1.0)
        Behavior on scale { enabled: !gestures.reduceMotion; NumberAnimation { duration: 180; easing.type: Easing.OutBack } }
        Rectangle { // reflexo da tinta molhada
            x: parent.width * 0.2
            y: parent.height * 0.16
            width: parent.width * 0.3
            height: parent.height * 0.2
            radius: height / 2
            rotation: -30
            color: "white"
            opacity: 0.5
        }
    }
    TapHandler {
        id: tap
        onTapped: { brushes.color = root.swatchColor; if (stage.tool === "eraser" || stage.tool === "eyedropper") stage.selectTool("pencil") }
        onLongPressed: root.removeRequested()
    }
    DragHandler {
        id: drag
        objectName: "colorDrag"
        target: null
        onCentroidChanged: if (active) root.dropPoint = centroid.scenePosition
        onActiveChanged: active ? brushes.colorDragActive = true : brushes.dropColor(root.dropPoint, root.swatchColor)
    }
    // "gota" de cor que acompanha o dedo/caneta/mouse durante o arraste (fica por cima de tudo na janela)
    Rectangle {
        parent: drag.active && root.Window.contentItem ? root.Window.contentItem : root
        visible: drag.active
        z: 1000
        width: 40
        height: 40
        radius: 20
        x: root.dropPoint.x - width / 2
        y: root.dropPoint.y - height - 10
        color: root.swatchColor
        border.width: 3
        border.color: "white"
        Rectangle { anchors.fill: parent; anchors.margins: -2; radius: width / 2; color: "transparent"; border.width: 1; border.color: root.theme.ink }
    }
}
