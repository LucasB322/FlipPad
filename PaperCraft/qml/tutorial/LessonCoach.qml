import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// O GUIA das lições no editor: um anel em volta do controle da vez e um cartão ao lado com o que fazer. O editor continua inteiro
// funcionando: o anel não segura toque nenhum, e o cartão se encosta onde atrapalha menos. Dá para avançar, voltar, pausar (vira uma
// fichinha na beira) e sair a qualquer momento. Quando a pessoa faz o que o passo pede, aparece um visto; avançar é com ela.
Item {
    id: root
    property Item view: null // o EditorView
    anchors.fill: parent
    readonly property Theme theme: Theme {}
    readonly property bool running: Tutorial.lesson !== "" && shell.screen === "editor"
    readonly property var lesson: loader.item && Tutorial.lesson !== "" ? loader.item.lesson(Tutorial.lesson) : null
    readonly property int count: root.lesson ? root.lesson.steps.length : 0
    readonly property bool atEnd: root.lesson !== null && Tutorial.step >= root.count
    readonly property var step: root.lesson && !root.atEnd ? root.lesson.steps[Tutorial.step] : null
    Loader { id: loader; active: Tutorial.lesson !== ""; sourceComponent: Component { TutorialBook {} } }

    // ---------------------------------------------------------------- o que o passo espera
    property bool reached: false
    property var base: ({})
    property bool played: false
    property bool saved: false
    property bool wasTransforming: false
    property bool confirmed: false
    property bool wasHidden: false
    readonly property string stepKey: root.lesson ? Tutorial.lesson + "/" + Tutorial.step : ""
    onStepKeyChanged: {
        root.reached = false
        if (root.stepKey === "")
            return
        root.played = false
        root.saved = false
        root.confirmed = false
        root.wasTransforming = selection.transforming
        root.wasHidden = Reader.hiddenLayers() > 0
        root.base = { strokes: Reader.strokes(), frames: editor.frameCount, preset: brushes.presetId, color: brushes.hex, layers: editor.layerCount,
                      label: selection.transformLabel, effects: Reader.layerEffects() }
        look.bring = true
        look.restart()
        root.speak()
    }
    function speak() {
        if (root.step)
            Announce.sayNow(qsTr("Passo %1 de %2").arg(Tutorial.step + 1).arg(root.count) + ". " + root.step.text)
        else if (root.atEnd)
            Announce.sayNow(closing.text)
    }
    function achieved() {
        switch (root.step ? root.step.done : "") {
        case "pencil": return stage.tool === "pencil"
        case "brush": return brushes.presetId !== root.base.preset
        case "stroke": return Reader.strokes() > root.base.strokes
        case "frame": return editor.frameCount > root.base.frames
        case "onion": return editor.onionSkin
        case "play": return root.played
        case "save": return root.saved
        case "library": return root.view !== null && root.view.brushLibraryOpen
        case "papercraft": return brushes.presetMaterial !== ""
        case "cutout": return brushes.presetId.indexOf("recorte") >= 0
        case "color": return brushes.hex !== root.base.color
        case "layers": return root.view !== null && root.view.layersOpen
        case "layer": return editor.currentLayerIndex === 1
        case "hidden": return root.wasHidden
        case "newlayer": return editor.layerCount > root.base.layers
        case "transform": return selection.transforming
        case "moved": return selection.transforming && selection.transformLabel !== root.base.label
        case "confirmed": return root.confirmed || !selection.transforming
        case "filters": return root.view !== null && root.view.filtersOpen
        case "effect": return Reader.layerEffects() > root.base.effects
        }
        return false
    }
    function check() {
        if (!root.running || root.reached || !root.step || !root.achieved())
            return
        root.reached = true
        Announce.say(qsTr("Feito!"))
    }
    Connections {
        target: editor
        enabled: root.running
        function onPlayingChanged() { if (editor.playing) root.played = true; root.check() }
        function onIoFinished(ok, kind) { if (ok && kind === "save") root.saved = true; root.check() }
        function onLayerStateChanged() { if (Reader.hiddenLayers() > 0) root.wasHidden = true }
    }
    Connections {
        target: selection
        enabled: root.running
        function onTransformChanged() { if (root.wasTransforming && !selection.transforming) root.confirmed = true; root.wasTransforming = selection.transforming }
    }

    // ---------------------------------------------------------------- onde está o controle
    property rect target: Qt.rect(0, 0, 0, 0)
    property rect drawing: Qt.rect(0, 0, 0, 0) // o Stage
    Timer { // os painéis abrem, fecham e mudam de lugar: o anel acompanha
        id: look
        property bool bring: false
        interval: 180
        repeat: true
        triggeredOnStart: true
        running: root.running && !Tutorial.paused
        onTriggered: {
            root.check()
            let at = Qt.rect(0, 0, 0, 0)
            for (const name of root.step ? root.step.target : []) {
                const r = Guide.whereIs(name, look.bring)
                if (r.width > 0) {
                    at = Qt.rect(r.x / Access.scale, r.y / Access.scale, r.width / Access.scale, r.height / Access.scale)
                    break
                }
            }
            look.bring = false
            if (at !== root.target)
                root.target = at
            const s = Guide.whereIs("stageView")
            root.drawing = Qt.rect(s.x / Access.scale, s.y / Access.scale, s.width / Access.scale, s.height / Access.scale)
        }
    }
    readonly property bool pointing: root.running && !Tutorial.paused && root.step !== null && root.target.width > 0
    readonly property bool wide: root.target.width * root.target.height > root.width * root.height * 0.18 // o Stage, um painel grande

    Item { // o anel
        id: ring
        objectName: "lessonRing"
        visible: root.pointing
        readonly property real pad: root.wide ? 0 : 6
        x: root.target.x - pad
        y: root.target.y - pad
        width: root.target.width + 2 * pad
        height: root.target.height + 2 * pad
        property real beat: 0
        SequentialAnimation on beat { // uma respiração lenta (sem piscar)
            running: ring.visible && !gestures.reduceMotion
            loops: Animation.Infinite
            NumberAnimation { to: 1; duration: 900; easing.type: Easing.InOutSine }
            NumberAnimation { to: 0; duration: 900; easing.type: Easing.InOutSine }
        }
        Rectangle { anchors.fill: parent; anchors.margins: -2 - 3 * ring.beat; radius: 16; color: "transparent"; border.width: 4; border.color: "#F2A03C" }
        Rectangle { anchors.fill: parent; anchors.margins: 1 - 3 * ring.beat; radius: 13; color: "transparent"; border.width: 2; border.color: "#FFFDF6" }
    }

    // ---------------------------------------------------------------- o cartão
    // o lado do controle em que o cartão cabe sem cobri-lo; se o passo pede um desenho, o lugar que deixa mais Stage à vista
    readonly property point place: {
        const w = card.width, h = card.height, t = root.target, gap = 16, edge = 10
        const fits = (x, y) => x >= edge && y >= edge && x + w <= root.width - edge && y + h <= root.height - edge
        const inX = (x) => Math.max(edge, Math.min(root.width - w - edge, x)), inY = (y) => Math.max(edge, Math.min(root.height - h - edge, y))
        const over = (x, y, r) => Math.max(0, Math.min(x + w, r.x + r.width) - Math.max(x, r.x)) * Math.max(0, Math.min(y + h, r.y + r.height) - Math.max(y, r.y))
        if (!root.pointing)
            return Qt.point((root.width - w) / 2, root.height - h - 24)
        const cx = inX(t.x + t.width / 2 - w / 2), cy = inY(t.y + t.height / 2 - h / 2)
        const right = root.width - w - edge, bottom = root.height - h - edge
        const draws = root.step.done === "stroke" || root.step.draw === true
        const tries = [[cx, t.y + t.height + gap], [t.x + t.width + gap, cy], [t.x - w - gap, cy], [cx, t.y - h - gap]]
            .concat(draws ? [[cx, bottom], [right, bottom], [edge, bottom], [right, edge], [edge, edge]] : [])
        let best = null, least = Infinity
        for (const p of tries) {
            if (!fits(p[0], p[1]) || (!root.wide && over(p[0], p[1], t) > 0))
                continue
            const cost = draws ? over(p[0], p[1], root.drawing) : 0
            if (cost < least - 1) { // entre iguais, fica o primeiro: o mais perto do controle
                least = cost
                best = p
            }
        }
        return best ? Qt.point(best[0], best[1]) : Qt.point(inX(t.x + t.width - w - 12), inY(t.y + 12))
    }
    Item {
        id: card
        objectName: "lessonCard"
        property string keyboardRegion: "lesson"
        property point moved: Qt.point(0, 0) // a pessoa pode empurrar o cartão para o lado
        // o lugar anda até o próximo; o limite da janela vale o tempo todo (um passo com mais texto faz o cartão crescer, sem sair por baixo)
        property real toX: root.place.x + moved.x
        property real toY: root.place.y + moved.y
        Behavior on toX { enabled: !gestures.reduceMotion && !mover.active && card.visible; NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        Behavior on toY { enabled: !gestures.reduceMotion && !mover.active && card.visible; NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        x: Math.max(6, Math.min(root.width - width - 6, toX))
        y: Math.max(6, Math.min(root.height - height - 6, toY))
        width: Math.min(root.width - 16, Math.round(306 * (0.5 + 0.5 * Access.textScale)))
        height: words.implicitHeight + 32
        Accessible.role: Accessible.Grouping
        Accessible.name: root.lesson ? root.lesson.title : ""
        Connections { target: root; function onStepKeyChanged() { card.moved = Qt.point(0, 0) } }
        Slab { anchors.fill: parent; color: root.theme.paper; sideColor: root.theme.cardWall; thickness: 7; radius: 14; elevation: 10; accent: "#F2A03C"; accentWidth: 2.4 }
        DragHandler {
            id: mover
            target: null
            property point start
            onActiveChanged: if (active) start = card.moved
            onTranslationChanged: if (active) card.moved = Qt.point(start.x + translation.x / Access.scale, start.y + translation.y / Access.scale)
        }
        Column {
            id: words
            x: 15
            y: 11
            width: parent.width - 30
            spacing: 9
            Item {
                width: parent.width
                height: Math.max(leave.height, counter.implicitHeight)
                Text {
                    id: counter
                    objectName: "lessonCounter"
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - leave.width - hold.width - 16
                    elide: Text.ElideRight
                    text: root.atEnd ? (root.lesson ? root.lesson.title : "") : qsTr("Passo %1 de %2").arg(Tutorial.step + 1).arg(root.count)
                    font.pixelSize: root.theme.textTool
                    font.bold: true
                    color: root.theme.blueDark
                }
                FlipButton {
                    id: hold
                    objectName: "lessonPause"
                    visible: !root.atEnd
                    anchors.right: leave.left
                    anchors.rightMargin: 6
                    implicitWidth: Math.round(34 * Access.targetScale); implicitHeight: Math.round(32 * Access.targetScale); iconSize: 14
                    icon: "pause"
                    label: qsTr("Pausar a lição")
                    onClicked: Tutorial.paused = true
                }
                FlipButton {
                    id: leave
                    objectName: "lessonLeave"
                    anchors.right: parent.right
                    implicitWidth: Math.round(34 * Access.targetScale); implicitHeight: Math.round(32 * Access.targetScale); iconSize: 14
                    icon: "close"
                    label: qsTr("Sair da lição")
                    onClicked: Tutorial.leaveLesson(root.atEnd)
                }
            }
            Text {
                objectName: "lessonText"
                visible: !root.atEnd
                width: parent.width
                wrapMode: Text.Wrap
                text: root.step ? root.step.text : ""
                font.pixelSize: root.theme.textSubtitle
                lineHeight: 1.1
                color: root.theme.ink
            }
            Text {
                id: closing
                visible: root.atEnd
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("Pronto, você chegou ao fim desta lição. O que você desenhou está num projeto de demonstração: guarde no Teatro, se quiser, ou volte ao que estava fazendo.")
                font.pixelSize: root.theme.textSubtitle
                lineHeight: 1.1
                color: root.theme.ink
            }
            Row { // o visto do passo
                visible: root.reached && !root.atEnd
                spacing: 6
                FlipIcon { anchors.verticalCenter: parent.verticalCenter; name: "check"; size: 18; color: root.theme.iconGreen }
                Text { objectName: "lessonDone"; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Feito!"); font.pixelSize: root.theme.textBody; font.bold: true; color: root.theme.iconGreen }
            }
            Flow {
                width: parent.width
                spacing: Math.round(8 * Access.gap)
                layoutDirection: Qt.RightToLeft
                FlipButton {
                    objectName: "lessonNext"
                    implicitHeight: Math.round(42 * Access.targetScale)
                    primary: true
                    text: root.atEnd ? qsTr("Voltar ao que eu fazia") : qsTr("Avançar")
                    onClicked: root.atEnd ? Tutorial.leaveLesson(true) : Tutorial.step = Tutorial.step + 1
                }
                FlipButton {
                    objectName: "lessonKeep"
                    visible: root.atEnd
                    implicitHeight: Math.round(42 * Access.targetScale)
                    icon: "save"
                    iconSize: 17
                    text: qsTr("Guardar no Teatro")
                    onClicked: { const name = Tutorial.keepDemo(); if (name !== "") shell.showNotice(qsTr("Guardado no Teatro: %1").arg(name)) }
                }
                FlipButton {
                    objectName: "lessonBack"
                    visible: Tutorial.step > 0 && !root.atEnd
                    implicitHeight: Math.round(42 * Access.targetScale)
                    text: qsTr("Voltar")
                    label: qsTr("Voltar um passo")
                    onClicked: Tutorial.step = Tutorial.step - 1
                }
            }
        }
    }
    PaperMotion { target: card; open: root.running && !Tutorial.paused && root.lesson !== null; from: "bottom" }

    FlipButton { // pausada: uma fichinha na beira, para continuar quando quiser
        id: resume
        objectName: "lessonResume"
        visible: root.running && Tutorial.paused
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 14
        implicitHeight: Math.round(42 * Access.targetScale)
        icon: "play"
        iconSize: 16
        text: qsTr("Continuar a lição")
        onClicked: Tutorial.paused = false
    }
}
