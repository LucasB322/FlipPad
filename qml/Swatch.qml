import QtQuick

// Amostra de cor: um DISCO DE PAPEL colorido (as imagens de referência, dez/2026) — fosco, com luz em cima, a borda
// um tom mais escuro e uma sombrinha na pasta; escolhido, ganha um anel azul.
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

    Rectangle { // anel da cor escolhida (por fora do disco)
        anchors.fill: parent
        anchors.margins: -3
        radius: width / 2
        visible: root.selected
        color: "transparent"
        border.width: 2.2
        border.color: root.theme.blue
    }
    Rectangle { // a sombrinha do disco na pasta
        x: 0.5
        y: 1.6
        width: parent.width
        height: parent.height
        radius: width / 2
        color: "#2E5A3A1C"
        scale: disc.scale
    }
    Rectangle {
        id: disc
        anchors.fill: parent
        radius: width / 2
        color: root.swatchColor
        border.width: 1
        border.color: Qt.darker(root.swatchColor, root.swatchColor.hslLightness > 0.85 ? 1.22 : 1.28)
        scale: tap.pressed ? 0.9 : (root.selected ? 1.05 : 1.0)
        Behavior on scale { enabled: !gestures.reduceMotion; NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        Rectangle { // luz em cima: papel fosco (um degradê suave, não o brilho de tinta molhada)
            anchors.fill: parent
            anchors.margins: 1
            radius: width / 2
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#40FFFFFF" }
                GradientStop { position: 0.55; color: "#00FFFFFF" }
                GradientStop { position: 1.0; color: "#14000000" }
            }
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
