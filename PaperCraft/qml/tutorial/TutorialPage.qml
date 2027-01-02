import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// O TUTORIAL, na aba das Configurações: um pequeno manual de papel. Três níveis: a capa (módulos, lições no editor e onde a pessoa
// parou), um módulo (os capítulos dele) e um capítulo (a demonstração e as folhas). Nada é obrigatório nem cobrado: o progresso só
// marca por onde a pessoa já passou.
Item {
    id: root
    property string module: ""
    property string chapter: ""
    property int part: 0
    property real viewHeight: 400
    readonly property Theme theme: Theme {}
    readonly property var openModule: root.module !== "" ? book.modules.find((m) => m.id === root.module) || null : null
    readonly property var openChapter: root.chapter !== "" ? book.chapter(root.chapter) : null
    readonly property string level: root.openChapter ? "chapter" : (root.openModule || root.module === "licoes" ? "module" : "home")
    signal moved()        // mudou de lugar: a folha volta para cima
    signal lessonStarted()
    width: parent ? parent.width : 320
    implicitHeight: level.item ? level.item.implicitHeight : 0
    height: implicitHeight

    TutorialBook { id: book }
    function show(what) { // "papercraft" (capítulo), "desenho" (módulo) ou "licoes"
        if (book.chapter(what))
            root.goChapter(what)
        else
            root.goModule(what)
    }
    function goHome() { Speech.stop(); root.chapter = ""; root.module = ""; root.arrive() }
    function goModule(id) { Speech.stop(); root.chapter = ""; root.module = id; root.arrive() }
    function arrive() { // quem usa o teclado ou um leitor de tela continua na folha nova, e ouve o que ela diz
        root.moved()
        Guide.enter(root)
        if (root.openChapter)
            Announce.say(root.openChapter.title + ". " + root.openChapter.parts[root.part], "tutorial")
        else if (root.openModule)
            Announce.say(root.openModule.title + ". " + root.openModule.text, "tutorial")
    }
    function goChapter(id) {
        const m = book.moduleOf(id)
        if (!m)
            return
        Speech.stop()
        root.part = Math.min(Tutorial.stateOf(id) === "feito" ? 0 : Tutorial.partOf(id), book.chapter(id).parts.length - 1)
        root.module = m.id
        root.chapter = id
        Tutorial.visit(id, root.part)
        root.arrive()
    }
    function turn(to) {
        root.part = to
        Tutorial.visit(root.chapter, to)
        if (Speech.speaking)
            Speech.say(root.openChapter.parts[to])
        else
            Announce.say(qsTr("Folha %1 de %2").arg(to + 1).arg(root.openChapter.parts.length) + ". " + root.openChapter.parts[to])
    }
    function start(id) {
        const l = book.lesson(id)
        const at = Tutorial.stateOf(id) === "andamento" ? Tutorial.partOf(id) : 0
        if (Tutorial.startLesson(id, l.scene, Math.min(at, l.steps.length - 1)))
            root.lessonStarted()
    }
    Component.onDestruction: Speech.stop()
    // quem está em qual capítulo (para a capa): as ligações leem `Tutorial.revision` para se refazerem
    function state(id) { return Tutorial.revision >= 0 ? Tutorial.stateOf(id) : "" }
    function doneIn(m) { return m.chapters.filter((c) => root.state(c.id) === "feito").length }

    Loader {
        id: level
        objectName: "tutorialLevel_" + root.level
        width: root.width
        sourceComponent: root.level === "home" ? home : root.level === "module" ? moduleView : chapterView
    }

    // ---------------------------------------------------------------- peças
    component Seal: Item { // o estado de um capítulo: um círculo vazio, meio cheio ou com o visto (a forma diz, não só a cor)
        property string value: ""
        width: 24; height: 24
        Rectangle { anchors.fill: parent; anchors.margins: 1.5; radius: width / 2; color: parent.value === "feito" ? root.theme.iconGreen : "transparent"; border.width: 2; border.color: parent.value === "" ? root.theme.pencil : root.theme.iconGreen }
        FlipIcon { visible: parent.value === "feito"; anchors.centerIn: parent; name: "check"; size: 14; depth: 0; color: "white" }
        Item { visible: parent.value === "andamento"; x: 5; y: 5; width: 7; height: 14; clip: true; Rectangle { width: 14; height: 14; radius: 7; color: root.theme.iconGreen } }
    }
    function stateText(v) { return v === "feito" ? qsTr("concluído") : v === "andamento" ? qsTr("em andamento") : qsTr("ainda não aberto") }

    component Card: Item { // um cartão que se toca
        id: card
        property string name: ""   // o que o leitor de tela diz
        property string hint: ""
        property color tint: root.theme.paper
        default property alias content: inside.data
        signal clicked()
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: card.name
        Accessible.description: card.hint
        Accessible.focusable: true
        Accessible.onPressAction: card.press()
        function press() { Sounds.play("rascunho"); card.clicked() }
        Slab {
            id: slab
            anchors.fill: parent
            color: card.tint
            sideColor: root.theme.contrast ? root.theme.cardWall : Qt.darker(card.tint, 1.28)
            thickness: 5
            radius: 11
            elevation: area.containsMouse && !area.pressed ? 2 : 0
            press: area.pressed ? 1 : 0
            Behavior on press { enabled: !gestures.reduceMotion; NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
            Item { id: inside; anchors.fill: parent }
        }
        MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: card.press() }
    }

    component TopLine: Item { // voltar + o título deste nível
        id: top
        property string title: ""
        property string backName: ""
        signal back()
        width: parent ? parent.width : 300
        implicitHeight: Math.max(backButton.height, topText.implicitHeight) + 4
        FlipButton {
            id: backButton
            objectName: "tutorialBack"
            implicitWidth: Math.round(44 * Access.targetScale); implicitHeight: Math.round(40 * Access.targetScale); iconSize: 20
            icon: "arrowLeft"
            label: top.backName
            onClicked: top.back()
        }
        Text {
            id: topText
            objectName: "tutorialTitle"
            anchors.left: backButton.right
            anchors.leftMargin: 12
            anchors.right: parent.right
            anchors.verticalCenter: backButton.verticalCenter
            wrapMode: Text.Wrap
            text: top.title
            font.pixelSize: Math.round(17 * Access.textScale)
            font.bold: true
            color: root.theme.ink
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
    }

    // ---------------------------------------------------------------- a capa
    Component {
        id: home
        Column {
            id: cover
            spacing: Math.round(11 * Access.gap)
            readonly property var last: Tutorial.revision >= 0 && Tutorial.lastId !== "" ? (book.chapter(Tutorial.lastId) || book.lesson(Tutorial.lastId)) : null
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("Um manual para abrir quando quiser. Escolha o que quer aprender, na ordem que preferir, e saia a qualquer momento.")
                font.pixelSize: root.theme.textBody
                color: root.theme.inkSoft
            }
            Text {
                visible: Tutorial.error !== ""
                objectName: "tutorialError"
                width: parent.width
                wrapMode: Text.Wrap
                text: Tutorial.error
                font.pixelSize: root.theme.textBody
                color: root.theme.danger
            }
            Card { // continuar de onde parou
                visible: cover.last !== null
                objectName: "tutorialResume"
                width: parent.width
                height: Math.max(52, resumeText.implicitHeight + 20)
                tint: root.theme.contrast ? root.theme.paper : (root.theme.night ? root.theme.panel : "#FFF1C4")
                name: resumeText.text
                onClicked: book.lesson(Tutorial.lastId) ? root.start(Tutorial.lastId) : root.goChapter(Tutorial.lastId)
                FlipIcon { x: 14; anchors.verticalCenter: parent.verticalCenter; name: "play"; size: 20; color: root.theme.blueDark }
                Text { id: resumeText; Accessible.ignored: true; x: 46; width: parent.width - 58; anchors.verticalCenter: parent.verticalCenter; wrapMode: Text.Wrap
                    text: cover.last ? qsTr("Continuar: %1").arg(cover.last.title) : ""; font.pixelSize: root.theme.textSubtitle; font.weight: Font.DemiBold; color: root.theme.ink }
            }
            Grid {
                id: shelf
                width: parent.width
                columns: Math.max(1, Math.min(3, Math.floor(width / (150 * (0.55 + 0.45 * Access.textScale)))))
                columnSpacing: Math.round(10 * Access.gap)
                rowSpacing: Math.round(10 * Access.gap)
                Repeater {
                    model: book.modules.concat([{ id: "licoes", title: qsTr("Tutoriais interativos"), art: ":/arte/exercicio.svg", text: qsTr("Aprenda fazendo, no editor, com um projeto de demonstração."), chapters: null }])
                    Card {
                        id: moduleCard
                        required property int index
                        required property var modelData
                        readonly property int total: modelData.chapters ? modelData.chapters.length : book.lessons.length
                        readonly property int done: modelData.chapters ? root.doneIn(modelData) : book.lessons.filter((l) => root.state(l.id) === "feito").length
                        objectName: "tutorialModule_" + modelData.id
                        readonly property bool keyboardStart: index === 0
                        width: (shelf.width - (shelf.columns - 1) * shelf.columnSpacing) / shelf.columns
                        height: shelf.columns === 1 ? Math.max(84, moduleWords.implicitHeight + 22) : Math.round(76 + 78 * Access.textScale)
                        name: modelData.title
                        hint: modelData.text + " " + moduleSeen.text
                        onClicked: root.goModule(modelData.id)
                        ArtItem { id: moduleArt; x: shelf.columns === 1 ? 10 : (parent.width - width) / 2; y: shelf.columns === 1 ? (parent.height - height) / 2 : 8; width: 60; height: 60; source: moduleCard.modelData.art }
                        Column {
                            id: moduleWords
                            x: shelf.columns === 1 ? 82 : 9
                            y: shelf.columns === 1 ? (parent.height - implicitHeight) / 2 : 72
                            width: parent.width - x - 9
                            spacing: 2
                            Text { Accessible.ignored: true; width: parent.width; horizontalAlignment: shelf.columns === 1 ? Text.AlignLeft : Text.AlignHCenter; text: moduleCard.modelData.title; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight; font.pixelSize: root.theme.textBody; font.bold: true; color: root.theme.ink }
                            Text { Accessible.ignored: true; width: parent.width; horizontalAlignment: shelf.columns === 1 ? Text.AlignLeft : Text.AlignHCenter; text: moduleCard.modelData.text; wrapMode: Text.Wrap; maximumLineCount: 3; elide: Text.ElideRight; font.pixelSize: root.theme.textCaption; color: root.theme.inkSoft }
                            Text { id: moduleSeen; Accessible.ignored: true; width: parent.width; horizontalAlignment: shelf.columns === 1 ? Text.AlignLeft : Text.AlignHCenter; text: qsTr("%1 de %2 vistos").arg(moduleCard.done).arg(moduleCard.total); visible: moduleCard.done > 0; font.pixelSize: root.theme.textCaption; font.weight: Font.DemiBold; color: root.theme.iconGreen }
                        }
                    }
                }
            }
            FlipButton {
                objectName: "tutorialRestartAll"
                visible: Tutorial.revision >= 0 && (Tutorial.lastId !== "" || book.modules.some((m) => root.doneIn(m) > 0) || book.lessons.some((l) => root.state(l.id) !== ""))
                implicitHeight: Math.round(40 * Access.targetScale)
                icon: "restore"
                iconSize: 18
                text: qsTr("Limpar as marcas de progresso")
                onClicked: Tutorial.restartAll()
            }
        }
    }

    // ---------------------------------------------------------------- um módulo: os capítulos (ou as lições)
    Component {
        id: moduleView
        Column {
            spacing: Math.round(9 * Access.gap)
            TopLine {
                title: root.openModule ? root.openModule.title : qsTr("Tutoriais interativos")
                backName: qsTr("Voltar à capa do Tutorial")
                onBack: root.goHome()
            }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: root.openModule ? root.openModule.text
                                      : qsTr("O FlipPad abre um projeto de demonstração e guia você passo a passo. O seu projeto é salvo antes e volta como estava quando você sair.")
                font.pixelSize: root.theme.textBody
                color: root.theme.inkSoft
            }
            Text { visible: !root.openModule && Tutorial.error !== ""; width: parent.width; wrapMode: Text.Wrap; text: Tutorial.error; font.pixelSize: root.theme.textBody; color: root.theme.danger }
            Repeater {
                model: root.openModule ? root.openModule.chapters : book.lessons
                Card {
                    id: line
                    required property int index
                    required property var modelData
                    readonly property bool isLesson: !root.openModule
                    readonly property string seen: root.state(modelData.id)
                    objectName: (isLesson ? "lesson_" : "chapter_") + modelData.id
                    readonly property bool keyboardStart: index === 0
                    width: parent.width
                    height: Math.max(Math.round(54 * Access.targetScale), lineWords.implicitHeight + 18)
                    name: modelData.title
                    hint: (isLesson ? modelData.text + " " + qsTr("%1 passos").arg(modelData.steps.length) + ", " : "") + root.stateText(seen)
                    onClicked: isLesson ? root.start(modelData.id) : root.goChapter(modelData.id)
                    Seal { id: seal; x: 12; anchors.verticalCenter: parent.verticalCenter; value: line.seen }
                    Column {
                        id: lineWords
                        x: 48
                        width: parent.width - 88
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 1
                        Text { Accessible.ignored: true; width: parent.width; text: line.modelData.title; wrapMode: Text.Wrap; font.pixelSize: root.theme.textSubtitle; font.weight: Font.DemiBold; color: root.theme.ink }
                        Text { Accessible.ignored: true; width: parent.width; visible: line.isLesson; text: line.isLesson ? line.modelData.text + " " + qsTr("%1 passos").arg(line.modelData.steps.length) : ""; wrapMode: Text.Wrap; font.pixelSize: root.theme.textTool; color: root.theme.inkSoft }
                    }
                    FlipIcon { anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter; name: line.isLesson ? "play" : "chevronRight"; size: 18; color: root.theme.blueDark }
                }
            }
        }
    }

    // ---------------------------------------------------------------- um capítulo: a demonstração e as folhas
    Component {
        id: chapterView
        Column {
            id: view
            readonly property var c: root.openChapter || ({ id: "", title: "", parts: [""], scene: "" })
            readonly property bool seen: root.state(c.id) === "feito"
            readonly property bool lastPart: root.part >= c.parts.length - 1
            readonly property string next: book.after(c.id)
            readonly property var lesson: c.lesson ? book.lesson(c.lesson) : null
            spacing: Math.round(10 * Access.gap)
            TopLine {
                title: view.c.title
                backName: root.openModule ? qsTr("Voltar a %1").arg(root.openModule.title) : qsTr("Voltar")
                onBack: root.goModule(root.module)
            }
            TutorialScene {
                id: scene
                objectName: "tutorialScene"
                width: parent.width
                height: Math.min(200, Math.max(130, width * 0.5))
                scene: view.c.scene
                FlipButton { // quem quer olhar com calma para a cena
                    objectName: "scenePause"
                    visible: !gestures.reduceMotion
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: 9
                    implicitWidth: Math.round(34 * Access.targetScale); implicitHeight: Math.round(32 * Access.targetScale); iconSize: 14
                    icon: scene.paused ? "play" : "pause"
                    label: scene.paused ? qsTr("Continuar a demonstração") : qsTr("Parar a demonstração")
                    onClicked: scene.paused = !scene.paused
                }
            }
            SectionCard { // a folha
                Text {
                    objectName: "tutorialText"
                    x: 6
                    width: parent.width - 12
                    wrapMode: Text.Wrap
                    text: view.c.parts[Math.min(root.part, view.c.parts.length - 1)]
                    font.pixelSize: root.theme.textSubtitle
                    lineHeight: 1.18
                    color: root.theme.ink
                    Accessible.role: Accessible.Paragraph
                    Accessible.name: text
                }
            }
            Item { // folhear
                width: parent.width
                height: previous.height + 2
                FlipButton {
                    id: previous
                    objectName: "tutorialPrevious"
                    implicitWidth: Math.round(52 * Access.targetScale); implicitHeight: Math.round(44 * Access.targetScale)
                    icon: "chevronLeft"; iconSize: 20
                    label: qsTr("Folha anterior")
                    enabled: root.part > 0
                    onClicked: root.turn(root.part - 1)
                }
                Row { // os pontos: em que folha está
                    anchors.centerIn: parent
                    spacing: 8
                    Accessible.role: Accessible.StaticText
                    Accessible.name: qsTr("Folha %1 de %2").arg(root.part + 1).arg(view.c.parts.length)
                    Repeater { model: view.c.parts.length; Rectangle { required property int index; width: index === root.part ? 20 : 10; height: 10; radius: 5; color: index === root.part ? root.theme.action : root.theme.panelEdge; border.width: root.theme.contrast ? 1.5 : 0; border.color: root.theme.ink } }
                }
                FlipButton {
                    objectName: "tutorialNext"
                    readonly property bool keyboardStart: true
                    anchors.right: parent.right
                    implicitHeight: Math.round(44 * Access.targetScale)
                    primary: true
                    text: view.lastPart ? qsTr("Concluir") : qsTr("Próxima")
                    label: view.lastPart ? qsTr("Concluir este capítulo") : qsTr("Próxima folha")
                    onClicked: {
                        if (!view.lastPart)
                            return root.turn(root.part + 1)
                        Tutorial.setDone(view.c.id, true)
                        const following = view.next
                        const m = book.moduleOf(following)
                        if (m && m.id === root.module) // o próximo deste módulo; no fim dele, volta à lista
                            root.goChapter(following)
                        else
                            root.goModule(root.module)
                    }
                }
            }
            Flow {
                width: parent.width
                spacing: Math.round(8 * Access.gap)
                FlipButton {
                    objectName: "tutorialTry"
                    visible: view.lesson !== null
                    implicitHeight: Math.round(42 * Access.targetScale)
                    icon: "pencil"; iconSize: 18
                    text: qsTr("Experimentar no editor")
                    hint: qsTr("Abre um projeto de demonstração. O seu projeto é salvo antes e volta quando você sair.")
                    onClicked: root.start(view.lesson.id)
                }
                FlipButton {
                    objectName: "tutorialListen"
                    visible: Speech.available
                    implicitHeight: Math.round(42 * Access.targetScale)
                    icon: Speech.speaking ? "stop" : "speaker"; iconSize: 18
                    silent: true
                    text: Speech.speaking ? qsTr("Parar") : qsTr("Ouvir")
                    label: Speech.speaking ? qsTr("Parar a leitura") : qsTr("Ouvir esta folha em voz alta")
                    onClicked: Speech.speaking ? Speech.stop() : Speech.say(view.c.title + ". " + view.c.parts[root.part])
                }
                FlipButton {
                    objectName: "tutorialDone"
                    implicitHeight: Math.round(42 * Access.targetScale)
                    icon: "check"; iconSize: 18
                    active: view.seen
                    text: view.seen ? qsTr("Concluído") : qsTr("Marcar como concluído")
                    onClicked: Tutorial.setDone(view.c.id, !view.seen)
                }
            }
            Text { visible: Tutorial.error !== ""; width: parent.width; wrapMode: Text.Wrap; text: Tutorial.error; font.pixelSize: root.theme.textBody; color: root.theme.danger }
        }
    }
}
