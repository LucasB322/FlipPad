import QtQuick

// Tira de folhear (V.3 fase 6): mostra "n / N" e vira as páginas como num flipbook de papel.
//   arrastar para a direita/esquerda = avançar/voltar (um quadro a cada `gestures.flipPixels` px, ajustável nas preferências)
//   tocar na metade esquerda/direita = quadro anterior/próximo;  roda = um quadro por passo
// Funciona com dedo, caneta e mouse; as contas ficam no TimelineController (scrubIndex).
Rectangle {
    id: root
    readonly property Theme theme: Theme {}
    property bool compact: false
    implicitWidth: compact ? 96 : Math.max(110, counter.implicitWidth + 40)
    implicitHeight: 40
    radius: 20
    color: drag.active ? root.theme.blueSoft : "white"
    border.width: 2
    border.color: drag.active ? root.theme.blue : root.theme.panelEdge
    Accessible.role: Accessible.Slider
    Accessible.name: "Quadro " + (editor.currentIndex + 1) + " de " + editor.frameCount

    // marcas de "páginas" nas bordas
    Row {
        anchors.left: parent.left
        anchors.leftMargin: 9
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Repeater { model: 3; Rectangle { width: 2; height: 14 - index * 3; radius: 1; anchors.verticalCenter: parent.verticalCenter; color: root.theme.panelEdge } }
    }
    Row {
        anchors.right: parent.right
        anchors.rightMargin: 9
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        layoutDirection: Qt.RightToLeft
        Repeater { model: 3; Rectangle { width: 2; height: 14 - index * 3; radius: 1; anchors.verticalCenter: parent.verticalCenter; color: root.theme.panelEdge } }
    }
    Text {
        id: counter
        objectName: "flipStripText"
        anchors.centerIn: parent
        text: (editor.currentIndex + 1) + " / " + editor.frameCount
        font.pixelSize: 16
        font.bold: true
        color: root.theme.ink
    }

    TapHandler {
        onTapped: point.position.x < root.width / 2 ? editor.previousFrame() : editor.nextFrame()
    }
    DragHandler {
        id: drag
        target: null
        xAxis.enabled: true
        yAxis.enabled: false
        property int startIndex: 0
        onActiveChanged: if (active) startIndex = editor.currentIndex
        onTranslationChanged: if (active) editor.selectFrame(timeline.scrubIndex(startIndex, translation.x, gestures.flipPixels))
    }
    WheelHandler {
        target: null
        property real last: 0
        onRotationChanged: { rotation > last ? editor.previousFrame() : editor.nextFrame(); last = rotation }
    }
}
