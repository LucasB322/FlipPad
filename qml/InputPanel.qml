import QtQuick
import QtQuick.Layouts

// Preferências de entrada (V.3 fase 6): GESTOS (ligar/desligar cada um, escolher o gesto de desfazer e de refazer,
// sensibilidades, desenho só com a caneta, rejeição de palma, reduzir animações) e ATALHOS de teclado (tocar no atalho
// grava o próximo; conflitos são recusados com o nome de quem já usa a tecla). Tudo fica no C++ (`gestures`, `keymap`).
Rectangle {
    id: root
    readonly property Theme theme: Theme {}
    PaperPanel { seedKey: "InputPanel" }
    property string tab: "gestures"
    signal closeRequested()

    radius: theme.radius
    color: "transparent" // o papel é o PaperPanel (ateliê)
    border.width: 0
    border.color: theme.panelEdge

    // captura da tecla enquanto um atalho está sendo gravado
    Item {
        id: capture
        objectName: "shortcutCapture"
        visible: keymap.recording !== ""
        focus: visible
        onVisibleChanged: if (visible) capture.forceActiveFocus()
        Keys.onPressed: (event) => event.accepted = keymap.recordKey(event.key, event.modifiers)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            FlipIcon { name: root.tab === "gestures" ? "hand" : "keyboard"; size: 22; color: root.theme.ink }
            Text { Layout.fillWidth: true; text: qsTr("Entrada"); font.pixelSize: 17; font.bold: true; color: root.theme.ink }
            FlipButton { implicitWidth: 36; implicitHeight: 36; iconSize: 18; icon: "close"; onClicked: { keymap.cancelRecording(); root.closeRequested() } }
        }
        Row {
            spacing: 6
            FlipButton { objectName: "inputTabGestures"; implicitHeight: 38; text: qsTr("Gestos"); active: root.tab === "gestures"; onClicked: { keymap.cancelRecording(); root.tab = "gestures" } }
            FlipButton { objectName: "inputTabShortcuts"; implicitHeight: 38; text: qsTr("Atalhos"); active: root.tab === "shortcuts"; onClicked: root.tab = "shortcuts" }
        }

        // ------------------------------------------------------------------ gestos
        Flickable {
            visible: root.tab === "gestures"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            layer.enabled: true
            contentHeight: gestureColumn.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            Rectangle { width: parent.width; height: Math.max(parent.height, gestureColumn.implicitHeight); color: root.theme.panel }
            Column {
                id: gestureColumn
                width: parent.width
                spacing: 8
                Text { text: qsTr("Stage (dois dedos)"); font.pixelSize: 13; font.bold: true; color: root.theme.inkSoft }
                Flow {
                    width: parent.width
                    spacing: 6
                    FlipButton { objectName: "prefPan"; implicitHeight: 38; text: qsTr("Arrastar"); active: gestures.twoFingerPan; onClicked: gestures.twoFingerPan = !gestures.twoFingerPan }
                    FlipButton { objectName: "prefPinch"; implicitHeight: 38; text: qsTr("Pinça = zoom"); active: gestures.pinchZoom; onClicked: gestures.pinchZoom = !gestures.pinchZoom }
                    FlipButton { objectName: "prefRotate"; implicitHeight: 38; text: qsTr("Girar"); active: gestures.rotate; onClicked: gestures.rotate = !gestures.rotate }
                    FlipButton { objectName: "prefRotateSnap"; implicitHeight: 38; text: qsTr("Encaixar 90°"); active: gestures.rotateSnap; onClicked: gestures.rotateSnap = !gestures.rotateSnap }
                    FlipButton { objectName: "prefQuickFit"; implicitHeight: 38; text: qsTr("Pinça rápida = ajustar"); active: gestures.quickFit; onClicked: gestures.quickFit = !gestures.quickFit }
                }
                Text { text: qsTr("Desfazer"); font.pixelSize: 13; font.bold: true; color: root.theme.inkSoft }
                Flow {
                    width: parent.width
                    spacing: 6
                    Repeater {
                        model: gestures.tapGestures
                        FlipButton {
                            objectName: "undoGesture_" + modelData
                            implicitHeight: 36
                            text: gestures.tapGestureLabels[index]
                            active: gestures.undoGesture === modelData
                            onClicked: gestures.undoGesture = modelData
                        }
                    }
                }
                Text { text: qsTr("Refazer"); font.pixelSize: 13; font.bold: true; color: root.theme.inkSoft }
                Flow {
                    width: parent.width
                    spacing: 6
                    Repeater {
                        model: gestures.tapGestures
                        FlipButton {
                            objectName: "redoGesture_" + modelData
                            implicitHeight: 36
                            text: gestures.tapGestureLabels[index]
                            active: gestures.redoGesture === modelData
                            onClicked: gestures.redoGesture = modelData
                        }
                    }
                }
                Text { text: qsTr("Caneta e dedo"); font.pixelSize: 13; font.bold: true; color: root.theme.inkSoft }
                Flow {
                    width: parent.width
                    spacing: 6
                    FlipButton { objectName: "prefFingerDraws"; implicitHeight: 38; text: gestures.fingerDraws ? qsTr("Um dedo desenha") : qsTr("Só a caneta desenha (dedo move)"); active: !gestures.fingerDraws; onClicked: gestures.fingerDraws = !gestures.fingerDraws }
                    FlipButton { objectName: "prefPalm"; implicitHeight: 38; text: qsTr("Rejeitar a palma"); active: gestures.palmRejection; onClicked: gestures.palmRejection = !gestures.palmRejection }
                }
                ValueSlider { objectName: "prefZoomSensitivity"; width: parent.width; control: gestures.zoomSensitivityControl }
                ValueSlider { objectName: "prefRotateThreshold"; width: parent.width; control: gestures.rotateThresholdControl }
                Text { text: qsTr("Timeline"); font.pixelSize: 13; font.bold: true; color: root.theme.inkSoft }
                ValueSlider { objectName: "prefTimelineZoom"; width: parent.width; control: gestures.timelineZoomControl }
                ValueSlider { objectName: "prefFlip"; width: parent.width; control: gestures.flipSensitivityControl }
                Flow {
                    width: parent.width
                    spacing: 6
                    FlipButton { objectName: "prefFollow"; implicitHeight: 38; text: qsTr("Centralizar o playhead ao tocar"); active: gestures.followPlayhead; onClicked: gestures.followPlayhead = !gestures.followPlayhead }
                    FlipButton { objectName: "prefReduceMotion"; implicitHeight: 38; text: qsTr("Reduzir animações"); active: gestures.reduceMotion; onClicked: gestures.reduceMotion = !gestures.reduceMotion }
                }
                FlipButton { objectName: "prefGesturesReset"; implicitHeight: 38; text: qsTr("Restaurar padrões"); onClicked: gestures.resetDefaults() }
            }
        }

        // ------------------------------------------------------------------ atalhos
        Text {
            visible: root.tab === "shortcuts"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: keymap.status !== "" ? keymap.status : qsTr("Toque num atalho e pressione as teclas novas. Esc cancela.")
            font.pixelSize: 12
            color: keymap.status !== "" && keymap.recording === "" ? root.theme.danger : root.theme.inkSoft
        }
        ListView {
            objectName: "shortcutList"
            visible: root.tab === "shortcuts"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 4
            model: keymap.actions
            delegate: Rectangle {
                id: entry
                required property var modelData
                width: ListView.view ? ListView.view.width : 300
                height: 44
                radius: 10
                color: keymap.recording === entry.modelData.id ? root.theme.orangeSoft : "white"
                border.width: 1
                border.color: root.theme.panelEdge
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 4
                    spacing: 4
                    Text { Layout.fillWidth: true; text: entry.modelData.label; elide: Text.ElideRight; font.pixelSize: 13; color: root.theme.ink }
                    FlipButton {
                        objectName: "shortcut_" + entry.modelData.id
                        implicitHeight: 34
                        text: keymap.recording === entry.modelData.id ? "…" : entry.modelData.text
                        active: keymap.recording === entry.modelData.id
                        label: qsTr("Atalho de %1: %2").arg(entry.modelData.label).arg(entry.modelData.text)
                        onClicked: keymap.startRecording(entry.modelData.id)
                    }
                    FlipButton {
                        objectName: "shortcutReset_" + entry.modelData.id
                        implicitWidth: 34; implicitHeight: 34; iconSize: 16
                        icon: "restore"
                        label: qsTr("Voltar ao padrão")
                        enabled: !entry.modelData.isDefault
                        onClicked: keymap.reset(entry.modelData.id)
                    }
                    FlipButton {
                        objectName: "shortcutClear_" + entry.modelData.id
                        implicitWidth: 34; implicitHeight: 34; iconSize: 16
                        icon: "close"
                        label: qsTr("Sem atalho")
                        enabled: entry.modelData.sequence !== ""
                        onClicked: keymap.clear(entry.modelData.id)
                    }
                }
            }
        }
        FlipButton { objectName: "shortcutsResetAll"; visible: root.tab === "shortcuts"; implicitHeight: 38; text: qsTr("Restaurar todos"); onClicked: keymap.resetAll() }
    }
}
