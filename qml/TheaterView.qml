import QtQuick
import FlipPad 1.0

// O TEATRO (V.3; Mega Update, Parte 3): a central de projetos, sobre o mesmo papel laranja da abertura (o vídeo de
// referência); cada projeto é um caderninho de espiral recortado. Os projetos vêm do armazenamento real
// (ProjectLibrary, C++): miniaturas do conteúdo, data da última edição, resolução, quadros e FPS. Buscar, ordenar,
// recentes, favoritos, pastas e a LIXEIRA (restaurar ou apagar de vez, com confirmação); menu de cada projeto (abrir,
// renomear, duplicar, favoritar, mover, excluir com confirmação e desfazer) e "Criar Novo". Computador: barra lateral e
// grade larga; celular: abas que rolam e cartões em duas colunas, com menus grandes para o dedo.
Item {
    id: root
    objectName: "theaterRoot"
    readonly property Theme theme: Theme {}
    readonly property bool wide: width >= 760
    property alias logoItem: logo // a abertura 3D (PaperCraft) pousa a maquete exatamente aqui
    property bool newOpen: false
    property string menuPath: ""
    property string menuName: ""
    property bool menuFavorite: false
    property string dialog: "" // "", "menu", "renomear", "mover", "excluir", "pasta"
    // o que o diálogo pergunta, em palavras (a versão PaperCraft diz isso ao leitor de tela)
    readonly property string dialogWords: dialogTitle.text + (dialog === "excluir" ? " " + trashWords.text : dialog === "apagar" || dialog === "esvaziar" ? " " + goneWords.text : "")

    // a versão PaperCraft tem as configurações aqui (a engrenagem) e um botão a mais na folha de "Criar Novo"
    property bool settingsAvailable: false
    property bool settingsOpen: false
    property Component projectSheetExtra: null
    signal settingsRequested()
    signal deleted() // um projeto foi mesmo excluído (depois da confirmação)
    readonly property bool modal: root.dialog !== "" || root.newOpen // o que está atrás de um diálogo fica desligado (teclado e leitor de tela)

    onVisibleChanged: if (visible) library.clearError()

    TextureItem { // o papel laranja (o mesmo da abertura: a passagem de uma para a outra é contínua)
        anchors.fill: parent
        kind: "papel"
        color: root.theme.orangePaper
        color2: root.theme.orangePaperDark
        strength: 1.2
    }

    // ------------------------------------------------------------------ cabeçalho
    Item {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        height: root.wide ? 64 : 112
        enabled: !root.modal
        ArtItem {
            id: logo
            source: !root.wide ? "logo-simbolo.svg" : root.theme.night === true ? "logo-horizontal-fundo-escuro.svg" : "logo-horizontal.svg" // (night: só no tema da PaperCraft)
            height: root.wide ? 52 : 50
            width: height * aspectRatio
            anchors.left: parent.left
            y: root.wide ? 6 : 0
        }
        Column {
            anchors.left: logo.right
            anchors.leftMargin: 12
            y: root.wide ? 8 : 2
            Text { objectName: "theaterTitle"; text: qsTr("Teatro"); font.pixelSize: root.wide ? 26 : 22; font.bold: true; color: root.theme.ink }
            Text {
                text: library.totalCount === 1 ? qsTr("1 projeto") : qsTr("%n projetos", "", library.totalCount)
                font.pixelSize: 13
                color: root.theme.textOnOrange
            }
        }
        PaperField {
            id: search
            objectName: "theaterSearch"
            icon: "search"
            placeholder: qsTr("Buscar pelo nome")
            width: root.wide ? Math.min(340, header.width * 0.32) : header.width - (gearButton.visible ? gearButton.width + 10 : 0)
            x: root.wide ? createButton.x - 14 - width : 0
            y: root.wide ? 10 : 62
            onTextChanged: library.search = text
        }
        FlipButton {
            id: createButton
            objectName: "createNewButton"
            property bool keyboardStart: true
            anchors.right: parent.right
            anchors.rightMargin: root.wide && gearButton.visible ? gearButton.width + 12 : 0
            y: root.wide ? 6 : 0
            implicitHeight: root.wide ? 52 : 50
            primary: true
            icon: "sparkle"
            text: qsTr("Criar Novo")
            onClicked: root.newOpen = true
        }
        FlipButton { // as configurações do aplicativo (na tela estreita, ao lado da busca)
            id: gearButton
            objectName: "theaterSettingsButton"
            visible: root.settingsAvailable
            anchors.right: parent.right
            y: root.wide ? 6 : 58
            implicitWidth: 52
            implicitHeight: 52
            icon: "gear"
            iconSize: 30
            iconColor: root.theme.iconGear
            label: qsTr("Configurações")
            opens: true
            active: root.settingsAvailable ? root.settingsOpen : false
            onClicked: root.settingsRequested()
        }
    }

    // ------------------------------------------------------------------ seções e pastas
    Component {
        id: sectionButtons
        Grid { // computador: uma coluna na barra lateral; celular: uma fileira que rola
            columns: root.wide ? 1 : 99
            spacing: 8
            FlipButton { objectName: "viewRecent"; implicitHeight: 42; text: qsTr("Recentes"); choice: true; active: library.view === "recentes"; onClicked: library.view = "recentes" }
            FlipButton { objectName: "viewAll"; implicitHeight: 42; text: qsTr("Todos"); choice: true; active: library.view === "todos"; onClicked: library.view = "todos" }
            FlipButton { objectName: "viewFavorites"; implicitHeight: 42; icon: "starFilled"; iconSize: 18; text: qsTr("Favoritos"); choice: true; active: library.view === "favoritos"; onClicked: library.view = "favoritos" }
            Repeater {
                model: library.folders
                FlipButton {
                    required property string modelData
                    objectName: "folder_" + modelData
                    implicitHeight: 42
                    icon: "folder"
                    iconSize: 18
                    text: modelData
                    choice: true; active: library.view === "pasta" && library.folder === modelData
                    onClicked: library.folder = modelData
                }
            }
            FlipButton { objectName: "newFolderButton"; implicitHeight: 42; icon: "folderPlus"; iconSize: 20; label: qsTr("Nova pasta"); onClicked: { folderField.text = ""; root.dialog = "pasta" } }
            FlipButton {
                objectName: "viewTrash"
                implicitHeight: 42
                icon: "trash"
                iconSize: 18
                text: library.trashItems.length > 0 ? qsTr("Lixeira (%1)").arg(library.trashItems.length) : qsTr("Lixeira")
                choice: true; active: library.view === "lixeira"
                onClicked: library.view = "lixeira"
            }
        }
    }
    Item {
        id: sidebar
        visible: root.wide
        enabled: !root.modal
        anchors.left: parent.left
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        anchors.margins: 12
        width: 210
        PaperPanel { seedKey: "teatroLateral" }
        Flickable {
            anchors.fill: parent
            anchors.margins: 12
            clip: true
            contentHeight: sideColumn.height
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: sideColumn
                width: parent.width
                spacing: 10
                Text { text: qsTr("Projetos"); font.pixelSize: 13; font.bold: true; color: root.theme.inkSoft }
                Loader { width: parent.width; sourceComponent: sectionButtons }
                Text { text: qsTr("Ordenar por"); font.pixelSize: 13; font.bold: true; color: root.theme.inkSoft; visible: library.view !== "recentes" && library.view !== "lixeira" }
                Column {
                    visible: library.view !== "recentes" && library.view !== "lixeira"
                    spacing: 6
                    FlipButton { objectName: "sortEdited"; implicitHeight: 38; text: qsTr("Última edição"); choice: true; active: library.sortMode === "edicao"; onClicked: library.sortMode = "edicao" }
                    FlipButton { objectName: "sortCreated"; implicitHeight: 38; text: qsTr("Criação"); choice: true; active: library.sortMode === "criacao"; onClicked: library.sortMode = "criacao" }
                    FlipButton { objectName: "sortName"; implicitHeight: 38; text: qsTr("Nome"); choice: true; active: library.sortMode === "nome"; onClicked: library.sortMode = "nome" }
                }
            }
        }
    }
    Flickable { // celular: as seções numa fileira que rola
        id: tabs
        visible: !root.wide
        enabled: !root.modal
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.margins: 12
        height: 46
        clip: true
        contentWidth: tabRow.implicitWidth
        boundsBehavior: Flickable.StopAtBounds
        Row {
            id: tabRow
            spacing: 8
            Loader { sourceComponent: sectionButtons }
        }
    }
    Row { // celular: a ordem
        id: sortRow
        visible: !root.wide && library.view !== "recentes" && library.view !== "lixeira"
        enabled: !root.modal
        anchors.left: parent.left
        anchors.top: tabs.bottom
        anchors.leftMargin: 12
        anchors.topMargin: 4
        spacing: 6
        FlipIcon { name: "sort"; size: 20; color: root.theme.textOnOrange; anchors.verticalCenter: parent.verticalCenter }
        FlipButton { implicitHeight: 36; text: qsTr("Edição"); choice: true; active: library.sortMode === "edicao"; onClicked: library.sortMode = "edicao" }
        FlipButton { implicitHeight: 36; text: qsTr("Criação"); choice: true; active: library.sortMode === "criacao"; onClicked: library.sortMode = "criacao" }
        FlipButton { implicitHeight: 36; text: qsTr("Nome"); choice: true; active: library.sortMode === "nome"; onClicked: library.sortMode = "nome" }
    }

    // ------------------------------------------------------------------ os projetos
    GridView {
        id: grid
        objectName: "projectGrid"
        enabled: !root.modal
        anchors.left: root.wide ? sidebar.right : parent.left
        anchors.right: parent.right
        anchors.top: root.wide ? header.bottom : (sortRow.visible ? sortRow.bottom : tabs.bottom)
        anchors.bottom: parent.bottom
        anchors.margins: 12
        clip: true
        model: library
        readonly property int columns: Math.max(root.wide ? 2 : 2, Math.floor(width / (root.wide ? 250 : 170)))
        cellWidth: Math.floor(width / columns)
        cellHeight: Math.round((cellWidth - 32) * 0.58) + 128
        boundsBehavior: Flickable.StopAtBounds
        delegate: ProjectCard {
            width: grid.cellWidth
            height: grid.cellHeight
            onOpenRequested: shell.openProject(path) // danificado: o editor tenta a cópia de segurança e avisa
            onMenuRequested: { root.menuPath = path; root.menuName = name; root.menuFavorite = favorite; root.dialog = "menu" }
        }
    }
    // ------------------------------------------------------------------ a lixeira
    Item {
        id: trashView
        objectName: "trashView"
        visible: library.view === "lixeira"
        enabled: !root.modal
        anchors.fill: grid
        Column {
            id: trashHeader
            width: parent.width
            spacing: 8
            Row {
                spacing: 10
                FlipButton {
                    objectName: "emptyTrashButton"
                    visible: library.trashItems.length > 0
                    implicitHeight: 42
                    icon: "trash"
                    danger: true
                    text: qsTr("Esvaziar a lixeira")
                    onClicked: root.dialog = "esvaziar"
                }
            }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: library.trashItems.length === 0 ? qsTr("A lixeira está vazia.") : qsTr("Projetos excluídos ficam aqui até você restaurar ou apagar de vez.")
                font.pixelSize: 14
                font.bold: library.trashItems.length === 0
                color: root.theme.textOnOrange
            }
        }
        ListView {
            objectName: "trashList"
            anchors.top: trashHeader.bottom
            anchors.topMargin: 10
            anchors.bottom: parent.bottom
            width: parent.width
            clip: true
            spacing: 8
            boundsBehavior: Flickable.StopAtBounds
            model: library.trashItems
            delegate: Item {
                required property var modelData
                required property int index
                width: ListView.view.width
                height: 64
                PaperCard {
                    anchors.fill: parent
                    color: root.theme.paper
                    edgeColor: root.theme.cutInk
                    edgeWidth: 2
                    radius: 14
                    shadow: 3
                    seedKey: modelData.path
                }
                FlipIcon { x: 14; anchors.verticalCenter: parent.verticalCenter; name: "file"; size: 24; color: root.theme.inkSoft }
                Column {
                    x: 48
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 48 - trashButtons.width - 16
                    Text { width: parent.width; text: modelData.name; elide: Text.ElideRight; font.pixelSize: 15; font.bold: true; color: root.theme.ink }
                    Text { width: parent.width; text: modelData.when; elide: Text.ElideRight; font.pixelSize: 12; color: root.theme.inkSoft }
                }
                Row {
                    id: trashButtons
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    FlipButton { objectName: "restore_" + index; implicitHeight: 42; icon: "restore"; text: root.wide ? qsTr("Restaurar") : ""; label: qsTr("Restaurar"); onClicked: library.restoreFromTrash(modelData.path) }
                    FlipButton {
                        objectName: "deleteForever_" + index
                        implicitHeight: 42
                        icon: "trash"
                        danger: true
                        text: root.wide ? qsTr("Apagar de vez") : ""
                        label: qsTr("Apagar de vez")
                        onClicked: { root.menuPath = modelData.path; root.menuName = modelData.name; root.dialog = "apagar" }
                    }
                }
            }
        }
    }

    Column { // vazio
        objectName: "theaterEmpty"
        enabled: !root.modal
        visible: library.count === 0 && library.view !== "lixeira"
        anchors.centerIn: grid
        width: Math.min(grid.width - 24, 380)
        spacing: 12
        ArtItem { anchors.horizontalCenter: parent.horizontalCenter; width: 120; height: 120; source: "logo-simbolo.svg"; opacity: 0.85 }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: library.search !== "" ? qsTr("Nenhum projeto com \"%1\".").arg(library.search)
                : library.view === "favoritos" ? qsTr("Nenhum favorito ainda: toque na estrela de um projeto.")
                : library.view === "pasta" ? qsTr("Esta pasta está vazia.")
                : qsTr("Nenhum projeto ainda. Que tal começar o primeiro flipbook?")
            font.pixelSize: 16
            color: root.theme.ink
        }
        FlipButton {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: library.view !== "pasta" && library.search === ""
            primary: true
            icon: "sparkle"
            text: qsTr("Criar Novo")
            onClicked: root.newOpen = true
        }
        FlipButton {
            objectName: "removeFolderButton"
            anchors.horizontalCenter: parent.horizontalCenter
            visible: library.view === "pasta" && library.search === ""
            icon: "trash"
            danger: true
            text: qsTr("Remover a pasta")
            onClicked: library.removeFolder(library.folder)
        }
    }

    // ------------------------------------------------------------------ avisos (lixeira com desfazer, erros)
    PaperCard {
        id: theaterMessage
        objectName: "theaterMessage"
        z: 5
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 18
        width: Math.min(parent.width - 24, messageRow.implicitWidth + 32)
        height: messageRow.implicitHeight + 22
        color: library.lastError !== "" ? root.theme.danger : root.theme.ink
        edgeColor: library.lastError !== "" ? root.theme.danger : root.theme.ink // (não `color`: o mesmo sinal, laço)
        radius: 14
        Row {
            id: messageRow
            anchors.centerIn: parent
            spacing: 12
            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, root.width - 190)
                text: library.lastError !== "" ? library.lastError : library.message
                wrapMode: Text.Wrap
                font.pixelSize: 14
                font.bold: true
                color: "#FFF9EC"
            }
            FlipButton {
                objectName: "undoRemoveButton"
                visible: library.canUndo && library.lastError === ""
                implicitHeight: 38
                text: qsTr("Desfazer")
                onClicked: library.undoRemove()
            }
        }
        Timer { running: parent.visible; interval: 6000; onTriggered: { library.clearMessage(); library.clearError() } }
    }

    // ------------------------------------------------------------------ menus e diálogos (grandes para o dedo)
    MouseArea { // o fundo escurece suavemente atrás do menu/diálogo (tocar fora fecha)
        visible: opacity > 0.01
        opacity: root.dialog !== "" ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: root.theme.normal } }
        enabled: root.dialog !== ""
        anchors.fill: parent
        z: 8
        onClicked: root.dialog = ""
        Rectangle { anchors.fill: parent; color: "#55201A10" }
    }
    Item {
        id: dialogBox
        objectName: "theaterDialog"
        property bool keyboardScope: true
        Accessible.role: Accessible.Dialog
        Accessible.name: dialogTitle.text
        z: 9
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: root.wide ? parent.verticalCenter : undefined
        anchors.bottom: root.wide ? undefined : parent.bottom
        anchors.bottomMargin: 10
        width: Math.min(parent.width - 20, 420)
        height: dialogColumn.implicitHeight + 36
        MouseArea { anchors.fill: parent } // toques dentro não fecham
        PaperPanel { seedKey: "teatroMenu" }
        Column {
            id: dialogColumn
            x: 18
            y: 18
            width: parent.width - 36
            spacing: 10
            Text {
                id: dialogTitle
                width: parent.width
                text: root.dialog === "pasta" ? qsTr("Nova pasta")
                    : root.dialog === "excluir" ? qsTr("Excluir \"%1\"?").arg(root.menuName)
                    : root.dialog === "apagar" ? qsTr("Apagar \"%1\" de vez?").arg(root.menuName)
                    : root.dialog === "esvaziar" ? qsTr("Esvaziar a lixeira?")
                    : root.dialog === "renomear" ? qsTr("Renomear")
                    : root.dialog === "mover" ? qsTr("Mover \"%1\" para…").arg(root.menuName)
                    : root.menuName
                elide: Text.ElideRight
                font.pixelSize: 19
                font.bold: true
                color: root.theme.ink
            }
            // --- menu do projeto
            Column {
                visible: root.dialog === "menu"
                width: parent.width
                spacing: 8
                FlipButton { objectName: "menuOpen"; width: parent.width; implicitHeight: 48; icon: "folder"; text: qsTr("Abrir"); onClicked: { root.dialog = ""; shell.openProject(root.menuPath) } }
                FlipButton { objectName: "menuRename"; width: parent.width; implicitHeight: 48; icon: "rename"; text: qsTr("Renomear"); onClicked: { renameField.text = root.menuName; root.dialog = "renomear" } }
                FlipButton { objectName: "menuDuplicate"; width: parent.width; implicitHeight: 48; icon: "duplicate"; text: qsTr("Duplicar"); onClicked: { library.duplicateProject(root.menuPath); root.dialog = "" } }
                FlipButton {
                    objectName: "menuFavorite"
                    width: parent.width
                    implicitHeight: 48
                    icon: root.menuFavorite ? "star" : "starFilled"
                    text: root.menuFavorite ? qsTr("Tirar dos favoritos") : qsTr("Favoritar")
                    onClicked: { library.setFavorite(root.menuPath, !root.menuFavorite); root.dialog = "" }
                }
                FlipButton { objectName: "menuMove"; width: parent.width; implicitHeight: 48; icon: "folder"; text: qsTr("Mover para pasta"); onClicked: root.dialog = "mover" }
                FlipButton { objectName: "menuDelete"; width: parent.width; implicitHeight: 48; icon: "trash"; danger: true; text: qsTr("Excluir"); onClicked: root.dialog = "excluir" }
            }
            // --- renomear
            PaperField {
                id: renameField
                objectName: "renameField"
                visible: root.dialog === "renomear"
                width: parent.width
                onAccepted: if (library.renameProject(root.menuPath, renameField.text)) root.dialog = ""
            }
            // --- nova pasta
            PaperField {
                id: folderField
                objectName: "folderNameField"
                visible: root.dialog === "pasta"
                width: parent.width
                placeholder: qsTr("Nome da pasta")
                onAccepted: if (library.createFolder(folderField.text)) root.dialog = ""
            }
            // --- mover
            Column {
                visible: root.dialog === "mover"
                width: parent.width
                spacing: 8
                FlipButton { objectName: "moveToRoot"; width: parent.width; implicitHeight: 46; icon: "theater"; text: qsTr("Sem pasta (Teatro)"); onClicked: { if (library.moveToFolder(root.menuPath, "")) root.dialog = "" } }
                Repeater {
                    model: library.folders
                    FlipButton {
                        required property string modelData
                        objectName: "moveTo_" + modelData
                        width: parent.width
                        implicitHeight: 46
                        icon: "folder"
                        text: modelData
                        onClicked: { if (library.moveToFolder(root.menuPath, modelData)) root.dialog = "" }
                    }
                }
                Text {
                    visible: library.folders.length === 0
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: qsTr("Ainda não há pastas. Crie uma com o botão de pasta em \"Projetos\".")
                    font.pixelSize: 13
                    color: root.theme.inkSoft
                }
            }
            // --- confirmar exclusão
            Text {
                id: trashWords
                visible: root.dialog === "excluir"
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("O projeto sai do Teatro e vai para a lixeira (.teatro/lixeira, na pasta de projetos). Logo depois dá para desfazer.")
                font.pixelSize: 14
                color: root.theme.ink
            }
            Text {
                id: goneWords
                visible: root.dialog === "apagar" || root.dialog === "esvaziar"
                width: parent.width
                wrapMode: Text.Wrap
                text: root.dialog === "apagar" ? qsTr("O arquivo é apagado do aparelho. Isso não pode ser desfeito.")
                                               : (library.trashItems.length === 1 ? qsTr("O projeto que está na lixeira é apagado do aparelho. Isso não pode ser desfeito.")
                                                  : qsTr("Todos os %n projetos da lixeira são apagados do aparelho. Isso não pode ser desfeito.", "", library.trashItems.length))
                font.pixelSize: 14
                color: root.theme.ink
            }
            Text {
                visible: library.lastError !== "" && root.dialog !== "menu" && root.dialog !== ""
                width: parent.width
                wrapMode: Text.Wrap
                text: library.lastError
                font.pixelSize: 13
                font.bold: true
                color: root.theme.danger
            }
            Row {
                visible: root.dialog !== "menu"
                anchors.right: parent.right
                spacing: 10
                FlipButton { objectName: "dialogCancel"; implicitHeight: 46; text: qsTr("Cancelar"); onClicked: { library.clearError(); root.dialog = "" } }
                FlipButton {
                    objectName: "dialogConfirm"
                    visible: root.dialog !== "mover"
                    implicitHeight: 46
                    primary: root.dialog !== "excluir" && root.dialog !== "apagar" && root.dialog !== "esvaziar"
                    danger: !primary
                    text: root.dialog === "excluir" ? qsTr("Excluir") : root.dialog === "apagar" ? qsTr("Apagar de vez")
                        : root.dialog === "esvaziar" ? qsTr("Esvaziar") : root.dialog === "pasta" ? qsTr("Criar pasta") : qsTr("Renomear")
                    onClicked: {
                        if (root.dialog === "excluir") { if (library.removeProject(root.menuPath)) root.deleted(); root.dialog = "" }
                        else if (root.dialog === "apagar") { if (library.deleteForever(root.menuPath)) root.deleted(); root.dialog = "" }
                        else if (root.dialog === "esvaziar") { if (library.emptyTrash() > 0) root.deleted(); root.dialog = "" }
                        else if (root.dialog === "pasta") { if (library.createFolder(folderField.text)) root.dialog = "" }
                        else if (library.renameProject(root.menuPath, renameField.text)) root.dialog = ""
                    }
                }
            }
        }
    }

    NewProjectSheet {
        id: newSheet
        anchors.fill: parent
        z: 12
        extra: root.projectSheetExtra
        onCloseRequested: root.newOpen = false
    }

    // movimento de papel (dez/2026): o menu e os diálogos desdobram na mesa; os avisos sobem como bilhetes; a folha de
    // "Criar Novo" sobe do pé da tela
    PaperMotion {
        target: theaterMessage
        open: library.message !== "" || (library.lastError !== "" && root.dialog === "" && !root.newOpen)
        from: "bottom"
        tilt: -1.5
        foldOnClose: false
    }
    PaperMotion { target: dialogBox; open: root.dialog !== ""; from: root.wide ? "center" : "bottom"; tilt: 1.6; foldOnClose: false }
    PaperMotion { target: newSheet; open: root.newOpen; from: "bottom"; tilt: 0.6 }
}
