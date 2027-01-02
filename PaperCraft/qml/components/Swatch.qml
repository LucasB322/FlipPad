import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// Amostra de cor: um DISCO DE CARTOLINA colorida com espessura (a lateral aparece embaixo) — fosco, com luz em cima e
// sombra na pasta; escolhido, ganha um anel azul; apertado, afunda. (PaperCraft)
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
    readonly property real thick: Math.max(1.6, root.size / 13) // a espessura do disco
    Rectangle { // a sombra do disco na pasta
        x: root.thick * 0.3 + 1
        y: root.thick * 0.85 + 1.4
        width: parent.width
        height: parent.height
        radius: width / 2
        color: "#3A3C2008"
    }
    Rectangle { // a lateral do disco
        x: root.thick * 0.3
        y: root.thick * 0.85
        width: parent.width
        height: parent.height
        radius: width / 2
        color: Qt.darker(root.swatchColor, root.swatchColor.hslLightness < 0.15 ? 1.0 : 1.45)
        border.width: root.swatchColor.hslLightness < 0.15 ? 1 : 0
        border.color: "#5B5148"
    }
    Rectangle {
        id: disc
        x: tap.pressed ? root.thick * 0.24 : 0
        y: tap.pressed ? root.thick * 0.68 : 0
        width: parent.width
        height: parent.height
        radius: width / 2
        color: root.swatchColor
        border.width: 1
        border.color: Qt.darker(root.swatchColor, root.swatchColor.hslLightness > 0.85 ? 1.22 : 1.28)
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
    Accessible.role: Accessible.Button
    Accessible.name: root.title !== "" ? root.title : qsTr("Cor: %1").arg((Atelier.language, Reader.colorName(root.swatchColor)))
    Accessible.focusable: true
    Accessible.onPressAction: root.pick()
    property string title: ""
    signal picked() // tocada (quem usa pode abrir a roda de cores)
    function pick() {
        Sounds.play("rascunho")
        brushes.color = root.swatchColor
        if (stage.tool === "eraser" || stage.tool === "eyedropper")
            stage.selectTool("pencil")
        root.picked()
    }
    TapHandler {
        id: tap
        margin: Access.touchMargin / 2
        onTapped: root.pick()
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
