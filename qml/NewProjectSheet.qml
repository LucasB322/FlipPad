import QtQuick
import FlipPad 1.0

// CRIAR NOVO (Teatro, V.3): 1) escolher o formato (Wide Screen 16:9, Ultrawide 21:9, Social 9:16, Square 1:1);
// 2) nome, resolução, FPS, fundo e quadros iniciais; 3) Criar — o projeto é gravado de verdade na pasta (ProjectLibrary)
// e abre no editor já pronto para desenhar. Os formatos e opções vêm do C++ (library.formats etc.).
Item {
    id: sheet
    objectName: "newProjectSheet"
    readonly property Theme theme: Theme {}
    property int step: 1
    property int formatIndex: 0
    property int sizeIndex: 1
    property int fps: 12
    property string background: "papel"
    property int frames: 8
    readonly property var format: library.formats[sheet.formatIndex]
    readonly property var size: sheet.format.resolucoes[Math.min(sheet.sizeIndex, sheet.format.resolucoes.length - 1)]
    readonly property bool narrow: width < 620
    property Component extra: null // um botão a mais no canto (PaperCraft: a música)
    signal closeRequested()

    onVisibleChanged: if (visible) { step = 1; nameField.text = library.suggestedName(); library.clearError() }

    MouseArea { // fundo escurecido: segura os toques (o Teatro fica por trás)
        anchors.fill: parent
        onClicked: sheet.closeRequested()
        Rectangle { anchors.fill: parent; color: "#66201A10" }
    }
    Item {
        id: panel
        property bool keyboardScope: true
        Accessible.role: Accessible.Dialog
        Accessible.name: qsTr("Criar Novo")
        anchors.centerIn: parent
        width: Math.min(sheet.width - (sheet.narrow ? 12 : 40), 820)
        height: Math.min(sheet.height - (sheet.narrow ? 12 : 40), sheet.step === 1 ? head.height + formats.height + 66 : 680)
        MouseArea { anchors.fill: parent } // toques no painel não fecham
        PaperPanel { seedKey: "criarNovo" }

        // ---- cabeçalho: título, passo e fechar
        Row {
            id: head
            x: 20
            y: 16
            spacing: 12
            FlipButton {
                objectName: "newProjectBackButton"
                visible: sheet.step === 2
                implicitWidth: 44; implicitHeight: 44; iconSize: 22
                icon: "arrowLeft"
                label: qsTr("Voltar aos formatos")
                onClicked: sheet.step = 1
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                Text { text: qsTr("Criar Novo"); font.pixelSize: 24; font.bold: true; color: sheet.theme.ink }
                Text {
                    text: sheet.step === 1 ? qsTr("Passo 1 de 2 · escolha o formato") : qsTr("Passo 2 de 2 · %1 (%2)").arg(sheet.format.nome).arg(sheet.format.proporcao)
                    font.pixelSize: 13
                    color: sheet.theme.inkSoft
                }
            }
        }
        Loader {
            sourceComponent: sheet.extra
            anchors.right: closeButton.left
            anchors.rightMargin: 10
            y: 16
        }
        FlipButton {
            id: closeButton
            objectName: "newProjectCloseButton"
            anchors.right: parent.right
            anchors.rightMargin: 16
            y: 16
            implicitWidth: 44; implicitHeight: 44; iconSize: 22
            icon: "close"
            label: qsTr("Fechar")
            onClicked: sheet.closeRequested()
        }

        // ---- passo 1: os quatro formatos
        Flickable {
            visible: sheet.step === 1
            anchors.top: head.bottom
            anchors.topMargin: 16
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 16
            clip: true
            contentHeight: formats.height
            boundsBehavior: Flickable.StopAtBounds
            Grid {
                id: formats
                property bool keyboardStart: true // ao abrir pelo teclado, o foco começa aqui (versão PaperCraft: FocusGuide)
                width: parent.width
                columns: sheet.narrow ? 2 : 4
                spacing: 12
                Repeater {
                    model: library.formats
                    Item {
                        id: fcard
                        required property int index
                        required property var modelData
                        objectName: "format_" + modelData.id
                        width: (formats.width - formats.spacing * (formats.columns - 1)) / formats.columns
                        height: width * 1.25
                        scale: fpress.pressed ? 0.95 : 1
                        Behavior on scale { enabled: !gestures.reduceMotion; NumberAnimation { duration: 150; easing.type: Easing.OutBack } }
                        PaperCard {
                            anchors.fill: parent
                            color: sheet.formatIndex === fcard.index ? sheet.theme.blueSoft : sheet.theme.paper
                            edgeColor: sheet.formatIndex === fcard.index ? sheet.theme.blue : sheet.theme.panelEdge
                            edgeWidth: sheet.formatIndex === fcard.index ? 2.4 : 1.6
                            radius: 14
                            shadow: 2.5
                            seedKey: fcard.modelData.id
                        }
                        Item { // a proporção, desenhada como um quadro emoldurado
                            id: preview
                            x: 12
                            y: 12
                            width: parent.width - 24
                            height: parent.height * 0.6
                            PaperCard {
                                anchors.centerIn: parent
                                width: Math.min(preview.width, preview.height * fcard.modelData.aspecto)
                                height: width / fcard.modelData.aspecto
                                texture: "madeira"
                                color: "#ECD2A6"
                                color2: "#C89E66"
                                edgeColor: "#7A552E"
                                edgeWidth: 1.2
                                radius: 3
                                wobble: 0.5
                                shadow: 2
                                seedKey: fcard.modelData.id + "quadro"
                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: 6
                                    color: "#F7FCFF"
                                    ArtItem {
                                        anchors.centerIn: parent
                                        width: Math.min(parent.width, parent.height) * 0.7
                                        height: width
                                        source: "logo-simbolo.svg"
                                        opacity: 0.85
                                    }
                                }
                            }
                        }
                        Column {
                            anchors.top: preview.bottom
                            anchors.topMargin: 8
                            anchors.horizontalCenter: parent.horizontalCenter
                            spacing: 2
                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: fcard.modelData.nome; font.pixelSize: 15; font.bold: true; color: sheet.theme.ink }
                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: fcard.modelData.proporcao; font.pixelSize: 14; color: sheet.theme.inkSoft }
                        }
                        TapHandler {
                            id: fpress
                            onTapped: fcard.choose()
                        }
                        Accessible.role: Accessible.Button
                        Accessible.name: fcard.modelData.nome + " " + fcard.modelData.proporcao
                        Accessible.focusable: true
                        Accessible.onPressAction: fcard.choose()
                        signal choose() // do toque, do teclado ou do leitor de tela
                        onChoose: { sheet.formatIndex = fcard.index; sheet.sizeIndex = fcard.modelData.padrao; sheet.step = 2 }
                    }
                }
            }
        }

        // ---- passo 2: as configurações básicas
        Flickable {
            id: settingsArea
            visible: sheet.step === 2
            anchors.top: head.bottom
            anchors.topMargin: 12
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: actions.top
            anchors.margins: 16
            clip: true
            contentHeight: settings.height
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: settings
                width: parent.width
                spacing: 14
                Text { text: qsTr("Nome do projeto"); font.pixelSize: 13; font.bold: true; color: sheet.theme.inkSoft }
                PaperField {
                    id: nameField
                    objectName: "newProjectName"
                    property bool keyboardStart: true
                    width: Math.min(parent.width, 420)
                    placeholder: qsTr("Meu flipbook")
                    label: qsTr("Nome do projeto")
                }
                Text { text: qsTr("Resolução"); font.pixelSize: 13; font.bold: true; color: sheet.theme.inkSoft }
                Flow {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: sheet.format.resolucoes
                        FlipButton {
                            required property int index
                            required property var modelData
                            objectName: "resolution_" + index
                            implicitHeight: 44
                            text: modelData.rotulo + " · " + modelData.texto
                            active: sheet.sizeIndex === index
                            onClicked: sheet.sizeIndex = index
                        }
                    }
                }
                Text { text: qsTr("Quadros por segundo"); font.pixelSize: 13; font.bold: true; color: sheet.theme.inkSoft }
                Flow {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: library.fpsOptions
                        FlipButton {
                            required property var modelData
                            objectName: "fps_" + modelData
                            implicitWidth: 64
                            implicitHeight: 44
                            text: modelData
                            label: qsTr("%1 quadros por segundo").arg(modelData)
                            active: sheet.fps === modelData
                            onClicked: sheet.fps = modelData
                        }
                    }
                }
                Text { text: qsTr("Fundo"); font.pixelSize: 13; font.bold: true; color: sheet.theme.inkSoft }
                Flow {
                    width: parent.width
                    spacing: 10
                    Repeater {
                        model: library.backgrounds
                        Item {
                            id: bg
                            required property var modelData
                            objectName: "background_" + modelData.id
                            width: 92
                            height: 78
                            Rectangle {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 52
                                height: 40
                                radius: 6
                                color: bg.modelData.cor
                                border.width: sheet.background === bg.modelData.id ? 3 : 1.5
                                border.color: sheet.background === bg.modelData.id ? sheet.theme.blue : sheet.theme.pencil
                            }
                            Text {
                                anchors.bottom: parent.bottom
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                text: bg.modelData.nome
                                elide: Text.ElideRight
                                font.pixelSize: 12
                                font.bold: sheet.background === bg.modelData.id
                                color: sheet.theme.ink
                            }
                            TapHandler { onTapped: sheet.background = bg.modelData.id }
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: qsTr("Fundo: %1").arg(bg.modelData.nome)
                            Accessible.checkable: true
                            Accessible.checked: sheet.background === bg.modelData.id
                            Accessible.focusable: true
                            Accessible.onPressAction: sheet.background = bg.modelData.id
                        }
                    }
                }
                Text { text: qsTr("Quadros para começar"); font.pixelSize: 13; font.bold: true; color: sheet.theme.inkSoft }
                Row {
                    spacing: 10
                    FlipButton { objectName: "framesMinus"; label: qsTr("Menos quadros. Agora: %1").arg(sheet.frames); implicitWidth: 48; implicitHeight: 48; icon: "minus"; enabled: sheet.frames > 1; onClicked: sheet.frames = Math.max(1, sheet.frames - (sheet.frames > 24 ? 6 : 1)) }
                    Text {
                        objectName: "framesValue"
                        width: 70
                        anchors.verticalCenter: parent.verticalCenter
                        horizontalAlignment: Text.AlignHCenter
                        text: sheet.frames
                        font.pixelSize: 24
                        font.bold: true
                        color: sheet.theme.ink
                    }
                    FlipButton { objectName: "framesPlus"; label: qsTr("Mais quadros. Agora: %1").arg(sheet.frames); implicitWidth: 48; implicitHeight: 48; icon: "plus"; enabled: sheet.frames < 240; onClicked: sheet.frames = Math.min(240, sheet.frames + (sheet.frames >= 24 ? 6 : 1)) }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("≈ %1 s").arg(Atelier.number(sheet.frames / sheet.fps, 1))
                        font.pixelSize: 14
                        color: sheet.theme.inkSoft
                    }
                }
            }
        }
        Item {
            id: actions
            visible: sheet.step === 2
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: library.lastError !== "" ? 104 : 76
            Text {
                objectName: "newProjectError"
                visible: library.lastError !== ""
                x: 20
                width: parent.width - 40
                text: library.lastError
                wrapMode: Text.Wrap
                font.pixelSize: 13
                font.bold: true
                color: sheet.theme.danger
            }
            Text {
                anchors.left: parent.left
                anchors.leftMargin: 20
                anchors.right: createButton.left
                anchors.rightMargin: 12
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 26
                text: sheet.size.texto + " · " + sheet.fps + " fps · " + (sheet.frames === 1 ? qsTr("1 quadro") : qsTr("%n quadros", "", sheet.frames))
                elide: Text.ElideRight
                font.pixelSize: 14
                color: sheet.theme.inkSoft
            }
            FlipButton {
                id: createButton
                objectName: "createProjectButton"
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 14
                implicitHeight: 52
                primary: true
                icon: "check"
                text: qsTr("Criar")
                onClicked: {
                    const ok = shell.createProject({ "nome": nameField.text, "formato": sheet.format.id,
                                                     "largura": sheet.size.largura, "altura": sheet.size.altura,
                                                     "fps": sheet.fps, "quadros": sheet.frames, "fundo": sheet.background,
                                                     "pasta": library.view === "pasta" ? library.folder : "" })
                    if (ok !== "")
                        sheet.closeRequested()
                }
            }
        }
    }
}
