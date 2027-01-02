import QtQuick
import QtQuick.Layouts

// Uma escolha da janela de exportação: título + botões (um por opção). `model` é uma lista de {id, label, enabled, note};
// o botão ativo é o de `current`. Opções que o aparelho não tem nem chegam aqui (o controlador só lista as reais);
// `enabled: false` = existe, mas não combina com outra escolha (a nota diz por quê).
ColumnLayout {
    id: root
    property string title: ""
    property string key: ""
    property var model: []
    property string current: ""
    readonly property Theme theme: Theme {}
    spacing: 4
    Layout.fillWidth: true

    Text {
        visible: root.title !== ""
        text: root.title
        font.pixelSize: 12
        font.bold: true
        color: root.theme.inkSoft
    }
    Flow {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: root.model
            FlipButton {
                objectName: "exportChoice_" + root.key + "_" + modelData.id
                implicitHeight: 34
                text: modelData.label + (modelData.note && modelData.note !== "" ? "  ·  " + modelData.note : "")
                choice: true
                active: root.current === modelData.id
                label: root.title !== "" ? root.title + ": " + text : text
                enabled: modelData.enabled !== false && !exporter.busy
                onClicked: exporter.set(root.key, modelData.id)
            }
        }
    }
}
