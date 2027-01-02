import QtQuick
import QtQuick.Layouts
import FlipPad 1.0

// Albums (Mega Update, Parte 1): a biblioteca de sons do FlipPad, fora dos projetos. Categorias, favoritos, albums do
// usuário, busca, escuta (tocar/parar), informações e "pôr na timeline" (na agulha, na faixa atual). Os sons iniciais
// foram sintetizados pelo próprio FlipPad; as gravações do microfone entram em Vozes.
Rectangle {
    id: panel
    objectName: "soundLibraryPanel"
    readonly property Theme theme: Theme {}
    signal importRequested()
    // tirar um som da biblioteca apaga o arquivo: quem usa pode perguntar antes (PaperCraft). Recebe o nome e o que fazer.
    property var askFirst: null
    signal removeSound(string soundId, string name)
    onRemoveSound: (soundId, name) => panel.askFirst ? panel.askFirst(name, () => soundLibrary.remove(soundId)) : soundLibrary.remove(soundId)
    property string menuFor: ""      // som com o menu aberto
    property string renaming: ""     // som sendo renomeado
    property bool newAlbum: false
    color: theme.paper
    border.width: 1
    border.color: theme.panelEdge
    radius: 10

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            FlipIcon { name: "library"; size: 20; color: panel.theme.ink }
            Text { Layout.fillWidth: true; text: qsTr("Albums"); font.pixelSize: 15; font.bold: true; color: panel.theme.ink }
            FlipButton {
                objectName: "soundLibraryImport"
                implicitWidth: 34; implicitHeight: 34; iconSize: 18; icon: "import"; label: qsTr("Importar sons para a biblioteca")
                onClicked: panel.importRequested()
            }
        }
        Rectangle { // busca
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            radius: 8
            color: panel.theme.cream
            border.width: 1
            border.color: panel.theme.panelEdge
            FlipIcon { x: 6; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 16; color: panel.theme.inkSoft }
            TextInput {
                objectName: "soundLibrarySearch"
                Accessible.role: Accessible.EditableText
                Accessible.name: qsTr("Buscar som")
                anchors.fill: parent
                anchors.leftMargin: 28
                anchors.rightMargin: 6
                verticalAlignment: TextInput.AlignVCenter
                font.pixelSize: 13
                color: panel.theme.ink
                clip: true
                onTextChanged: soundLibrary.search = text
                Text { visible: parent.text === ""; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Buscar som"); font.pixelSize: 13; color: panel.theme.inkSoft }
            }
        }
        Flow { // categorias
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: soundLibrary.categories
                Rectangle {
                    objectName: "soundCategory_" + (modelData.key === "" ? "all" : modelData.key)
                    readonly property bool on: soundLibrary.category === modelData.key
                    width: chip.implicitWidth + 16
                    height: 26
                    radius: 13
                    color: on ? panel.theme.blue : panel.theme.cream
                    border.width: 1
                    border.color: on ? panel.theme.blueDark : panel.theme.panelEdge
                    Accessible.role: Accessible.PageTab
                    Accessible.name: modelData.name
                    Accessible.checkable: true
                    Accessible.checked: on
                    Accessible.selectable: true
                    Accessible.selected: on
                    Accessible.focusable: true
                    Accessible.onPressAction: open()
                    signal open()
                    onOpen: { soundLibrary.album = ""; soundLibrary.category = modelData.key }
                    Text { id: chip; anchors.centerIn: parent; text: modelData.name; font.pixelSize: 12; color: parent.on ? "white" : panel.theme.ink }
                    MouseArea { anchors.fill: parent; onClicked: parent.open() }
                }
            }
        }
        // albums do usuário (em "Meus albums")
        ColumnLayout {
            visible: soundLibrary.category === "albums"
            Layout.fillWidth: true
            spacing: 4
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: soundLibrary.albums
                    Rectangle {
                        readonly property bool on: soundLibrary.album === modelData.id
                        width: albumName.implicitWidth + 16
                        height: 26
                        radius: 6
                        color: on ? panel.theme.orange : panel.theme.orangeSoft
                        Accessible.role: Accessible.PageTab
                        Accessible.name: albumName.text
                        Accessible.checkable: true
                        Accessible.checked: on
                        Accessible.selectable: true
                        Accessible.selected: on
                        Accessible.focusable: true
                        Accessible.onPressAction: soundLibrary.album = on ? "" : modelData.id
                        Text { id: albumName; anchors.centerIn: parent; text: modelData.name + " (" + modelData.count + ")"; font.pixelSize: 12; color: panel.theme.ink }
                        MouseArea { anchors.fill: parent; onClicked: soundLibrary.album = parent.on ? "" : modelData.id }
                    }
                }
                Rectangle {
                    objectName: "soundLibraryNewAlbum"
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Novo album")
                    Accessible.focusable: true
                    Accessible.onPressAction: panel.newAlbum = true
                    width: 30; height: 26; radius: 6
                    color: panel.theme.cream
                    border.width: 1
                    border.color: panel.theme.panelEdge
                    FlipIcon { anchors.centerIn: parent; name: "plus"; size: 16; color: panel.theme.ink }
                    MouseArea { anchors.fill: parent; onClicked: panel.newAlbum = true }
                }
            }
            Rectangle {
                visible: panel.newAlbum
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                radius: 6
                border.width: 1
                border.color: panel.theme.blue
                TextInput {
                    id: albumInput
                    objectName: "soundLibraryAlbumName"
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Nome do album e Enter")
                    anchors.fill: parent
                    anchors.margins: 6
                    font.pixelSize: 13
                    focus: panel.newAlbum
                    onAccepted: {
                        const id = soundLibrary.createAlbum(text)
                        if (id !== "") soundLibrary.album = id
                        text = ""
                        panel.newAlbum = false
                    }
                    Text { visible: parent.text === ""; text: qsTr("Nome do album e Enter"); font.pixelSize: 13; color: panel.theme.inkSoft }
                }
            }
            Text {
                visible: soundLibrary.album !== ""
                text: qsTr("Excluir este album (os sons continuam)")
                Accessible.role: Accessible.Button
                Accessible.name: text
                Accessible.focusable: true
                Accessible.onPressAction: soundLibrary.deleteAlbum(soundLibrary.album)
                font.pixelSize: 11
                font.underline: true
                color: panel.theme.danger
                MouseArea { anchors.fill: parent; onClicked: soundLibrary.deleteAlbum(soundLibrary.album) }
            }
        }

        ListView { // os sons
            id: list
            objectName: "soundLibraryList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 4
            model: soundLibrary
            delegate: Rectangle {
                id: row
                objectName: "sound_" + name
                width: list.width
                height: panel.menuFor === soundId ? 112 : 50
                radius: 8
                color: soundLibrary.previewing === soundId ? panel.theme.blueSoft : panel.theme.cream
                border.width: 1
                border.color: panel.theme.panelEdge
                Accessible.role: Accessible.Grouping
                Accessible.name: name + ", " + categoryName + ", " + audioTrack.timeText(duration)
                RowLayout {
                    x: 4
                    width: parent.width - 8
                    height: 50
                    spacing: 4
                    FlipButton {
                        objectName: "soundPreview_" + name
                        implicitWidth: 34; implicitHeight: 34; iconSize: 16
                        icon: soundLibrary.previewing === soundId ? "stop" : "play"
                        label: soundLibrary.previewing === soundId ? qsTr("Parar") : qsTr("Escutar %1").arg(name)
                        onClicked: soundLibrary.preview(soundId)
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text {
                            visible: panel.renaming !== soundId
                            Layout.fillWidth: true
                            text: name
                            elide: Text.ElideRight
                            fontSizeMode: Text.HorizontalFit
                            minimumPixelSize: 10
                            font.pixelSize: 13
                            font.bold: true
                            color: panel.theme.ink
                        }
                        TextInput {
                            visible: panel.renaming === soundId
                            Accessible.role: Accessible.EditableText
                            Accessible.name: qsTr("Novo nome")
                            Layout.fillWidth: true
                            text: name
                            font.pixelSize: 13
                            focus: visible
                            onAccepted: { soundLibrary.rename(soundId, text); panel.renaming = "" }
                        }
                        Waveform {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 14
                            mode: "file"
                            peaks: model.peaks
                            duration: model.duration
                            trimStart: 0
                            trimEnd: model.duration
                            color: panel.theme.blue
                        }
                        Text { // Parte 3: encolhe com reticências (antes empurrava os botões da linha para fora do cartão)
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            fontSizeMode: Text.HorizontalFit
                            minimumPixelSize: 9
                            text: categoryName + " · " + format + " · " + audioTrack.timeText(duration)
                            font.pixelSize: 10
                            color: panel.theme.inkSoft
                        }
                    }
                    FlipButton {
                        implicitWidth: 30; implicitHeight: 30; iconSize: 16; icon: "star"; active: favorite
                        label: favorite ? qsTr("Tirar dos favoritos") : qsTr("Favoritar")
                        onClicked: soundLibrary.setFavorite(soundId, !favorite)
                    }
                    FlipButton {
                        objectName: "soundAdd_" + name
                        implicitWidth: 34; implicitHeight: 34; iconSize: 18; icon: "plus"; primary: true
                        label: qsTr("Pôr %1 na timeline").arg(name)
                        onClicked: soundLibrary.addToTimeline(soundId)
                    }
                    FlipButton {
                        implicitWidth: 30; implicitHeight: 30; iconSize: 16; icon: "more"; label: qsTr("Mais opções")
                        onClicked: panel.menuFor = panel.menuFor === soundId ? "" : soundId
                    }
                }
                Flow { // menu do som
                    visible: panel.menuFor === soundId
                    x: 6
                    y: 54
                    width: parent.width - 12
                    spacing: 4
                    Repeater {
                        model: [{ key: "rename", text: qsTr("Renomear") }, { key: "info", text: qsTr("Informações") }, { key: "remove", text: qsTr("Remover") }]
                        Rectangle {
                            width: t.implicitWidth + 14; height: 24; radius: 6
                            color: modelData.key === "remove" ? "#FBE1DC" : panel.theme.paper
                            border.width: 1
                            border.color: panel.theme.panelEdge
                            Accessible.role: Accessible.Button
                            Accessible.name: modelData.text + ": " + name
                            Accessible.focusable: true
                            Accessible.onPressAction: menuItem.clicked(null)
                            Text { id: t; anchors.centerIn: parent; text: modelData.text; font.pixelSize: 11; color: panel.theme.ink }
                            MouseArea {
                                id: menuItem
                                anchors.fill: parent
                                onClicked: {
                                    if (modelData.key === "rename") panel.renaming = soundId
                                    else if (modelData.key === "remove") panel.removeSound(soundId, name)
                                    else {
                                        const i = soundLibrary.info(soundId)
                                        soundLibrary.clearStatus()
                                        infoText.text = i.name + " — " + i.categoryName + ", " + i.format + ", " + audioTrack.timeText(i.duration)
                                                      + ", " + Math.round(i.bytes / 1024) + " KB, " + i.license
                                                      + (i.albums.length ? ", " + qsTr("albums: %1").arg(i.albums.join(", ")) : "")
                                    }
                                    if (modelData.key !== "info") panel.menuFor = ""
                                }
                            }
                        }
                    }
                    Repeater { // pôr num album
                        model: soundLibrary.albums
                        Rectangle {
                            readonly property bool inside: albums.indexOf(modelData.id) >= 0
                            width: a.implicitWidth + 14; height: 24; radius: 6
                            color: inside ? panel.theme.orange : panel.theme.orangeSoft
                            Accessible.role: Accessible.CheckBox
                            Accessible.name: qsTr("No album %1").arg(modelData.name)
                            Accessible.checkable: true
                            Accessible.checked: inside
                            Accessible.focusable: true
                            Accessible.onPressAction: turn()
                            signal turn()
                            onTurn: inside ? soundLibrary.removeFromAlbum(soundId, modelData.id) : soundLibrary.addToAlbum(soundId, modelData.id)
                            Text { id: a; anchors.centerIn: parent; text: (parent.inside ? "✓ " : "+ ") + modelData.name; font.pixelSize: 11; color: panel.theme.ink }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: parent.turn()
                            }
                        }
                    }
                }
            }
            Column { // vazio, ou (primeira vez) os sons iniciais ainda sendo sintetizados em segundo plano
                anchors.centerIn: parent
                width: parent.width - 20
                visible: list.count === 0
                spacing: 6
                PaperLoader {
                    objectName: "soundLibraryPreparing"
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: soundLibrary.preparingBuiltins
                    size: 34
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: soundLibrary.preparingBuiltins ? qsTr("Preparando os sons iniciais…")
                        : soundLibrary.category === "voices" ? qsTr("As gravações do microfone aparecem aqui.") : qsTr("Nenhum som aqui.")
                    font.pixelSize: 12
                    color: panel.theme.inkSoft
                }
            }
        }
        Text {
            id: infoText
            objectName: "soundLibraryInfo"
            visible: text !== ""
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: panel.theme.ink
            MouseArea { anchors.fill: parent; onClicked: infoText.text = "" }
        }
        Text {
            visible: soundLibrary.busy || soundLibrary.status !== ""
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: soundLibrary.busy ? qsTr("Lendo os sons…") : soundLibrary.status
            font.pixelSize: 11
            color: panel.theme.inkSoft
            MouseArea { anchors.fill: parent; onClicked: soundLibrary.clearStatus() }
        }
        Text {
            visible: soundLibrary.missingBuiltins > 0
            Layout.fillWidth: true
            text: qsTr("Restaurar os sons iniciais")
            font.pixelSize: 11
            font.underline: true
            color: panel.theme.blueDark
            MouseArea { anchors.fill: parent; onClicked: soundLibrary.restoreBuiltins() }
        }
    }
}
