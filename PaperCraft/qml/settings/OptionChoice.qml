import QtQuick
import PaperCraft 1.0

// Uma escolha entre poucas opções: o nome, uma frase e as fichas lado a lado (a escolhida fica afundada e azul).
Column {
    id: root
    property string title: ""
    property string detail: ""
    property var model: []       // [{ value, label, name (objectName, opcional), icon (opcional) }]
    property var current: undefined
    readonly property Theme theme: Theme {}
    signal chosen(var value)
    width: parent ? parent.width : 320
    spacing: 6
    topPadding: 4
    bottomPadding: 4
    Accessible.role: Accessible.Grouping // (sem nome: cada ficha já diz a pergunta e a resposta, "Mão que desenha: Direita")
    Text { x: 6; width: parent.width - 12; Accessible.role: Accessible.StaticText; Accessible.name: text; visible: root.title !== ""; text: root.title; wrapMode: Text.Wrap; font.pixelSize: root.theme.textSubtitle; font.weight: Font.DemiBold; color: root.theme.ink }
    Text { x: 6; width: parent.width - 12; visible: root.detail !== ""; text: root.detail; wrapMode: Text.Wrap; font.pixelSize: root.theme.textTool; color: root.theme.inkSoft }
    Flow {
        x: 6
        width: parent.width - 12
        spacing: Math.round(8 * Access.gap)
        Repeater {
            model: root.model
            FlipButton {
                required property var modelData
                objectName: modelData.name || ""
                implicitHeight: Math.round(40 * Access.targetScale)
                icon: modelData.icon || ""
                iconSize: 18
                text: modelData.label
                label: root.title !== "" ? root.title + ": " + modelData.label : modelData.label
                choice: true
                active: root.current === modelData.value
                onClicked: root.chosen(modelData.value)
            }
        }
    }
}
