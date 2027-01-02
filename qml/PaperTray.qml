import QtQuick
import FlipPad 1.0

// A BANDEJA DE ABAS (ateliê papercraft 3D, dez/2026): cada janela recolhida vira uma aba de papel, da cor da janela, que
// sai da borda; tocar (ou puxar) a aba desdobra a janela de volta no mesmo lugar. As abas vêm do WorkspaceLayout.
Row {
    id: tray
    property real tabSize: 40
    spacing: 6
    readonly property bool animated: !gestures.reduceMotion
    visible: workspace.tray.length > 0
    Repeater {
        model: workspace.tray
        Item {
            id: tab
            objectName: "trayTab_" + modelData.id
            readonly property string spokenName: "Abrir " + modelData.title
            Accessible.role: Accessible.Button
            Accessible.name: spokenName
            Accessible.onPressAction: workspace.setMinimized(modelData.id, false)
            width: tray.tabSize
            height: tray.tabSize
            PaperCard {
                anchors.fill: parent
                radius: 9
                color: modelData.color
                edgeColor: "#231F20"
                edgeWidth: 1.6
                wobble: 0.6
                thickness: 3
                press: hit.pressed ? 1 : 0
                shadow: 1.6
                highlight: true
                seedKey: "abaRecolhida" + modelData.id
            }
            FlipIcon {
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -2
                name: modelData.icon !== "" ? modelData.icon : "fold"
                size: tray.tabSize * 0.5
                color: "#2A2F45"
            }
            // a aba chega pulando da borda, como um papel enfiado na mesa
            scale: 0.4
            Component.onCompleted: tab.scale = 1
            Behavior on scale { enabled: tray.animated; NumberAnimation { duration: 260; easing.type: Easing.OutBack; easing.overshoot: 2.4 } }
            TapHandler { id: hit; onTapped: workspace.setMinimized(modelData.id, false) }
            DragHandler { // puxar a aba também a desdobra
                target: null
                onTranslationChanged: if (active && Math.abs(translation.x) + Math.abs(translation.y) > 26) workspace.setMinimized(modelData.id, false)
            }
        }
    }
}
