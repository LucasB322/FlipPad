import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// A BANDEJA DE ABAS: cada janela recolhida vira uma ficha de cartolina da cor da janela, encaixada na borda do caderno;
// tocar (ou puxar) a ficha traz a janela de volta ao mesmo lugar. As fichas vêm do WorkspaceLayout. (PaperCraft)
Row {
    id: tray
    property real tabSize: 40
    spacing: Math.round(6 * Access.gap)
    visible: workspace.tray.length > 0
    Repeater {
        model: workspace.tray
        Item {
            id: tab
            objectName: "trayTab_" + modelData.id
            readonly property string spokenName: qsTr("Abrir %1").arg(modelData.title)
            Accessible.role: Accessible.Button
            Accessible.name: spokenName
            Accessible.focusable: true
            Accessible.onPressAction: workspace.setMinimized(modelData.id, false)
            width: tray.tabSize
            height: tray.tabSize
            Slab {
                anchors.fill: parent
                radius: 8
                color: modelData.color
                thickness: 4
                press: hit.pressed ? 1 : 0
                Behavior on press { enabled: !gestures.reduceMotion; NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
                FlipIcon {
                    anchors.centerIn: parent
                    name: modelData.icon !== "" ? modelData.icon : "fold"
                    size: tray.tabSize * 0.5
                    color: "#2A2F45"
                }
            }
            // a ficha chega encaixando: um deslize curto, de baixo para cima
            property real arrive: gestures.reduceMotion ? 1 : 0
            Component.onCompleted: tab.arrive = 1
            Behavior on arrive { enabled: !gestures.reduceMotion; NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
            opacity: Math.min(1, tab.arrive * 2)
            transform: Translate { y: 10 * (1 - tab.arrive) }
            TapHandler { id: hit; margin: Access.touchMargin / 2; onTapped: { Sounds.play("rascunho"); workspace.setMinimized(modelData.id, false) } }
            DragHandler { // puxar a ficha também a abre
                target: null
                onTranslationChanged: if (active && Math.abs(translation.x) + Math.abs(translation.y) > 26) workspace.setMinimized(modelData.id, false)
            }
        }
    }
}
