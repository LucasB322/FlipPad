import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// AS CONFIGURAÇÕES: um fichário de papelão com cinco abas (Idioma, Áudio, Acessibilidade, Preferências gerais, Tutorial). É a
// mesma peça nos dois lugares: na janela de cartolina do editor (SettingsPanel) e por cima do Teatro (SettingsSheet). Largo, as
// abas ficam numa coluna ao lado da folha; estreito, numa fileira em cima dela.
Item {
    id: root
    property string page: "idioma"
    property bool inEditor: false
    readonly property bool wide: width >= 500
    readonly property bool named: Access.iconLabels // na fileira estreita: os nomes embaixo das figuras
    readonly property Theme theme: Theme {}
    readonly property var pages: [
        { id: "idioma", title: qsTr("Idioma"), art: ":/arte/idioma.svg", tint: "#B9D3EE" },
        { id: "audio", title: qsTr("Áudio"), art: ":/arte/audio.svg", tint: "#F3CFA0" },
        { id: "acesso", title: qsTr("Acessibilidade"), art: ":/arte/acesso.svg", tint: "#C4DFB6" },
        { id: "geral", title: qsTr("Preferências gerais"), art: ":/arte/geral.svg", tint: "#E3CBA3" },
        { id: "tutorial", title: qsTr("Tutorial"), art: ":/arte/tutorial.svg", tint: "#F5DF8E" }
    ]
    readonly property var current: root.pages.find((p) => p.id === root.page) || root.pages[0]
    signal closeRequested()
    signal inputRequested(string tab) // gestos ou atalhos
    signal assemblyRequested()        // ver a montagem do ateliê de novo (só no editor)
    signal lessonStarted()            // uma lição abriu no editor: as configurações saem da frente

    // Abre numa aba e, se for o caso, num ponto dela (uma seção, ou um capítulo do Tutorial).
    function show(page, what) {
        if (page)
            root.page = page
        if (what && sheet.item && sheet.item.show)
            sheet.item.show(what)
    }
    onPageChanged: { flick.contentY = 0; if (root.settled) Announce.say(root.pages.find((p) => p.id === root.page).title) }
    property bool settled: false // a página inicial, escolhida ao criar a tela, não é uma novidade para anunciar
    Component.onCompleted: root.settled = true

    Row { // estreito: a fileira de abas
        id: row
        visible: !root.wide
        width: parent.width
        spacing: 6
        Repeater {
            model: root.wide ? [] : root.pages
            SettingsTab {
                required property var modelData
                objectName: "settingsTab_" + modelData.id
                width: (row.width - 4 * row.spacing) / 5
                title: modelData.title
                art: modelData.art
                tint: modelData.tint
                named: root.named
                below: root.named
                current: root.page === modelData.id
                onChosen: root.page = modelData.id
            }
        }
    }
    Column { // largo: a coluna de abas
        id: column
        visible: root.wide
        width: Math.min(root.width * 0.36, Math.round(172 * (0.6 + 0.4 * Access.textScale)))
        spacing: Math.round(7 * Access.gap)
        Repeater {
            model: root.wide ? root.pages : []
            SettingsTab {
                required property var modelData
                objectName: "settingsTab_" + modelData.id
                width: column.width + (current ? 12 : 0) // a aberta avança sobre a folha
                implicitHeight: Math.min(Math.round(62 * Access.targetScale), (root.height - 4 * column.spacing) / 5)
                title: modelData.title
                art: modelData.art
                tint: modelData.tint
                current: root.page === modelData.id
                z: current ? 2 : 0
                onChosen: root.page = modelData.id
            }
        }
    }

    Slab { // a folha
        id: paper
        x: root.wide ? column.width + 6 : 0
        y: root.wide ? 0 : row.height + 9
        width: root.width - x
        height: root.height - y
        z: 1
        material: "folha"
        color: root.theme.cream
        sideColor: root.theme.cardWall
        sheets: 3
        thickness: 5
        radius: 8
        readonly property real side: root.width < 400 ? 10 : 14
        Item { // o título da folha
            id: header
            x: paper.side + (root.wide ? 6 : 0)
            y: 8
            width: parent.width - x - 8
            height: Math.max(40, heading.implicitHeight + 6)
            Text {
                id: heading
                objectName: "settingsHeading"
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - closeButton.width - 10
                text: root.current.title
                elide: Text.ElideRight
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: Math.round(root.theme.textTitle * 0.7)
                font.pixelSize: root.theme.textTitle
                font.bold: true
                color: root.theme.ink
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            FlipButton {
                id: closeButton
                objectName: "settingsCloseButton"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: Math.round(40 * Access.targetScale)
                implicitHeight: Math.round(40 * Access.targetScale)
                iconSize: 18
                icon: "close"
                label: qsTr("Fechar as configurações")
                onClicked: root.closeRequested()
            }
        }
        Flickable {
            id: flick
            objectName: "settingsFlick"
            x: paper.side
            y: header.y + header.height + 6
            width: parent.width - 2 * paper.side + 4
            height: parent.height - y - 8
            clip: true
            contentHeight: sheet.height + 8
            boundsBehavior: Flickable.StopAtBounds
            Loader { // só a página aberta existe: leve para abrir, e o leitor de tela não passa pelas outras
                id: sheet
                objectName: "settingsPage"
                width: flick.width - 4
                sourceComponent: root.page === "idioma" ? languagePage : root.page === "audio" ? audioPage
                               : root.page === "acesso" ? accessPage : root.page === "geral" ? generalPage : tutorialPage
            }
        }
        ScrollHint { target: flick }
    }
    // onde a pessoa estava em cada aba: volta para lá ao trocar de aba e voltar
    property string accessSection: "visao"
    property string generalSection: "editor"
    property var tutorialPlace: ({ module: "", chapter: "" })
    Component { id: languagePage; LanguagePage {} }
    Component { id: audioPage; AudioPage {} }
    Component { id: accessPage; AccessPage { section: root.accessSection; onSectionChanged: { root.accessSection = section; flick.contentY = 0 } onInputRequested: (tab) => root.inputRequested(tab) } }
    Component {
        id: generalPage
        GeneralPage {
            inEditor: root.inEditor
            section: root.generalSection
            onSectionChanged: { root.generalSection = section; flick.contentY = 0 }
            onInputRequested: (tab) => root.inputRequested(tab)
            onAssemblyRequested: root.assemblyRequested()
        }
    }
    Component {
        id: tutorialPage
        TutorialPage {
            module: root.tutorialPlace.module
            chapter: root.tutorialPlace.chapter
            viewHeight: flick.height
            onMoved: { root.tutorialPlace = { module: module, chapter: chapter }; flick.contentY = 0 }
            onLessonStarted: root.lessonStarted()
        }
    }
}
