import QtQuick
import QtQuick.Layouts

// Ferramenta TEXTO (V.3 fase 7): digitar e editar, fonte do sistema ou importada (OTF, TTF, TTC, com a licença à vista),
// tamanho, cor, alinhamento, negrito/itálico quando a fonte tem, espaçamento entre letras e linhas, girar, "neste quadro"
// ou "na camada", converter em desenho. A regra mora no TextController; o texto aparece no Stage enquanto se digita.
Rectangle {
    id: root
    readonly property Theme theme: Theme {}
    PaperPanel { seedKey: "TextPanel" }
    readonly property bool typing: input.activeFocus
    property bool fontsOpen: false
    signal fontImportRequested()

    radius: theme.radius
    color: "transparent" // o papel é o PaperPanel (ateliê)
    border.width: 0
    border.color: theme.panelEdge

    Flickable {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: actions.top
        anchors.margins: 12
        anchors.bottomMargin: 6
        clip: true
        contentHeight: column.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        layer.enabled: true
        ColumnLayout {
            id: column
            width: parent.width
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                FlipIcon { name: "text"; size: 22; color: root.theme.ink }
                Text { Layout.fillWidth: true; text: textTool.isNew ? "Texto novo" : "Editar texto"; font.pixelSize: 17; font.bold: true; color: root.theme.ink }
                FlipButton { objectName: "textCancelButton"; implicitWidth: 36; implicitHeight: 36; iconSize: 18; icon: "close"; label: "Cancelar"; onClicked: textTool.cancel() }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(64, Math.min(140, input.contentHeight + 16))
                radius: 10
                color: "white"
                border.width: input.activeFocus ? 2 : 1
                border.color: input.activeFocus ? root.theme.blue : root.theme.panelEdge
                TextEdit {
                    id: input
                    objectName: "textInput"
                    anchors.fill: parent
                    anchors.margins: 8
                    text: textTool.content
                    onTextChanged: if (text !== textTool.content) textTool.content = text
                    wrapMode: TextEdit.Wrap
                    font.pixelSize: 16
                    color: root.theme.ink
                    selectByMouse: true
                    focus: textTool.editing
                    Accessible.role: Accessible.EditableText
                    Accessible.name: "Texto"
                    Text {
                        visible: input.text === "" && !input.activeFocus
                        text: "Digite aqui…"
                        font.pixelSize: 16
                        color: root.theme.inkSoft
                    }
                }
            }

            // --- fonte
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                FlipButton {
                    objectName: "textFontButton"
                    Layout.fillWidth: true
                    implicitHeight: 40
                    text: textTool.family !== "" ? textTool.family : "Fonte padrão"
                    active: root.fontsOpen
                    onClicked: root.fontsOpen = !root.fontsOpen
                }
                FlipButton { objectName: "textImportFontButton"; implicitHeight: 40; icon: "import"; iconSize: 20; label: "Importar fonte"; onClicked: root.fontImportRequested() }
            }
            Rectangle {
                objectName: "textFontList"
                visible: root.fontsOpen
                Layout.fillWidth: true
                Layout.preferredHeight: 220
                radius: 10
                color: "white"
                border.width: 1
                border.color: root.theme.panelEdge
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 4
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 32
                        radius: 8
                        color: root.theme.cream
                        TextInput {
                            id: filter
                            objectName: "textFontFilter"
                            anchors.fill: parent
                            anchors.margins: 7
                            text: textTool.fontFilter
                            onTextChanged: textTool.fontFilter = text
                            font.pixelSize: 13
                            color: root.theme.ink
                            Text { visible: filter.text === ""; text: "Procurar fonte…"; font.pixelSize: 13; color: root.theme.inkSoft }
                        }
                    }
                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: textTool.families
                        delegate: Rectangle {
                            required property string modelData
                            width: ListView.view ? ListView.view.width : 100
                            height: 34
                            color: modelData === textTool.family ? root.theme.creamDark : "transparent"
                            radius: 6
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                x: 8
                                width: parent.width - 16
                                text: modelData
                                elide: Text.ElideRight
                                font.family: modelData
                                font.pixelSize: 15
                                color: root.theme.ink
                            }
                            MouseArea { anchors.fill: parent; onClicked: { textTool.family = modelData; root.fontsOpen = false } }
                        }
                    }
                }
            }
            Repeater { // fontes importadas: licença e se vai junto no projeto
                model: root.fontsOpen ? textTool.importedFonts : []
                Text {
                    required property var modelData
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: modelData.family + " (" + modelData.format + ") · incorporação: " + modelData.embedding
                          + (modelData.canEmbed ? " · vai junto no projeto" : " · não vai no projeto")
                          + (modelData.license !== "" ? "\nLicença: " + modelData.license : "")
                    font.pixelSize: 11
                    color: modelData.canEmbed ? root.theme.inkSoft : root.theme.danger
                }
            }

            // --- tamanho, estilo e alinhamento
            Text { text: "Tamanho: " + Math.round(textTool.size) + " px"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
            FlipSlider {
                objectName: "textSizeSlider"
                Layout.fillWidth: true
                value: Math.sqrt((textTool.size - 6) / 394)
                onMoved: (v) => textTool.size = 6 + v * v * 394
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                FlipButton { objectName: "textBoldButton"; implicitWidth: 40; implicitHeight: 38; icon: "bold"; iconSize: 20; active: textTool.bold; enabled: textTool.boldAvailable; onClicked: textTool.bold = !textTool.bold }
                FlipButton { objectName: "textItalicButton"; implicitWidth: 40; implicitHeight: 38; icon: "italic"; iconSize: 20; active: textTool.italic; enabled: textTool.italicAvailable; onClicked: textTool.italic = !textTool.italic }
                Item { width: 6; height: 1 }
                FlipButton { objectName: "textAlignLeft"; implicitWidth: 40; implicitHeight: 38; icon: "alignLeft"; iconSize: 20; active: textTool.align === "left"; onClicked: textTool.align = "left" }
                FlipButton { objectName: "textAlignCenter"; implicitWidth: 40; implicitHeight: 38; icon: "alignHCenter"; iconSize: 20; active: textTool.align === "center"; onClicked: textTool.align = "center" }
                FlipButton { objectName: "textAlignRight"; implicitWidth: 40; implicitHeight: 38; icon: "alignRight"; iconSize: 20; active: textTool.align === "right"; onClicked: textTool.align = "right" }
            }
            // --- cor
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: ["#1B1B1B", "#FFFFFF", "#E8453C", "#FF9F1C", "#FFD60A", "#26C281", "#1F63FF", "#A55EEA", "" + editor.brushColor]
                    Rectangle {
                        required property string modelData
                        required property int index
                        objectName: "textColor_" + index
                        width: 30; height: 30; radius: 15
                        color: modelData
                        border.width: Qt.colorEqual(textTool.color, modelData) ? 3 : 1
                        border.color: Qt.colorEqual(textTool.color, modelData) ? root.theme.blue : root.theme.panelEdge
                        Accessible.role: Accessible.Button
                        Accessible.name: index === 8 ? "Cor do pincel" : "Cor " + modelData
                        MouseArea { anchors.fill: parent; onClicked: textTool.color = modelData }
                    }
                }
            }
            // --- espaçamento e rotação
            Text { text: "Entre letras: " + Math.round(textTool.letterSpacing) + " px"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
            FlipSlider { objectName: "textSpacingSlider"; Layout.fillWidth: true; value: (textTool.letterSpacing + 20) / 120; onMoved: (v) => textTool.letterSpacing = Math.round(-20 + v * 120) }
            Text { text: "Entre linhas: " + textTool.lineHeight.toFixed(2) + "×"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
            FlipSlider { objectName: "textLineSlider"; Layout.fillWidth: true; value: (textTool.lineHeight - 0.6) / 2.4; onMoved: (v) => textTool.lineHeight = 0.6 + v * 2.4 }
            Text { text: "Girar: " + Math.round(textTool.rotation) + "°"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
            FlipSlider { objectName: "textRotationSlider"; Layout.fillWidth: true; value: (textTool.rotation + 180) / 360; onMoved: (v) => textTool.rotation = Math.round(-180 + v * 360) }

            // --- onde vive o texto
            Flow {
                Layout.fillWidth: true
                spacing: 6
                FlipButton { objectName: "textScopeFrame"; implicitHeight: 36; text: "Neste quadro"; active: textTool.scope === "frame"; onClicked: textTool.scope = "frame" }
                FlipButton { objectName: "textScopeLayer"; implicitHeight: 36; text: "Na camada (" + (textTool.scope === "layer" ? textTool.copies : editor.frameCount) + " quadros)"; active: textTool.scope === "layer"; onClicked: textTool.scope = "layer" }
            }
            FlipButton { objectName: "textConvertButton"; implicitHeight: 38; text: "Converter em desenho"; enabled: textTool.content !== ""; onClicked: textTool.convertToDrawing() }
        }
    }
    // ações fixas embaixo (sempre à vista, mesmo com o painel rolado)
    RowLayout {
        id: actions
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 12
        spacing: 8
        FlipButton { objectName: "textDeleteButton"; visible: !textTool.isNew; implicitWidth: 42; implicitHeight: 42; icon: "trash"; iconSize: 20; danger: true; label: "Excluir texto"; onClicked: textTool.remove() }
        Item { Layout.fillWidth: true }
        FlipButton { objectName: "textCancelBottom"; implicitHeight: 42; text: "Cancelar"; onClicked: textTool.cancel() }
        FlipButton { objectName: "textConfirmButton"; implicitHeight: 42; primary: true; text: "Confirmar"; onClicked: textTool.confirm() }
    }
}
