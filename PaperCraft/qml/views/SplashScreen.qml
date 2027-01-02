import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// ABERTURA. Duas famílias, escolhidas em Ajustes:
//
//  Maquete (de fábrica, dez/2026): o FlipPad é montado na mesa, peça por peça, como uma maquete de papelão — em 3D de
//  verdade (Diorama, C++). A régua na frente da placa mostra o progresso REAL; pronta a interface, a estrela comemora e a
//  maquete é guardada no cabeçalho do Teatro, que já estava na mesa, embaixo dela.
//
//  De folha (as da versão anterior): Brilho, Folheando, Capa e Dobradura, sem mudança (SplashScene).
//
// O que não muda: a interface é montada por trás e a abertura nunca a segura. O final só começa quando o aplicativo está
// pronto; tocar pula (assim que estiver pronto); se a montagem falhar, um bilhete mostra o erro, com "Tentar de novo" e o
// registro; se demorar muito além do normal, a abertura diz isso. "Reduzir animações" ou a abertura desligada: a cena
// pronta, parada, e sai assim que der.
Item {
    id: root
    objectName: "splashScreen"
    readonly property bool animate: shell.splashEnabled && !gestures.reduceMotion && !held
    property bool held: false // ferramentas de captura: a cena fica parada no instante pedido
    readonly property bool maquette: CraftPrefs.maquette
    property Item theater: null // a tela que está embaixo (quando já foi montada)
    property real zoom: 1       // a ampliação das telas (a abertura não é ampliada; o lugar da logo, sim)
    // a maquete leva ao Teatro e ele já existe: pode ficar pronto embaixo dela, sem nenhum toque passar
    readonly property bool uncovers: maquette && animate && shell.interfaceReady && shell.splashLeadsTo === "teatro" && theater !== null
    readonly property bool leaving: uncovers && model.leaving
    readonly property bool failed: shell.startupError !== ""
    readonly property rect stageRect: maquette ? model.stageRect : scene.stageRect
    readonly property rect captionRect: maquette ? model.captionRect : scene.captionRect
    readonly property Theme theme: Theme {}

    // as aberturas de folha
    property real clock: 0  // segundos desde que a abertura apareceu (para quando o final começa)
    property real finale: 0 // 0..1, o final (depois de pronto)
    readonly property bool introDone: clock >= shell.splashIntro
    // a abertura vira como uma página (eixo no alto da tela) nos últimos 38% do final
    readonly property real pageTurn: maquette ? 0 : Math.max(0, Math.min(1, (finale - 0.62) / 0.38))

    MouseArea { // nada passa para a tela que está embaixo; tocar pula assim que a interface estiver pronta
        objectName: "splashTouch"
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onClicked: if (!root.failed) shell.splashFinished()
        onWheel: (wheel) => { wheel.accepted = true }
    }

    TextureItem { // a mesa de papel laranja (a mesma do Teatro: a passagem de uma para o outro é contínua)
        objectName: "splashTable"
        anchors.fill: parent
        visible: !root.leaving
        kind: "papel"
        color: root.theme.orangePaper
        color2: root.theme.orangePaperDark
        strength: Access.flat ? 0 : 1.2
    }

    Diorama { // a maquete
        id: model
        objectName: "splashModel"
        anchors.fill: parent
        visible: root.visible && root.maquette
        progress: shell.splashProgress
        ready: shell.interfaceReady && !root.failed
        running: root.visible && root.maquette && root.animate
        logo: root.landing()
        logoNamed: root.theater !== null ? root.theater.wide : root.width >= 760
        onFinished: shell.splashFinished()
    }
    // onde ela pousa: na logo do cabeçalho do Teatro; indo para outra tela, sai pelo canto da mesa
    function landing() {
        if (shell.splashLeadsTo !== "teatro")
            return Qt.rect(-110, -110, 60, 60)
        if (theater === null || root.width <= 0)
            return Qt.rect(0, 0, 0, 0) // o lugar de sempre (o Diorama sabe qual é)
        const l = theater.logoItem
        const at = l.mapToItem(theater, 0, 0) // (as medidas dentro do Teatro: a chegada dele não conta)
        return Qt.rect(at.x * root.zoom, at.y * root.zoom, l.width * root.zoom, l.height * root.zoom)
    }

    Item {
        id: sheet
        anchors.fill: parent
        visible: !root.maquette
        opacity: 1 - root.pageTurn * root.pageTurn
        transform: Rotation {
            origin.x: sheet.width / 2
            origin.y: 0
            axis { x: 1; y: 0; z: 0 }
            angle: 82 * root.pageTurn * root.pageTurn // a borda de baixo sobe na direção de quem olha
        }
        SplashScene {
            id: scene
            objectName: "splashScene"
            anchors.fill: parent
            progress: shell.splashProgress
            style: shell.splashStyle
            time: root.animate ? root.clock : shell.splashIntro
            finale: root.animate ? root.finale : 0
        }
    }

    Text { // a legenda do progresso (o texto vem da cena)
        objectName: "splashCaption"
        visible: !root.failed && opacity > 0
        x: root.captionRect.x
        y: root.captionRect.y
        width: root.captionRect.width
        horizontalAlignment: Text.AlignHCenter
        text: root.maquette ? model.caption : scene.caption
        opacity: root.maquette ? (model.finale > 0.5 ? 0 : model.captionOpacity * 0.9)
                               : scene.stripOpacity * 0.85 * sheet.opacity
        color: root.theme.ink
        font.pixelSize: Math.max(12, Math.round(root.captionRect.height * 0.6))
        font.bold: true
    }

    CraftCard { // demorando bem mais que o normal: diz isso, sem esconder nada (a montagem continua)
        objectName: "splashSlowNote"
        visible: shell.startupSlow && !root.failed
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.min(parent.height - height - 12, root.captionRect.y + root.captionRect.height + 6)
        width: Math.min(parent.width - 32, slowText.implicitWidth + 36)
        height: slowText.implicitHeight + 22
        rotation: -1.5
        color: root.theme.cream
        edgeColor: root.theme.cutInk
        edgeWidth: 1.6
        radius: 10
        shadow: 2
        Text {
            id: slowText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, root.width - 64)
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("Está demorando mais que o normal. O ateliê continua sendo montado…")
            font.pixelSize: root.theme.textBody
            color: root.theme.ink
        }
    }

    CraftCard { // o bilhete do erro: a interface não montou (o registro tem os detalhes)
        id: errorNote
        objectName: "splashErrorNote"
        property bool copied: false
        // cobre a régua (ou a tira), que continuaria com as bolinhas de "montando": o bilhete é o que vale agora
        readonly property real from: root.maquette ? root.stageRect.y + root.stageRect.height * 0.60
                                                   : root.stageRect.y + root.stageRect.height - 8
        visible: root.failed
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(12, Math.min(parent.height - height - 12, from))
        width: Math.min(parent.width - 24, 520)
        height: Math.max(errorColumn.implicitHeight + 34, root.captionRect.y + root.captionRect.height + 10 - from)
        rotation: -1.2
        color: "#FFF4C9" // bilhete amarelo, colado à mão
        edgeColor: root.theme.cutInk
        edgeWidth: 2
        radius: 12
        shadow: 3
        scale: visible ? 1 : 0.9
        Behavior on scale { enabled: root.animate; NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
        Column {
            id: errorColumn
            x: 18
            y: 16
            width: parent.width - 36
            spacing: Math.round(8 * Access.gap)
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("Não deu para montar o ateliê")
                font.pixelSize: root.theme.textTitle
                font.bold: true
                color: root.theme.ink
            }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("A interface não carregou. Os detalhes abaixo (e o registro da abertura) mostram o motivo.")
                font.pixelSize: root.theme.textBody
                color: root.theme.inkSoft
            }
            Text {
                objectName: "splashErrorText"
                width: parent.width
                wrapMode: Text.WrapAnywhere
                maximumLineCount: 8
                elide: Text.ElideRight
                text: shell.startupError
                font.pixelSize: root.theme.textCaption
                font.family: "monospace"
                color: root.theme.ink
            }
            Flow {
                width: parent.width
                spacing: Math.round(10 * Access.gap)
                FlipButton {
                    objectName: "splashRetry"
                    text: qsTr("Tentar de novo")
                    primary: true
                    onClicked: shell.retryInterface()
                }
                FlipButton {
                    objectName: "splashCopyLog"
                    text: errorNote.copied ? qsTr("Registro copiado!") : qsTr("Copiar registro")
                    onClicked: { shell.copyStartupLog(); errorNote.copied = true }
                }
            }
        }
    }

    NumberAnimation on clock { // de folha: o relógio da entrada e da espera; para quando o final começa (a cena termina a folha)
        running: root.visible && root.animate && !root.maquette && root.finale <= 0
        from: 0
        to: 3600
        duration: 3600 * 1000
    }
    NumberAnimation on finale {
        running: root.visible && root.animate && !root.maquette && shell.interfaceReady && root.introDone && !root.failed
        from: 0
        to: 1
        duration: shell.splashFinale * 1000
        onFinished: shell.splashFinished()
    }
    onVisibleChanged: if (visible) { root.finale = 0; root.begin() } // mostrada de novo: recomeça do zero
    Component.onCompleted: if (visible) root.begin()
    function begin() {
        errorNote.copied = false
        model.restart()
        if (!root.animate)
            model.time = model.assembledAt // a maquete pronta, parada
    }
    Timer { // sem animação: sai assim que a interface fica pronta (o AppShell espera as duas coisas)
        running: root.visible && !root.animate && !root.held
        interval: 1
        onTriggered: shell.splashFinished()
    }
}
