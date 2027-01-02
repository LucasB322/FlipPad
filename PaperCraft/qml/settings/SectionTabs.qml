import QtQuick
import PaperCraft 1.0

// As seções de uma página das Configurações: fichas lado a lado, uma aberta por vez (nada de uma tela só, comprida demais).
Flow {
    id: root
    property var model: []      // [{ id, title }]
    property string current: ""
    readonly property Theme theme: Theme {}
    signal chosen(string id)
    width: parent ? parent.width : 320
    spacing: Math.round(6 * Access.gap)
    Accessible.role: Accessible.PageTabList
    Repeater {
        model: root.model
        FlipButton {
            required property var modelData
            objectName: "settingsSection_" + modelData.id
            implicitHeight: Math.round(38 * Access.targetScale)
            cornerRadius: 8
            text: modelData.title
            choice: true
            active: root.current === modelData.id
            Accessible.role: Accessible.PageTab
            Accessible.selectable: true
            Accessible.selected: active
            onClicked: root.chosen(modelData.id)
        }
    }
}
