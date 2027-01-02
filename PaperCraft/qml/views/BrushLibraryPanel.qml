import QtQuick
import QtQuick.Layouts
import FlipPad 1.0
import PaperCraft 1.0

// Biblioteca de pincéis do FlipPad (Mega Update, Parte 2): busca, categorias, Favoritos e coleções do usuário; cada
// pincel com a prévia do traço (animada nos de linha viva), nome e descrição. O pincel atual: duplicar, renomear,
// restaurar o padrão, apagar, exportar, coleções, ponta (de fábrica ou PNG), liga/desliga, curva de pressão, ajustes em
// grupos e a linha viva com prévia. Dados e regras no BrushController/BrushLibrary (C++); aqui é só apresentação.
// Ateliê de papel 3D (dez/2026): cada categoria é uma ABA de papel com cor e ícone próprios (a identidade aparece também
// na lombada de cada cartão); cada pincel é um CARTÃO de papelão que afunda ao toque e se ergue quando escolhido.
// Escolher avisa (`picked`): o editor dobra a biblioteca e volta ao desenho, a não ser que ela esteja fixada na aba.
//
// PAPERCRAFT (dez/2026): a coleção Papercraft tem famílias (papel, papelão, cartolina, papel amassado), cada uma com o seu
// título; o cartão mostra uma amostra recortada do material e o traço; e o pincel atual ganha a prévia grande e só os
// ajustes que fazem sentido para o material dele. De resto, é a biblioteca de sempre (qml/BrushLibraryPanel.qml).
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
    readonly property color sheet: "#F3EAD6" // tema Noite: as prévias são tinta escura e continuam sobre um papel claro
    readonly property bool animated: !gestures.reduceMotion
    PaperPanel { seedKey: "BrushLibraryPanel" }
    // a identidade de cada categoria: [cor da aba, ícone] (coleções do usuário: pasta)
    readonly property var identity: ({
        "Favoritos": ["#FFD86B", "starFilled"], "Principais": ["#FFB98A", "brushes"], "Esboço": ["#E2DACB", "pencil"],
        "Tinta": ["#A9C8F5", "wave"], "Pintura": ["#F5A9B8", "palette"], "Mistura": ["#C5B3F0", "smudge"],
        "Texturas": ["#B9E0A5", "grid"], "Formas": ["#9EDFD7", "ellipse"], "Natureza": ["#CDEB9F", "sparkle"],
        "Cenários": ["#BFD9F2", "image"], "Elementos": ["#F2D0A9", "star"], "Linha viva": ["#F7B7D2", "loop"],
        "Papercraft": ["#DDB787", "layers"]
    })
    readonly property var presets: (brushes.revision, brushes.presetId, brushes.activeTool, brushes.search, brushes.presetsIn(root.category))
    readonly property bool inCollection: brushes.collections.indexOf(root.category) >= 0
    // [{ title, presets }]: na categoria Papercraft, uma seção por família de material; nas outras, uma só, sem título
    readonly property var sections: {
        const out = []
        const grouped = root.category === "Papercraft" && brushes.search === ""
        for (const p of root.presets) {
            const title = grouped ? p.family : ""
            if (out.length === 0 || out[out.length - 1].title !== title)
                out.push({ title: title, presets: [] })
            out[out.length - 1].presets.push(p)
        }
        return out
    }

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
        contentHeight: content.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        ColumnLayout {
            id: content
            width: parent.width
            spacing: Math.round(10 * Access.gap)

            RowLayout {
                Layout.fillWidth: true
                FlipIcon { name: "brushes"; size: 22; color: root.theme.ink }
                Text { Layout.fillWidth: true; text: qsTr("Pincéis"); font.pixelSize: Math.round(17 * Access.textScale); font.bold: true; color: root.theme.ink }
                HelpButton { topic: "brushes" }
                FlipButton { implicitWidth: Math.round(36 * Access.targetScale); implicitHeight: Math.round(36 * Access.targetScale); iconSize: 18; icon: "close"; label: qsTr("Fechar os pincéis"); onClicked: root.closeRequested() }
            }
            Rectangle { // busca (vale para a biblioteca inteira)
                Layout.fillWidth: true
                implicitHeight: Math.round(38 * Access.targetScale)
                radius: 10
                color: root.theme.night ? root.theme.creamDark : "white"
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
                        Accessible.role: Accessible.EditableText
                        Accessible.name: qsTr("Buscar pincel (nome ou uso)")
                        Layout.fillWidth: true
                        verticalAlignment: TextInput.AlignVCenter
                        font.pixelSize: Math.round(13 * Access.textScale)
                        color: root.theme.ink
                        clip: true
                        maximumLength: 40
                        onTextChanged: brushes.search = text
                        Text { Accessible.ignored: true; visible: searchInput.text === ""; text: qsTr("Buscar pincel (nome ou uso)"); font: searchInput.font; color: root.theme.inkSoft }
                    }
                    FlipButton { visible: searchInput.text !== ""; implicitWidth: Math.round(30 * Access.targetScale); implicitHeight: Math.round(30 * Access.targetScale); iconSize: 14; icon: "close"; onClicked: searchInput.text = "" }
                }
            }
            Flow { // categorias
                Layout.fillWidth: true
                visible: brushes.search === ""
                spacing: Math.round(6 * Access.gap)
                Repeater {
                    model: brushes.categories.concat(brushes.collections)
                    Item { // a aba de papel da categoria: a escolhida fica erguida, na frente das outras
                        objectName: "category_" + modelData
                        readonly property bool isCollection: brushes.collections.indexOf(modelData) >= 0
                        readonly property bool current: root.category === modelData
                        readonly property var look: root.identity[modelData] || [isCollection ? "#FFE3B8" : "#EFE6D2", isCollection ? "folder" : "brushes"]
                        width: label.implicitWidth + 46
                        height: Math.round(36 * Math.max(Access.targetScale, 0.5 + 0.5 * Access.textScale))
                        Accessible.role: Accessible.PageTab
                        Accessible.name: label.text
                        Accessible.checkable: true
                        Accessible.checked: current
                        Accessible.selectable: true
                        Accessible.selected: current
                        Accessible.focusable: true
                        Accessible.onPressAction: open()
                        function open() { Sounds.play("rascunho"); root.category = modelData }
                        CraftCard {
                            width: parent.width
                            height: parent.height
                            y: parent.current ? -3 : 0
                            Behavior on y { enabled: root.animated; NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                            radius: 10
                            color: root.theme.contrast ? (parent.current ? root.theme.blueSoft : root.theme.paper) : (parent.current ? parent.look[0] : Qt.tint(parent.look[0], "#99FFFFFF"))
                            edgeColor: parent.current ? root.theme.cutInk : root.theme.panelEdge
                            edgeWidth: parent.current ? (Access.strongOutlines ? 3 : 1.8) : 1.2
                            wobble: 0.7
                            thickness: 3
                            press: tabTap.pressed ? 1 : (parent.current ? 0 : 0.45)
                            shadow: parent.current ? 2.2 : 0.8
                            highlight: parent.current
                            seedKey: "aba" + modelData
                            Row {
                                x: 10
                                y: (parent.height - 3 - parent.shadow - height) / 2 + parent.press * 3
                                spacing: Math.round(5 * Access.gap)
                                FlipIcon { anchors.verticalCenter: parent.verticalCenter; name: look[1]; size: 15; color: root.theme.ink }
                                Text {
                                    id: label
                                    Accessible.ignored: true
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: (Atelier.language, brushes.categoryLabel(modelData))
                                    font.pixelSize: Math.round(13 * Access.textScale)
                                    font.bold: true
                                    color: root.theme.ink
                                }
                            }
                        }
                        TapHandler { id: tabTap; margin: Access.touchMargin / 2; onTapped: parent.open() }
                    }
                }
            }
            Text {
                visible: root.presets.length === 0
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: brushes.search !== "" ? qsTr("Nenhum pincel com \"%1\".").arg(brushes.search)
                      : root.category === "Favoritos" ? qsTr("Toque na estrela de um pincel para favoritá-lo.")
                      : root.inCollection ? qsTr("Coleção vazia: escolha um pincel e marque esta coleção embaixo.") : qsTr("Nenhum pincel aqui ainda.")
                font.pixelSize: Math.round(13 * Access.textScale)
                color: root.theme.inkSoft
            }
            // (as prateleiras são refeitas a cada escolha: posicionadores simples, que não guardam o que já saiu, e não os
            // layouts, que no Qt 6.4 podiam medir um cartão já apagado)
            Column {
                objectName: "brushShelves"
                Layout.fillWidth: true
                spacing: Math.round(6 * Access.gap)
                Repeater {
                    model: root.sections
                    Column {
                        id: section
                        required property var modelData
                        readonly property int columns: Math.max(1, Math.floor(width / 160))
                        readonly property real cardWidth: Math.floor((width - 6 * (columns - 1)) / columns)
                        width: parent ? parent.width : 0
                        spacing: Math.round(6 * Access.gap)
                        Text {
                            objectName: "brushFamily_" + section.modelData.title
                            visible: section.modelData.title !== ""
                            topPadding: 4
                            text: section.modelData.title
                            font.pixelSize: Math.round(13 * Access.textScale)
                            font.bold: true
                            color: root.theme.ink
                        }
                        Grid { // os cartões, com a prévia do traço
                            columns: section.columns
                            columnSpacing: 6
                            rowSpacing: 6
                            Repeater {
                                model: section.modelData.presets
                                Item { // o cartão do pincel: papelão com a lombada da categoria; afunda ao toque, se ergue escolhido
                                    id: card
                                    objectName: "preset_" + modelData.id
                                    readonly property bool chosen: modelData.selected
                                    readonly property bool keyboardStart: chosen
                                    readonly property var look: root.identity[modelData.category] || ["#EFE6D2", "brushes"]
                                    readonly property real sink: face.press * 4
                                    width: section.cardWidth
                                    height: Math.round(90 + (Access.textScale - 1) * 34)
                                    Accessible.role: Accessible.RadioButton
                                    Accessible.name: modelData.name + (modelData.favorite ? ", " + qsTr("favorito") : "")
                                    Accessible.description: modelData.description
                                    Accessible.checkable: true
                                    Accessible.checked: card.chosen
                                    Accessible.focusable: true
                                    Accessible.onPressAction: card.pick()
                                    function pick() { Sounds.play("rascunho"); Qt.callLater(brushes.selectPreset, modelData.id); root.picked(modelData.id) } // depois do toque: a lista é refeita
                                    opacity: modelData.usable ? 1 : 0.65
                                    z: chosen ? 1 : 0
                                    transform: Translate { y: card.chosen ? -3 : 0; Behavior on y { enabled: root.animated; NumberAnimation { duration: 180; easing.type: Easing.OutCubic } } }
                                    onChosenChanged: if (card.chosen && root.animated) stamp.restart()
                                    SequentialAnimation { // escolhido: o cartão salta e assenta, como um carimbo
                                        id: stamp
                                        NumberAnimation { target: card; property: "scale"; to: 1.05; duration: 90; easing.type: Easing.OutQuad }
                                        NumberAnimation { target: card; property: "scale"; to: 1; duration: 200; easing.type: Easing.OutCubic }
                                    }
                                    CraftCard {
                                        id: face
                                        anchors.fill: parent
                                        radius: 12
                                        color: card.chosen ? root.theme.blueSoft : (root.theme.night ? root.theme.paper : "white")
                                        edgeColor: card.chosen ? root.theme.blue : root.theme.panelEdge
                                        edgeWidth: card.chosen ? (Access.strongOutlines ? 4 : 2.2) : 1.2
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
                                        onTapped: card.pick()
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
                                    Rectangle { visible: root.theme.night; anchors.fill: sample; radius: 6; color: root.sheet }
                                    Image {
                                        id: sample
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
                                        Text { Accessible.ignored: true; width: parent.width; text: modelData.name; elide: Text.ElideRight; font.pixelSize: Math.round(12 * Access.textScale); font.bold: true; color: root.theme.ink }
                                        Text {
                                            Accessible.ignored: true
                                            width: parent.width
                                            text: brushes.search !== "" || root.category === "Favoritos" || root.inCollection
                                                  ? (Atelier.language, brushes.categoryLabel(modelData.category)) + (modelData.custom ? " · " + qsTr("meu") : "")
                                                  : modelData.description
                                            elide: Text.ElideRight
                                            font.pixelSize: Math.round(10 * Access.textScale)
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
                                        Accessible.role: Accessible.CheckBox
                                        Accessible.name: qsTr("%1 nos Favoritos").arg(modelData.name)
                                        Accessible.checkable: true
                                        Accessible.checked: modelData.favorite
                                        Accessible.focusable: true
                                        Accessible.onPressAction: Qt.callLater(brushes.toggleFavorite, modelData.id)
                                        size: 20 * Access.targetScale
                                        color: modelData.favorite ? root.theme.orange : root.theme.inkSoft
                                        TapHandler { margin: 4 + Access.touchMargin; onTapped: Qt.callLater(brushes.toggleFavorite, modelData.id) }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // ---------------------------------------------------------------------------------- o pincel atual
            Rectangle { Layout.fillWidth: true; height: 2; color: root.theme.panelEdge }
            Text { Layout.fillWidth: true; text: brushes.presetName; elide: Text.ElideRight; font.pixelSize: Math.round(15 * Access.textScale); font.bold: true; color: root.theme.ink }
            Text {
                objectName: "presetDescription"
                visible: brushes.presetDescription !== ""
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: brushes.presetDescription
                font.pixelSize: Math.round(11 * Access.textScale)
                color: root.theme.inkSoft
            }
            Rectangle { // peça de papel: a amostra e o traço, grandes o bastante para ver a borda e os vincos
                objectName: "materialPreview"
                visible: brushes.presetMaterial !== ""
                Layout.fillWidth: true
                implicitHeight: Math.min(96, width * 0.30)
                radius: 8
                color: root.theme.night ? root.sheet : "transparent"
                Image {
                    anchors.fill: parent
                    asynchronous: true
                    cache: false
                    fillMode: Image.PreserveAspectFit
                    sourceSize: Qt.size(480, 144)
                    source: parent.visible ? "image://brushpreview/" + encodeURIComponent(brushes.presetId) + "?f=" + (brushes.animationMode !== "static" ? root.frame : 0) + "&r=" + brushes.revision : ""
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: Math.round(6 * Access.gap)
                FlipButton { objectName: "duplicatePresetButton"; icon: "duplicate"; text: qsTr("Duplicar"); onClicked: brushes.duplicatePreset(brushes.presetId) }
                FlipButton { objectName: "resetPresetButton"; visible: brushes.presetCanReset; icon: "restore"; text: qsTr("Restaurar este"); onClicked: brushes.resetPreset(brushes.presetId) }
                FlipButton { objectName: "deletePresetButton"; visible: brushes.presetIsCustom; text: qsTr("Apagar"); danger: true; onClicked: { const id = brushes.presetId; Access.ask(qsTr("Apagar o pincel \"%1\"? Isso não pode ser desfeito.").arg(brushes.presetName), qsTr("Apagar"), () => { if (brushes.deletePreset(id)) Sounds.play("chocalho") }) } }
                FlipButton { objectName: "exportPresetButton"; icon: "export"; text: qsTr("Exportar"); onClicked: brushes.exportCurrent() }
            }
            RowLayout { // renomear (só os pincéis do usuário)
                visible: brushes.presetIsCustom
                Layout.fillWidth: true
                spacing: Math.round(6 * Access.gap)
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: Math.round(36 * Access.targetScale)
                    radius: 10
                    color: root.theme.night ? root.theme.creamDark : "white"
                    border.width: 1
                    border.color: root.theme.panelEdge
                    TextInput {
                        id: renameInput
                        objectName: "renamePresetInput"
                        Accessible.role: Accessible.EditableText
                        Accessible.name: qsTr("Novo nome")
                        anchors.fill: parent
                        anchors.margins: 9
                        verticalAlignment: TextInput.AlignVCenter
                        font.pixelSize: Math.round(13 * Access.textScale)
                        color: root.theme.ink
                        maximumLength: 60
                        clip: true
                        Text { Accessible.ignored: true; visible: renameInput.text === "" && !renameInput.activeFocus; text: qsTr("Novo nome"); font: renameInput.font; color: root.theme.inkSoft }
                    }
                }
                FlipButton { objectName: "renamePresetButton"; icon: "rename"; text: qsTr("Renomear"); enabled: renameInput.text !== ""; onClicked: { brushes.renamePreset(brushes.presetId, renameInput.text); renameInput.text = "" } }
            }

            // coleções do pincel atual
            Text { text: qsTr("Coleções"); font.pixelSize: Math.round(12 * Access.textScale); font.bold: true; color: root.theme.inkSoft }
            Flow {
                Layout.fillWidth: true
                spacing: Math.round(6 * Access.gap)
                Repeater {
                    model: brushes.collections
                    FlipButton {
                        objectName: "collectionToggle_" + modelData
                        implicitHeight: Math.round(34 * Access.targetScale)
                        icon: "folder"
                        text: modelData
                        active: brushes.presetCollections.indexOf(modelData) >= 0
                        onClicked: brushes.toggleInCollection(modelData)
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Math.round(6 * Access.gap)
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: Math.round(36 * Access.targetScale)
                    radius: 10
                    color: root.theme.night ? root.theme.creamDark : "white"
                    border.width: 1
                    border.color: root.theme.panelEdge
                    TextInput {
                        id: collectionName
                        objectName: "newCollectionName"
                        Accessible.role: Accessible.EditableText
                        Accessible.name: qsTr("Nova coleção")
                        anchors.fill: parent
                        anchors.margins: 9
                        verticalAlignment: TextInput.AlignVCenter
                        font.pixelSize: Math.round(13 * Access.textScale)
                        color: root.theme.ink
                        maximumLength: 40
                        clip: true
                        Text { Accessible.ignored: true; visible: collectionName.text === "" && !collectionName.activeFocus; text: qsTr("Nova coleção"); font: collectionName.font; color: root.theme.inkSoft }
                    }
                }
                FlipButton { objectName: "createCollectionButton"; icon: "folderPlus"; text: qsTr("Criar"); onClicked: { brushes.createCollection(collectionName.text); collectionName.text = "" } }
            }
            FlipButton {
                objectName: "deleteCollectionButton"
                visible: root.inCollection
                text: qsTr("Apagar a coleção \"%1\"").arg(root.category)
                danger: true
                onClicked: Access.confirm(qsTr("Apagar a coleção \"%1\"? Os pincéis dela continuam na biblioteca.").arg(root.category), qsTr("Apagar"), () => { brushes.deleteCollection(root.category); root.category = "Favoritos" })
            }

            // ponta do pincel (forma geométrica ou imagem)
            // (numa peça de papel a ponta é a do material: a borda dele já faz esse papel)
            Text { visible: brushes.activeTool !== "smudge" && brushes.presetMaterial === ""; text: qsTr("Ponta"); font.pixelSize: Math.round(12 * Access.textScale); font.bold: true; color: root.theme.inkSoft }
            Flow {
                visible: brushes.activeTool !== "smudge" && brushes.presetMaterial === ""
                Layout.fillWidth: true
                spacing: Math.round(4 * Access.gap)
                Repeater {
                    model: brushes.tipChoices
                    Rectangle {
                        objectName: "tip_" + modelData.id
                        width: Math.round(40 * Access.targetScale)
                        height: width
                        radius: 8
                        color: root.theme.night ? root.sheet : brushes.tip === modelData.id ? root.theme.blueSoft : "white"
                        border.width: brushes.tip === modelData.id ? (Access.strongOutlines ? 4 : 2) : 1
                        border.color: brushes.tip === modelData.id ? root.theme.blue : root.theme.panelEdge
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: qsTr("Ponta: %1").arg(modelData.name)
                        Accessible.checkable: true
                        Accessible.checked: brushes.tip === modelData.id
                        Accessible.focusable: true
                        Accessible.onPressAction: brushes.setTip(modelData.id)
                        Image {
                            visible: modelData.id !== ""
                            anchors.fill: parent
                            anchors.margins: 4
                            asynchronous: true
                            sourceSize: Qt.size(32, 32)
                            source: modelData.id !== "" ? "image://brushpreview/" + encodeURIComponent("tip:" + modelData.id) : ""
                        }
                        Text { Accessible.ignored: true; visible: modelData.id === ""; anchors.centerIn: parent; text: "○"; font.pixelSize: Math.round(20 * Access.textScale); color: root.theme.night ? "#1B1712" : root.theme.ink }
                        TapHandler { onTapped: brushes.setTip(modelData.id) }
                    }
                }
            }
            FlipButton {
                objectName: "importTipButton"
                visible: brushes.activeTool !== "smudge" && brushes.presetMaterial === ""
                icon: "import"
                text: qsTr("Importar PNG como ponta")
                onClicked: root.tipImportRequested()
            }

            // liga/desliga e curva de pressão
            Flow {
                Layout.fillWidth: true
                spacing: Math.round(6 * Access.gap)
                Repeater {
                    model: brushes.toggles
                    FlipButton {
                        objectName: "toggle_" + modelData.key
                        implicitHeight: Math.round(34 * Access.targetScale)
                        text: modelData.label
                        active: modelData.on
                        onClicked: brushes.setToggle(modelData.key, !modelData.on)
                    }
                }
            }
            Text { text: qsTr("Curva de pressão"); font.pixelSize: Math.round(12 * Access.textScale); font.bold: true; color: root.theme.inkSoft }
            Flow {
                Layout.fillWidth: true
                spacing: Math.round(6 * Access.gap)
                Repeater {
                    model: brushes.pressureCurves
                    FlipButton {
                        objectName: "curve_" + modelData.id
                        implicitHeight: Math.round(34 * Access.targetScale)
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
                    spacing: Math.round(2 * Access.gap)
                    Rectangle {
                        objectName: "paramGroup_" + modelData.group
                        visible: index === 0 || brushes.paramControls[index - 1].group !== modelData.group
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        implicitHeight: Math.round(34 * Access.targetScale)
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
            Text { visible: brushes.activeTool !== "smudge"; Layout.topMargin: 6; text: qsTr("Linha viva"); font.pixelSize: Math.round(12 * Access.textScale); font.bold: true; color: root.theme.inkSoft }
            Flow {
                visible: brushes.activeTool !== "smudge"
                Layout.fillWidth: true
                spacing: Math.round(6 * Access.gap)
                Repeater {
                    model: brushes.animationModes
                    FlipButton {
                        objectName: "lineMode_" + modelData.id
                        implicitHeight: Math.round(34 * Access.targetScale)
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
                implicitHeight: Math.round(70 * Access.targetScale)
                radius: 10
                color: root.theme.night ? root.sheet : "white"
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
                Text { anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 4; text: qsTr("prévia · quadro %1").arg(root.frame); font.pixelSize: Math.round(9 * Access.textScale); color: root.theme.night ? "#54452F" : root.theme.inkSoft }
            }
            FlipButton {
                visible: brushes.animationMode !== "static" && brushes.activeTool !== "smudge"
                objectName: "reseedLineButton"
                icon: "replay"
                text: qsTr("Outra variação")
                onClicked: brushes.reseedAnimation()
            }
            // a linha viva também vale para o que já está desenhado: a seleção (ou o desenho inteiro) nos quadros escolhidos
            Text {
                visible: brushes.activeTool === "paint"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: Math.round(11 * Access.textScale)
                color: root.theme.inkSoft
                text: selection.hasSelection ? qsTr("Nos traços dentro da seleção (quadros selecionados, se marcado na seleção).")
                                             : qsTr("No desenho inteiro deste quadro (ou dos quadros selecionados, se marcado na seleção).")
            }
            Flow {
                visible: brushes.activeTool === "paint"
                Layout.fillWidth: true
                spacing: Math.round(6 * Access.gap)
                FlipButton {
                    objectName: "applyLineButton"
                    implicitHeight: Math.round(36 * Access.targetScale)
                    icon: "wave"
                    text: brushes.animationMode === "static" ? qsTr("Parar linha viva no desenho") : qsTr("Aplicar ao desenho")
                    onClicked: selection.applyBrushLineAnimation(brushes)
                }
                FlipButton {
                    objectName: "convertLineButton"
                    implicitHeight: Math.round(36 * Access.targetScale)
                    text: qsTr("Converter em desenhos editáveis")
                    onClicked: selection.convertLineAnimation()
                }
            }
            Text {
                objectName: "lineStatus"
                visible: brushes.activeTool === "paint" && selection.status !== ""
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: Math.round(11 * Access.textScale)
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
                Text { Layout.fillWidth: true; text: qsTr("Borracha usa o formato do pincel de pintura"); wrapMode: Text.Wrap; font.pixelSize: Math.round(12 * Access.textScale); color: root.theme.ink }
                FlipButton { objectName: "eraserLinkButton"; text: brushes.eraserLinked ? qsTr("Sim") : qsTr("Não"); active: brushes.eraserLinked; onClicked: brushes.eraserLinked = !brushes.eraserLinked }
            }

            // ---------------------------------------------------------------------------------- criar, trocar, padrões
            Rectangle { Layout.fillWidth: true; height: 2; color: root.theme.panelEdge }
            RowLayout {
                Layout.fillWidth: true
                spacing: Math.round(6 * Access.gap)
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: Math.round(40 * Access.targetScale)
                    radius: 10
                    color: root.theme.night ? root.theme.creamDark : "white"
                    border.width: 1
                    border.color: root.theme.panelEdge
                    TextInput {
                        id: newName
                        objectName: "newPresetName"
                        anchors.fill: parent
                        anchors.margins: 10
                        verticalAlignment: TextInput.AlignVCenter
                        font.pixelSize: Math.round(13 * Access.textScale)
                        color: root.theme.ink
                        maximumLength: 40
                        clip: true
                        Text { visible: newName.text === "" && !newName.activeFocus; text: qsTr("Nome do novo pincel"); font: newName.font; color: root.theme.inkSoft }
                    }
                }
                FlipButton { objectName: "savePresetButton"; text: qsTr("Criar"); primary: true; onClicked: { brushes.saveAsNewPreset(newName.text); newName.text = "" } }
            }
            Flow {
                Layout.fillWidth: true
                spacing: Math.round(6 * Access.gap)
                FlipButton { objectName: "exportFavoritesButton"; icon: "export"; text: qsTr("Exportar favoritos"); onClicked: brushes.exportFavorites() }
                FlipButton { objectName: "restoreBrushesButton"; icon: "restore"; text: qsTr("Todos os padrões"); onClicked: brushes.restoreDefaults() }
            }

            // importar: arquivos .flipbrush na pasta de troca
            Text { text: qsTr("Importar (.flipbrush em %1)").arg(brushes.exchangeFolder); Layout.fillWidth: true; wrapMode: Text.WrapAnywhere; font.pixelSize: Math.round(11 * Access.textScale); color: root.theme.inkSoft }
            Repeater {
                model: (brushes.revision, brushes.status, brushes.importableFiles())
                RowLayout {
                    Layout.fillWidth: true
                    Text { Layout.fillWidth: true; text: modelData.split("/").pop(); elide: Text.ElideMiddle; font.pixelSize: Math.round(13 * Access.textScale); color: root.theme.ink }
                    FlipButton { icon: "import"; implicitWidth: Math.round(40 * Access.targetScale); implicitHeight: Math.round(40 * Access.targetScale); iconSize: 20; onClicked: Qt.callLater(brushes.importFile, modelData) }
                }
            }
            Text {
                objectName: "brushStatus"
                visible: brushes.status !== ""
                Layout.fillWidth: true
                text: brushes.status
                wrapMode: Text.Wrap
                font.pixelSize: Math.round(12 * Access.textScale)
                color: root.theme.blueDark
            }
        }
    }
}
