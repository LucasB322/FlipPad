import QtQuick
import QtQuick.Layouts

// Menu ADICIONAR (V.3 fase 7): foto, arquivo, GIF animado, texto e áudio. As opções e as observações vêm do
// ImportController (formatos que ESTE aparelho decodifica; no celular, "Foto" abre a galeria).
Rectangle {
    id: root
    readonly property Theme theme: Theme {}
    PaperPanel { seedKey: "AddMenu" }
    signal chosen(string id) // photo, file, gif, text, audio
    signal closeRequested()

    radius: theme.radius
    color: "transparent" // o papel é o PaperPanel (ateliê)
    border.width: 0
    border.color: theme.panelEdge
    implicitHeight: column.implicitHeight + 24

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 12
        spacing: 6
        RowLayout {
            Layout.fillWidth: true
            FlipIcon { name: "plus"; size: 22; color: root.theme.ink }
            Text { Layout.fillWidth: true; text: qsTr("Adicionar"); font.pixelSize: 17; font.bold: true; color: root.theme.ink }
            FlipButton { implicitWidth: 36; implicitHeight: 36; iconSize: 18; icon: "close"; label: qsTr("Fechar"); onClicked: root.closeRequested() }
        }
        Repeater {
            model: importer.addOptions
            delegate: Rectangle {
                required property var modelData
                objectName: "add_" + modelData.id
                Layout.fillWidth: true
                Layout.preferredHeight: 52
                radius: 12
                color: optionArea.pressed ? root.theme.creamDark : "white"
                border.width: 1
                border.color: root.theme.panelEdge
                opacity: modelData.available ? 1 : 0.45
                Accessible.role: Accessible.Button
                Accessible.name: modelData.label
                Accessible.description: modelData.note
                Accessible.focusable: true
                Accessible.onPressAction: if (modelData.available) root.chosen(modelData.id)
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 10
                    FlipIcon {
                        name: modelData.id === "photo" ? "image" : modelData.id === "gif" ? "gif" : modelData.id === "audio" ? "audio"
                              : modelData.id === "video" ? "play" : modelData.id
                        size: 24
                        color: root.theme.ink
                    }
                    Column {
                        Layout.fillWidth: true
                        Text { text: modelData.label; font.pixelSize: 15; font.bold: true; color: root.theme.ink }
                        Text { width: parent.width; text: modelData.note; elide: Text.ElideRight; font.pixelSize: 11; color: root.theme.inkSoft }
                    }
                }
                MouseArea { id: optionArea; anchors.fill: parent; enabled: modelData.available; onClicked: root.chosen(modelData.id) }
            }
        }
    }
}
