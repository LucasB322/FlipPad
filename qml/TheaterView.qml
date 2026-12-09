import QtQuick
import FlipPad 1.0

// O TEATRO (V.3): a central de projetos, uma pequena sala de animação sobre a mesa do ateliê. Os projetos vêm do
// armazenamento real (ProjectLibrary, C++): miniaturas do conteúdo, data da última edição, resolução, quadros e FPS.
// Buscar, ordenar, recentes, favoritos e pastas; menu de cada projeto (abrir, renomear, duplicar, favoritar, mover,
// excluir com confirmação e desfazer) e "Criar Novo". Computador: barra lateral e grade larga; celular: abas que rolam
// e cartões em duas colunas, com menus grandes para o dedo.
Item {
    id: root
    objectName: "theaterRoot"
    readonly property Theme theme: Theme {}
    readonly property bool wide: width >= 760
    property bool newOpen: false
    property string menuPath: ""
    property string menuName: ""
    property bool menuFavorite: false
    property string dialog: "" // "", "menu", "renomear", "mover", "excluir", "pasta"

    onVisibleChanged: if (visible) library.clearError()

    TextureItem { // a mesa
        anchors.fill: parent
        kind: "madeira"
        color: root.theme.desk
        color2: root.theme.deskDark
        strength: 0.4
    }

    // ------------------------------------------------------------------ cabeçalho
    Item {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        height: root.wide ? 64 : 112
        ArtItem {
            id: logo
            source: root.wide ? "logo-horizontal.svg" : "logo-simbolo.svg"
            height: root.wide ? 52 : 50
            width: height * aspectRatio
            anchors.left: parent.left
            y: root.wide ? 6 : 0
        }
        Column {
            anchors.left: logo.right
            anchors.leftMargin: 12
            y: root.wide ? 8 : 2
            Text { objectName: "theaterTitle"; text: "Teatro"; font.pixelSize: root.wide ? 26 : 22; font.bold: true; color: root.theme.ink }
            Text {
                text: library.totalCount === 1 ? "1 projeto" : library.totalCount + " projetos"
                font.pixelSize: 13
                color: "#5C4024"
            }
        }
        PaperField {
            id: search
            objectName: "theaterSearch"
            icon: "search"
            placeholder: "Buscar pelo nome"
            width: root.wide ? Math.min(340, header.width * 0.32) : header.width
            x: root.wide ? createButton.x - 14 - width : 0
            y: root.wide ? 10 : 62
            onTextChanged: library.search = text
        }
        FlipButton {
            id: createButton
            objectName: "createNewButton"
            anchors.right: parent.right
            y: root.wide ? 6 : 0
            implicitHeight: root.wide ? 52 : 50
            primary: true
            icon: "sparkle"
            text: "Criar Novo"
            onClicked: root.newOpen = true
        }
    }

    // ------------------------------------------------------------------ seções e pastas
    Component {
        id: sectionButtons
        Grid { // computador: uma coluna na barra lateral; celular: uma fileira que rola
            columns: root.wide ? 1 : 99
            spacing: 8
            FlipButton { objectName: "viewRecent"; implicitHeight: 42; text: "Recentes"; active: library.view === "recentes"; onClicked: library.view = "recentes" }
            FlipButton { objectName: "viewAll"; implicitHeight: 42; text: "Todos"; active: library.view === "todos"; onClicked: library.view = "todos" }
            FlipButton { objectName: "viewFavorites"; implicitHeight: 42; icon: "starFilled"; iconSize: 18; text: "Favoritos"; active: library.view === "favoritos"; onClicked: library.view = "favoritos" }
            Repeater {
                model: library.folders
                FlipButton {
                    required property string modelData
                    objectName: "folder_" + modelData
                    implicitHeight: 42
                    icon: "folder"
                    iconSize: 18
                    text: modelData
                    active: library.view === "pasta" && library.folder === modelData
                    onClicked: library.folder = modelData
                }
            }
            FlipButton { objectName: "newFolderButton"; implicitHeight: 42; icon: "folderPlus"; iconSize: 20; label: "Nova pasta"; onClicked: { folderField.text = ""; root.dialog = "pasta" } }
        }
    }
    Item {
        id: sidebar
        visible: root.wide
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
                Text { text: "Projetos"; font.pixelSize: 13; font.bold: true; color: root.theme.inkSoft }
                Loader { width: parent.width; sourceComponent: sectionButtons }
                Text { text: "Ordenar por"; font.pixelSize: 13; font.bold: true; color: root.theme.inkSoft; visible: library.view !== "recentes" }
                Column {
                    visible: library.view !== "recentes"
                    spacing: 6
                    FlipButton { objectName: "sortEdited"; implicitHeight: 38; text: "Última edição"; active: library.sortMode === "edicao"; onClicked: library.sortMode = "edicao" }
                    FlipButton { objectName: "sortCreated"; implicitHeight: 38; text: "Criação"; active: library.sortMode === "criacao"; onClicked: library.sortMode = "criacao" }
                    FlipButton { objectName: "sortName"; implicitHeight: 38; text: "Nome"; active: library.sortMode === "nome"; onClicked: library.sortMode = "nome" }
                }
            }
        }
    }
    Flickable { // celular: as seções numa fileira que rola
        id: tabs
        visible: !root.wide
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
        visible: !root.wide && library.view !== "recentes"
        anchors.left: parent.left
        anchors.top: tabs.bottom
        anchors.leftMargin: 12
        anchors.topMargin: 4
        spacing: 6
        FlipIcon { name: "sort"; size: 20; color: "#5C4024"; anchors.verticalCenter: parent.verticalCenter }
        FlipButton { implicitHeight: 36; text: "Edição"; active: library.sortMode === "edicao"; onClicked: library.sortMode = "edicao" }
        FlipButton { implicitHeight: 36; text: "Criação"; active: library.sortMode === "criacao"; onClicked: library.sortMode = "criacao" }
        FlipButton { implicitHeight: 36; text: "Nome"; active: library.sortMode === "nome"; onClicked: library.sortMode = "nome" }
    }

    // ------------------------------------------------------------------ os projetos
    GridView {
        id: grid
        objectName: "projectGrid"
        anchors.left: root.wide ? sidebar.right : parent.left
        anchors.right: parent.right
        anchors.top: root.wide ? header.bottom : (sortRow.visible ? sortRow.bottom : tabs.bottom)
        anchors.bottom: parent.bottom
        anchors.margins: 12
        clip: true
        model: library
        readonly property int columns: Math.max(root.wide ? 2 : 2, Math.floor(width / (root.wide ? 250 : 170)))
        cellWidth: Math.floor(width / columns)
        cellHeight: cellWidth * 0.62 + 108
        boundsBehavior: Flickable.StopAtBounds
        delegate: ProjectCard {
            width: grid.cellWidth
            height: grid.cellHeight
            onOpenRequested: shell.openProject(path) // danificado: o editor tenta a cópia de segurança e avisa
            onMenuRequested: { root.menuPath = path; root.menuName = name; root.menuFavorite = favorite; root.dialog = "menu" }
        }
    }
    Column { // vazio
        objectName: "theaterEmpty"
        visible: library.count === 0
        anchors.centerIn: grid
        width: Math.min(grid.width - 24, 380)
        spacing: 12
        ArtItem { anchors.horizontalCenter: parent.horizontalCenter; width: 120; height: 120; source: "logo-simbolo.svg"; opacity: 0.85 }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: library.search !== "" ? "Nenhum projeto com \"" + library.search + "\"."
                : library.view === "favoritos" ? "Nenhum favorito ainda: toque na estrela de um projeto."
                : library.view === "pasta" ? "Esta pasta está vazia."
                : "Nenhum projeto ainda. Que tal começar o primeiro flipbook?"
            font.pixelSize: 16
            color: root.theme.ink
        }
        FlipButton {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: library.view !== "pasta" && library.search === ""
            primary: true
            icon: "sparkle"
            text: "Criar Novo"
            onClicked: root.newOpen = true
        }
        FlipButton {
            objectName: "removeFolderButton"
            anchors.horizontalCenter: parent.horizontalCenter
            visible: library.view === "pasta" && library.search === ""
            icon: "trash"
            danger: true
            text: "Remover a pasta"
            onClicked: library.removeFolder(library.folder)
        }
    }

    // ------------------------------------------------------------------ avisos (lixeira com desfazer, erros)
    PaperCard {
        objectName: "theaterMessage"
        visible: library.message !== "" || (library.lastError !== "" && root.dialog === "" && !root.newOpen)
        z: 5
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 18
        width: Math.min(parent.width - 24, messageRow.implicitWidth + 32)
        height: messageRow.implicitHeight + 22
        color: library.lastError !== "" ? root.theme.danger : root.theme.ink
        edgeColor: color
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
                text: "Desfazer"
                onClicked: library.undoRemove()
            }
        }
        Timer { running: parent.visible; interval: 6000; onTriggered: { library.clearMessage(); library.clearError() } }
    }

    // ------------------------------------------------------------------ menus e diálogos (grandes para o dedo)
    MouseArea {
        visible: root.dialog !== ""
        anchors.fill: parent
        z: 8
        onClicked: root.dialog = ""
        Rectangle { anchors.fill: parent; color: "#55201A10" }
    }
    Item {
        id: dialogBox
        objectName: "theaterDialog"
        visible: root.dialog !== ""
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
                width: parent.width
                text: root.dialog === "pasta" ? "Nova pasta"
                    : root.dialog === "excluir" ? "Excluir \"" + root.menuName + "\"?"
                    : root.dialog === "renomear" ? "Renomear"
                    : root.dialog === "mover" ? "Mover \"" + root.menuName + "\" para…"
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
                FlipButton { objectName: "menuOpen"; width: parent.width; implicitHeight: 48; icon: "folder"; text: "Abrir"; onClicked: { root.dialog = ""; shell.openProject(root.menuPath) } }
                FlipButton { objectName: "menuRename"; width: parent.width; implicitHeight: 48; icon: "rename"; text: "Renomear"; onClicked: { renameField.text = root.menuName; root.dialog = "renomear" } }
                FlipButton { objectName: "menuDuplicate"; width: parent.width; implicitHeight: 48; icon: "duplicate"; text: "Duplicar"; onClicked: { library.duplicateProject(root.menuPath); root.dialog = "" } }
                FlipButton {
                    objectName: "menuFavorite"
                    width: parent.width
                    implicitHeight: 48
                    icon: root.menuFavorite ? "star" : "starFilled"
                    text: root.menuFavorite ? "Tirar dos favoritos" : "Favoritar"
                    onClicked: { library.setFavorite(root.menuPath, !root.menuFavorite); root.dialog = "" }
                }
                FlipButton { objectName: "menuMove"; width: parent.width; implicitHeight: 48; icon: "folder"; text: "Mover para pasta"; onClicked: root.dialog = "mover" }
                FlipButton { objectName: "menuDelete"; width: parent.width; implicitHeight: 48; icon: "trash"; danger: true; text: "Excluir"; onClicked: root.dialog = "excluir" }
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
                placeholder: "Nome da pasta"
                onAccepted: if (library.createFolder(folderField.text)) root.dialog = ""
            }
            // --- mover
            Column {
                visible: root.dialog === "mover"
                width: parent.width
                spacing: 8
                FlipButton { objectName: "moveToRoot"; width: parent.width; implicitHeight: 46; icon: "theater"; text: "Sem pasta (Teatro)"; onClicked: { if (library.moveToFolder(root.menuPath, "")) root.dialog = "" } }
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
                    text: "Ainda não há pastas. Crie uma com o botão de pasta em \"Projetos\"."
                    font.pixelSize: 13
                    color: root.theme.inkSoft
                }
            }
            // --- confirmar exclusão
            Text {
                visible: root.dialog === "excluir"
                width: parent.width
                wrapMode: Text.Wrap
                text: "O projeto sai do Teatro e vai para a lixeira (.teatro/lixeira, na pasta de projetos). Logo depois dá para desfazer."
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
                FlipButton { objectName: "dialogCancel"; implicitHeight: 46; text: "Cancelar"; onClicked: { library.clearError(); root.dialog = "" } }
                FlipButton {
                    objectName: "dialogConfirm"
                    visible: root.dialog !== "mover"
                    implicitHeight: 46
                    primary: root.dialog !== "excluir"
                    danger: root.dialog === "excluir"
                    text: root.dialog === "excluir" ? "Excluir" : root.dialog === "pasta" ? "Criar pasta" : "Renomear"
                    onClicked: {
                        if (root.dialog === "excluir") { library.removeProject(root.menuPath); root.dialog = "" }
                        else if (root.dialog === "pasta") { if (library.createFolder(folderField.text)) root.dialog = "" }
                        else if (library.renameProject(root.menuPath, renameField.text)) root.dialog = ""
                    }
                }
            }
        }
    }

    NewProjectSheet {
        anchors.fill: parent
        z: 12
        visible: root.newOpen
        onCloseRequested: root.newOpen = false
    }
}
