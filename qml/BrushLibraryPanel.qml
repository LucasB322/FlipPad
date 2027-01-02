import QtQuick
import QtQuick.Layouts
import FlipPad 1.0

// Biblioteca de pincéis do FlipPad (Mega Update, Parte 2): busca, categorias, Favoritos e coleções do usuário; cada
// pincel com a prévia do traço (animada nos de linha viva), nome e descrição. O pincel atual: duplicar, renomear,
// restaurar o padrão, apagar, exportar, coleções, ponta (de fábrica ou PNG), liga/desliga, curva de pressão, ajustes em
// grupos e a linha viva com prévia. Dados e regras no BrushController/BrushLibrary (C++); aqui é só apresentação.
// Ateliê de papel 3D (dez/2026): cada categoria é uma ABA de papel com cor e ícone próprios (a identidade aparece também
// na lombada de cada cartão); cada pincel é um CARTÃO de papelão que afunda ao toque e se ergue quando escolhido.
// Escolher avisa (`picked`): o editor dobra a biblioteca e volta ao desenho, a não ser que ela esteja fixada na aba.
Rectangle {
    id: root
    property string category: "Favoritos"
    // Parte 3: os ajustes avançados ficam em grupos que abrem um de cada vez (o primeiro começa aberto); "-" = todos fechados
    property string openGroup: ""
    readonly property string shownGroup: openGroup !== "" ? openGroup
                                         : (brushes.paramControls.length > 0 ? brushes.paramControls[0].group : "")
    property int frame: 0 // quadro da prévia (linha viva)
    signal closeRequested()
    signal tipImportRequested()
    signal picked(string id) // um pincel foi escolhido no cartão
    readonly property Theme theme: Theme {}
    readonly property bool animated: !gestures.reduceMotion
    PaperPanel { seedKey: "BrushLibraryPanel" }
    // a identidade de cada categoria: [cor da aba, ícone] (coleções do usuário: pasta)
    readonly property var identity: ({
        "Favoritos": ["#FFD86B", "starFilled"], "Principais": ["#FFB98A", "brushes"], "Esboço": ["#E2DACB", "pencil"],
        "Tinta": ["#A9C8F5", "wave"], "Pintura": ["#F5A9B8", "palette"], "Mistura": ["#C5B3F0", "smudge"],
        "Texturas": ["#B9E0A5", "grid"], "Formas": ["#9EDFD7", "ellipse"], "Natureza": ["#CDEB9F", "sparkle"],
        "Cenários": ["#BFD9F2", "image"], "Elementos": ["#F2D0A9", "star"], "Linha viva": ["#F7B7D2", "loop"]
    })
    readonly property var presets: (brushes.revision, brushes.presetId, brushes.activeTool, brushes.search, brushes.presetsIn(root.category))
    readonly property bool inCollection: brushes.collections.indexOf(root.category) >= 0

    radius: theme.radius
    color: "transparent" // o papel é o PaperPanel (ateliê)
    border.width: 0
    border.color: theme.panelEdge

    Timer { // as prévias de linha viva andam a 12 quadros por segundo enquanto o painel está aberto
        running: root.visible
        interval: 83
        repeat: true
        onTriggered: root.frame = (root.frame + 1) % 240
    }

    Flickable {
        anchors.fill: parent
        anchors.margins: 12
        clip: true
        layer.enabled: true // recorta também os ícones vetoriais (o renderizador por software não recorta Shapes)
        contentHeight: content.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        ColumnLayout {
            id: content
            width: parent.width
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                FlipIcon { name: "brushes"; size: 22; color: root.theme.ink }
                Text { Layout.fillWidth: true; text: "Pincéis"; font.pixelSize: 17; font.bold: true; color: root.theme.ink }
                FlipButton { implicitWidth: 36; implicitHeight: 36; iconSize: 18; icon: "close"; onClicked: root.closeRequested() }
            }
            Rectangle { // busca (vale para a biblioteca inteira)
                Layout.fillWidth: true
                implicitHeight: 38
                radius: 10
                color: "white"
                border.width: 1
                border.color: brushes.search !== "" ? root.theme.blue : root.theme.panelEdge
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 4
                    FlipIcon { name: "search"; size: 18; color: root.theme.inkSoft }
                    TextInput {
                        id: searchInput
                        objectName: "brushSearch"
                        Layout.fillWidth: true
                        verticalAlignment: TextInput.AlignVCenter
                        font.pixelSize: 13
                        color: root.theme.ink
                        clip: true
                        maximumLength: 40
                        onTextChanged: brushes.search = text
                        Text { visible: searchInput.text === ""; text: "Buscar pincel (nome ou uso)"; font: searchInput.font; color: root.theme.inkSoft }
                    }
                    FlipButton { visible: searchInput.text !== ""; implicitWidth: 30; implicitHeight: 30; iconSize: 14; icon: "close"; onClicked: searchInput.text = "" }
                }
            }
            Flow { // categorias
                Layout.fillWidth: true
                visible: brushes.search === ""
                spacing: 6
                Repeater {
                    model: brushes.categories.concat(brushes.collections)
                    Item { // a aba de papel da categoria: a escolhida fica erguida, na frente das outras
                        objectName: "category_" + modelData
                        readonly property bool isCollection: brushes.collections.indexOf(modelData) >= 0
                        readonly property bool current: root.category === modelData
                        readonly property var look: root.identity[modelData] || [isCollection ? "#FFE3B8" : "#EFE6D2", isCollection ? "folder" : "brushes"]
                        width: label.implicitWidth + 46
                        height: 36
                        PaperCard {
                            width: parent.width
                            height: parent.height
                            y: parent.current ? -3 : 0
                            Behavior on y { enabled: root.animated; NumberAnimation { duration: 160; easing.type: Easing.OutBack; easing.overshoot: 2.4 } }
                            radius: 10
                            color: parent.current ? parent.look[0] : Qt.tint(parent.look[0], "#99FFFFFF")
                            edgeColor: parent.current ? "#231F20" : root.theme.panelEdge
                            edgeWidth: parent.current ? 1.8 : 1.2
                            wobble: 0.7
                            thickness: 3
                            press: tabTap.pressed ? 1 : (parent.current ? 0 : 0.45)
                            shadow: parent.current ? 2.2 : 0.8
                            highlight: parent.current
                            seedKey: "aba" + modelData
                            Row {
                                x: 10
                                y: (parent.height - 3 - parent.shadow - height) / 2 + parent.press * 3
                                spacing: 5
                                FlipIcon { anchors.verticalCenter: parent.verticalCenter; name: look[1]; size: 15; color: root.theme.ink }
                                Text {
                                    id: label
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: modelData
                                    font.pixelSize: 13
                                    font.bold: true
                                    color: root.theme.ink
                                }
                            }
                        }
                        TapHandler { id: tabTap; onTapped: root.category = modelData }
                    }
                }
            }
            Text {
                visible: root.presets.length === 0
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: brushes.search !== "" ? "Nenhum pincel com \"" + brushes.search + "\"."
                      : root.category === "Favoritos" ? "Toque na estrela de um pincel para favoritá-lo."
                      : root.inCollection ? "Coleção vazia: escolha um pincel e marque esta coleção embaixo." : "Nenhum pincel aqui ainda."
                font.pixelSize: 13
                color: root.theme.inkSoft
            }
            GridLayout { // predefinições, com a prévia do traço
                Layout.fillWidth: true
                columns: Math.max(1, Math.floor(width / 160))
                columnSpacing: 6
                rowSpacing: 6
                Repeater {
                    model: root.presets
                    Item { // o cartão do pincel: papelão com a lombada da categoria; afunda ao toque, se ergue escolhido
                        id: card
                        objectName: "preset_" + modelData.id
                        readonly property bool chosen: modelData.selected
                        readonly property var look: root.identity[modelData.category] || ["#EFE6D2", "brushes"]
                        readonly property real sink: face.press * 4
                        Layout.fillWidth: true
                        Layout.preferredHeight: 90
                        opacity: modelData.usable ? 1 : 0.65
                        z: chosen ? 1 : 0
                        transform: Translate { y: card.chosen ? -3 : 0; Behavior on y { enabled: root.animated; NumberAnimation { duration: 180; easing.type: Easing.OutBack; easing.overshoot: 2.2 } } }
                        onChosenChanged: if (card.chosen && root.animated) stamp.restart()
                        SequentialAnimation { // escolhido: o cartão salta e assenta, como um carimbo
                            id: stamp
                            NumberAnimation { target: card; property: "scale"; to: 1.05; duration: 90; easing.type: Easing.OutQuad }
                            NumberAnimation { target: card; property: "scale"; to: 1; duration: 200; easing.type: Easing.OutBack; easing.overshoot: 2.6 }
                        }
                        PaperCard {
                            id: face
                            anchors.fill: parent
                            radius: 12
                            color: card.chosen ? root.theme.blueSoft : "white"
                            edgeColor: card.chosen ? root.theme.blue : root.theme.panelEdge
                            edgeWidth: card.chosen ? 2.2 : 1.2
                            wobble: 0.6
                            thickness: 4
                            press: hit.pressed ? 1 : 0
                            Behavior on press { enabled: root.animated; NumberAnimation { duration: hit.pressed ? 50 : 150; easing.type: Easing.OutQuad } }
                            shadow: card.chosen ? 2.6 : 1
                            highlight: true
                            seedKey: "pincel" + modelData.id
                        }
                        TapHandler {
                            id: hit
                            onTapped: { Qt.callLater(brushes.selectPreset, modelData.id); root.picked(modelData.id) } // depois do toque: a lista é refeita
                        }
                        Rectangle { // a lombada: a cor da categoria
                            x: 5
                            y: 7 + card.sink
                            width: 5
                            height: parent.height - 22
                            radius: 2.5
                            color: card.look[0]
                            border.width: 1
                            border.color: Qt.darker(card.look[0], 1.35)
                        }
                        Image {
                            objectName: "presetPreview"
                            anchors.top: parent.top
                            anchors.topMargin: 4 + card.sink
                            anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.right: star.left
                            height: 40
                            asynchronous: true
                            cache: false
                            fillMode: Image.PreserveAspectFit
                            sourceSize: Qt.size(180, 54)
                            source: "image://brushpreview/" + encodeURIComponent(modelData.id) + "?f=" + (modelData.animated ? root.frame : 0) + "&r=" + brushes.revision
                        }
                        Column {
                            anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.right: parent.right
                            anchors.rightMargin: 6
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 11 - card.sink
                            Text { width: parent.width; text: modelData.name; elide: Text.ElideRight; font.pixelSize: 12; font.bold: true; color: root.theme.ink }
                            Text {
                                width: parent.width
                                text: brushes.search !== "" || root.category === "Favoritos" || root.inCollection ? modelData.category + (modelData.custom ? " · meu" : "")
                                      : modelData.description
                                elide: Text.ElideRight
                                font.pixelSize: 10
                                color: root.theme.inkSoft
                            }
                        }
                        FlipIcon {
                            id: star
                            objectName: "star"
                            anchors.right: parent.right
                            anchors.rightMargin: 6
                            anchors.top: parent.top
                            anchors.topMargin: 6 + card.sink
                            name: modelData.favorite ? "starFilled" : "star"
                            size: 20
                            color: modelData.favorite ? root.theme.orange : root.theme.inkSoft
                            TapHandler { onTapped: Qt.callLater(brushes.toggleFavorite, modelData.id) }
                        }
                    }
                }
            }

            // ---------------------------------------------------------------------------------- o pincel atual
            Rectangle { Layout.fillWidth: true; height: 2; color: root.theme.panelEdge }
            Text { Layout.fillWidth: true; text: brushes.presetName; elide: Text.ElideRight; font.pixelSize: 15; font.bold: true; color: root.theme.ink }
            Text {
                objectName: "presetDescription"
                visible: brushes.presetDescription !== ""
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: brushes.presetDescription
                font.pixelSize: 11
                color: root.theme.inkSoft
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                FlipButton { objectName: "duplicatePresetButton"; icon: "duplicate"; text: "Duplicar"; onClicked: brushes.duplicatePreset(brushes.presetId) }
                FlipButton { objectName: "resetPresetButton"; visible: brushes.presetCanReset; icon: "restore"; text: "Restaurar este"; onClicked: brushes.resetPreset(brushes.presetId) }
                FlipButton { objectName: "deletePresetButton"; visible: brushes.presetIsCustom; text: "Apagar"; danger: true; onClicked: brushes.deletePreset(brushes.presetId) }
                FlipButton { objectName: "exportPresetButton"; icon: "export"; text: "Exportar"; onClicked: brushes.exportCurrent() }
            }
            RowLayout { // renomear (só os pincéis do usuário)
                visible: brushes.presetIsCustom
                Layout.fillWidth: true
                spacing: 6
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 36
                    radius: 10
                    color: "white"
                    border.width: 1
                    border.color: root.theme.panelEdge
                    TextInput {
                        id: renameInput
                        objectName: "renamePresetInput"
                        anchors.fill: parent
                        anchors.margins: 9
                        verticalAlignment: TextInput.AlignVCenter
                        font.pixelSize: 13
                        color: root.theme.ink
                        maximumLength: 60
                        clip: true
                        Text { visible: renameInput.text === "" && !renameInput.activeFocus; text: "Novo nome"; font: renameInput.font; color: root.theme.inkSoft }
                    }
                }
                FlipButton { objectName: "renamePresetButton"; icon: "rename"; text: "Renomear"; enabled: renameInput.text !== ""; onClicked: { brushes.renamePreset(brushes.presetId, renameInput.text); renameInput.text = "" } }
            }

            // coleções do pincel atual
            Text { text: "Coleções"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: brushes.collections
                    FlipButton {
                        objectName: "collectionToggle_" + modelData
                        implicitHeight: 34
                        icon: "folder"
                        text: modelData
                        active: brushes.presetCollections.indexOf(modelData) >= 0
                        onClicked: brushes.toggleInCollection(modelData)
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 36
                    radius: 10
                    color: "white"
                    border.width: 1
                    border.color: root.theme.panelEdge
                    TextInput {
                        id: collectionName
                        objectName: "newCollectionName"
                        anchors.fill: parent
                        anchors.margins: 9
                        verticalAlignment: TextInput.AlignVCenter
                        font.pixelSize: 13
                        color: root.theme.ink
                        maximumLength: 40
                        clip: true
                        Text { visible: collectionName.text === "" && !collectionName.activeFocus; text: "Nova coleção"; font: collectionName.font; color: root.theme.inkSoft }
                    }
                }
                FlipButton { objectName: "createCollectionButton"; icon: "folderPlus"; text: "Criar"; onClicked: { brushes.createCollection(collectionName.text); collectionName.text = "" } }
            }
            FlipButton {
                objectName: "deleteCollectionButton"
                visible: root.inCollection
                text: "Apagar a coleção \"" + root.category + "\""
                danger: true
                onClicked: { brushes.deleteCollection(root.category); root.category = "Favoritos" }
            }

            // ponta do pincel (forma geométrica ou imagem)
            Text { visible: brushes.activeTool !== "smudge"; text: "Ponta"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
            Flow {
                visible: brushes.activeTool !== "smudge"
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: brushes.tipChoices
                    Rectangle {
                        objectName: "tip_" + modelData.id
                        width: 40
                        height: 40
                        radius: 8
                        color: brushes.tip === modelData.id ? root.theme.blueSoft : "white"
                        border.width: brushes.tip === modelData.id ? 2 : 1
                        border.color: brushes.tip === modelData.id ? root.theme.blue : root.theme.panelEdge
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.name
                        Image {
                            visible: modelData.id !== ""
                            anchors.fill: parent
                            anchors.margins: 4
                            asynchronous: true
                            sourceSize: Qt.size(32, 32)
                            source: modelData.id !== "" ? "image://brushpreview/" + encodeURIComponent("tip:" + modelData.id) : ""
                        }
                        Text { visible: modelData.id === ""; anchors.centerIn: parent; text: "○"; font.pixelSize: 20; color: root.theme.ink }
                        TapHandler { onTapped: brushes.setTip(modelData.id) }
                    }
                }
            }
            FlipButton {
                objectName: "importTipButton"
                visible: brushes.activeTool !== "smudge"
                icon: "import"
                text: "Importar PNG como ponta"
                onClicked: root.tipImportRequested()
            }

            // liga/desliga e curva de pressão
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: brushes.toggles
                    FlipButton {
                        objectName: "toggle_" + modelData.key
                        implicitHeight: 34
                        text: modelData.label
                        active: modelData.on
                        onClicked: brushes.setToggle(modelData.key, !modelData.on)
                    }
                }
            }
            Text { text: "Curva de pressão"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: brushes.pressureCurves
                    FlipButton {
                        objectName: "curve_" + modelData.id
                        implicitHeight: 34
                        text: modelData.label
                        active: brushes.pressureCurve === modelData.id
                        onClicked: brushes.setPressureCurve(modelData.id)
                    }
                }
            }

            // ajustes em grupos (um aberto por vez: a tela não mostra todos os parâmetros avançados ao mesmo tempo)
            Repeater {
                model: brushes.paramControls
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Rectangle {
                        objectName: "paramGroup_" + modelData.group
                        visible: index === 0 || brushes.paramControls[index - 1].group !== modelData.group
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        implicitHeight: 34
                        radius: 9
                        color: root.shownGroup === modelData.group ? root.theme.blueSoft : root.theme.paper
                        border.width: 1
                        border.color: root.shownGroup === modelData.group ? root.theme.blue : root.theme.panelEdge
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.group
                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.group
                            font.pixelSize: root.theme.textTool
                            font.bold: true
                            color: root.theme.ink
                        }
                        FlipIcon {
                            anchors.right: parent.right
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            name: root.shownGroup === modelData.group ? "chevronUp" : "chevronDown"
                            size: 16
                            color: root.theme.ink
                        }
                        TapHandler { onTapped: root.openGroup = root.shownGroup === modelData.group ? "-" : modelData.group }
                    }
                    ValueSlider { visible: root.shownGroup === modelData.group; Layout.fillWidth: true; control: modelData }
                }
            }

            // linha viva (Animated Brushes)
            Text { visible: brushes.activeTool !== "smudge"; Layout.topMargin: 6; text: "Linha viva"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
            Flow {
                visible: brushes.activeTool !== "smudge"
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: brushes.animationModes
                    FlipButton {
                        objectName: "lineMode_" + modelData.id
                        implicitHeight: 34
                        text: modelData.label
                        active: brushes.animationMode === modelData.id
                        onClicked: brushes.setAnimationMode(modelData.id)
                    }
                }
            }
            Rectangle {
                objectName: "linePreview"
                visible: brushes.animationMode !== "static" && brushes.activeTool !== "smudge"
                Layout.fillWidth: true
                implicitHeight: 70
                radius: 10
                color: "white"
                border.width: 1
                border.color: root.theme.panelEdge
                Image {
                    anchors.fill: parent
                    anchors.margins: 4
                    cache: false
                    fillMode: Image.PreserveAspectFit
                    sourceSize: Qt.size(300, 62)
                    source: "image://brushpreview/" + encodeURIComponent(brushes.presetId) + "?f=" + root.frame + "&r=" + brushes.revision
                }
                Text { anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 4; text: "prévia · quadro " + root.frame; font.pixelSize: 9; color: root.theme.inkSoft }
            }
            FlipButton {
                visible: brushes.animationMode !== "static" && brushes.activeTool !== "smudge"
                objectName: "reseedLineButton"
                icon: "replay"
                text: "Outra variação"
                onClicked: brushes.reseedAnimation()
            }
            // a linha viva também vale para o que já está desenhado: a seleção (ou o desenho inteiro) nos quadros escolhidos
            Text {
                visible: brushes.activeTool === "paint"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: root.theme.inkSoft
                text: selection.hasSelection ? "Nos traços dentro da seleção (quadros selecionados, se marcado na seleção)."
                                             : "No desenho inteiro deste quadro (ou dos quadros selecionados, se marcado na seleção)."
            }
            Flow {
                visible: brushes.activeTool === "paint"
                Layout.fillWidth: true
                spacing: 6
                FlipButton {
                    objectName: "applyLineButton"
                    implicitHeight: 36
                    icon: "wave"
                    text: brushes.animationMode === "static" ? "Parar linha viva no desenho" : "Aplicar ao desenho"
                    onClicked: selection.applyBrushLineAnimation(brushes)
                }
                FlipButton {
                    objectName: "convertLineButton"
                    implicitHeight: 36
                    text: "Converter em desenhos editáveis"
                    onClicked: selection.convertLineAnimation()
                }
            }
            Text {
                objectName: "lineStatus"
                visible: brushes.activeTool === "paint" && selection.status !== ""
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: root.theme.ink
                text: selection.status
            }
            Repeater {
                model: brushes.animationControls
                ValueSlider { Layout.fillWidth: true; control: modelData }
            }
            RowLayout {
                visible: brushes.activeTool === "erase"
                Layout.fillWidth: true
                Text { Layout.fillWidth: true; text: "Borracha usa o formato do pincel de pintura"; wrapMode: Text.Wrap; font.pixelSize: 12; color: root.theme.ink }
                FlipButton { objectName: "eraserLinkButton"; text: brushes.eraserLinked ? "Sim" : "Não"; active: brushes.eraserLinked; onClicked: brushes.eraserLinked = !brushes.eraserLinked }
            }

            // ---------------------------------------------------------------------------------- criar, trocar, padrões
            Rectangle { Layout.fillWidth: true; height: 2; color: root.theme.panelEdge }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 40
                    radius: 10
                    color: "white"
                    border.width: 1
                    border.color: root.theme.panelEdge
                    TextInput {
                        id: newName
                        objectName: "newPresetName"
                        anchors.fill: parent
                        anchors.margins: 10
                        verticalAlignment: TextInput.AlignVCenter
                        font.pixelSize: 13
                        color: root.theme.ink
                        maximumLength: 40
                        clip: true
                        Text { visible: newName.text === "" && !newName.activeFocus; text: "Nome do novo pincel"; font: newName.font; color: root.theme.inkSoft }
                    }
                }
                FlipButton { objectName: "savePresetButton"; text: "Criar"; primary: true; onClicked: { brushes.saveAsNewPreset(newName.text); newName.text = "" } }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                FlipButton { objectName: "exportFavoritesButton"; icon: "export"; text: "Exportar favoritos"; onClicked: brushes.exportFavorites() }
                FlipButton { objectName: "restoreBrushesButton"; icon: "restore"; text: "Todos os padrões"; onClicked: brushes.restoreDefaults() }
            }

            // importar: arquivos .flipbrush na pasta de troca
            Text { text: "Importar (.flipbrush em " + brushes.exchangeFolder + ")"; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere; font.pixelSize: 11; color: root.theme.inkSoft }
            Repeater {
                model: (brushes.revision, brushes.status, brushes.importableFiles())
                RowLayout {
                    Layout.fillWidth: true
                    Text { Layout.fillWidth: true; text: modelData.split("/").pop(); elide: Text.ElideMiddle; font.pixelSize: 13; color: root.theme.ink }
                    FlipButton { icon: "import"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; onClicked: Qt.callLater(brushes.importFile, modelData) }
                }
            }
            Text {
                objectName: "brushStatus"
                visible: brushes.status !== ""
                Layout.fillWidth: true
                text: brushes.status
                wrapMode: Text.Wrap
                font.pixelSize: 12
                color: root.theme.blueDark
            }
        }
    }
}
