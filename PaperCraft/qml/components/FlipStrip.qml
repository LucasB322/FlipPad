import QtQuick
import PaperCraft 1.0

// Tira de folhear (V.3 fase 6): mostra "n / N" e vira as páginas como num flipbook de papel.
//   arrastar para a direita/esquerda = avançar/voltar (um quadro a cada `gestures.flipPixels` px, ajustável nas preferências)
//   tocar na metade esquerda/direita = quadro anterior/próximo;  roda = um quadro por passo
// Funciona com dedo, caneta e mouse; as contas ficam no TimelineController (scrubIndex).
Item {
    id: root
    readonly property Theme theme: Theme {}
    property bool compact: false
    implicitWidth: compact ? 96 : Math.max(110, counter.implicitWidth + 40)
    implicitHeight: 40
    Slab { // PaperCraft: um bloquinho de folhas (as bordas empilhadas aparecem embaixo)
        anchors.fill: parent
        material: "folha"
        color: drag.active ? root.theme.blueSoft : root.theme.paper
        thickness: 5
        sheets: 3
        radius: 8
        elevation: drag.active ? 3 : 0
    }
    // para o leitor de tela e o teclado, um controle de quadros: aumentar e diminuir vão para o próximo e o anterior
    property int value: editor.currentIndex + 1
    property int minimumValue: 1
    property int maximumValue: editor.frameCount
    property int stepSize: 1
    Accessible.role: Accessible.Slider
    Accessible.name: qsTr("Quadro %1 de %2").arg(editor.currentIndex + 1).arg(editor.frameCount)
    Accessible.focusable: true
    Accessible.onIncreaseAction: editor.nextFrame()
    Accessible.onDecreaseAction: editor.previousFrame()

    // marcas de "páginas" nas bordas (com textos grandes, o número precisa do lugar delas)
    readonly property bool marks: Access.textScale === 1 || counter.implicitWidth + 38 <= root.width
    Row {
        visible: root.marks
        anchors.left: parent.left
        anchors.leftMargin: 9
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: -2
        spacing: Math.round(2 * Access.gap)
        Repeater { model: 3; Rectangle { width: 2; height: 14 - index * 3; radius: 1; anchors.verticalCenter: parent.verticalCenter; color: root.theme.tanDark } }
    }
    Row {
        visible: root.marks
        anchors.right: parent.right
        anchors.rightMargin: 9
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: -2
        spacing: Math.round(2 * Access.gap)
        layoutDirection: Qt.RightToLeft
        Repeater { model: 3; Rectangle { width: 2; height: 14 - index * 3; radius: 1; anchors.verticalCenter: parent.verticalCenter; color: root.theme.tanDark } }
    }
    Text {
        id: counter
        objectName: "flipStripText"
        Accessible.ignored: true
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -2 // o centro da face
        text: (editor.currentIndex + 1) + " / " + editor.frameCount
        font.pixelSize: Math.round(16 * Access.textScale)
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
        onTranslationChanged: if (active) editor.selectFrame(timeline.scrubIndex(startIndex, translation.x / Access.scale, gestures.flipPixels))
    }
    WheelHandler {
        target: null
        property real last: 0
        onRotationChanged: { rotation > last ? editor.previousFrame() : editor.nextFrame(); last = rotation }
    }
}
