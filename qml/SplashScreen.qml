import QtQuick
import FlipPad 1.0

// ABERTURA "Montando o ateliê" (dez/2026): quatro estilos no acabamento de papel do vídeo de referência (cartão preto,
// folha com fibras, sombras macias na mesa de papel laranja), escolhidos em Ajustes (shell.splashStyle):
//  Brilho (o vídeo): a logo respira — a estrela balança, a orelha da folha levanta — e, no final, o canto da folha enrola,
//  um estouro de tiras de papel sai de trás do caderno e a estrela brilha. Folheando: flipbook. Capa: o caderno chega
//  fechado e a capa vira. Dobradura: triângulos de papel montam a estrela, que gira em 3D.
// A tira mostra o progresso REAL (shell.splashProgress: indeterminado enquanto a interface é montada; depois, a fração
// de miniaturas prontas). O FINAL só começa quando o aplicativo está pronto e a entrada terminou; termina na logo e a
// abertura inteira vira como uma página, revelando o Teatro. Tocar pula (assim que estiver pronto).
//
// A cena (SplashScene, C++) só move peças já pintadas: o desenho fica na GPU e a linha principal fica livre para montar
// a interface. Se a montagem falhar, um bilhete de papel mostra o erro (com "Tentar de novo" e o registro); se demorar
// muito além do normal, a abertura diz isso. "Reduzir animações" ou a abertura desligada: o último quadro da entrada,
// parado, e sai assim que estiver pronto.
Item {
    id: root
    objectName: "splashScreen"
    readonly property bool animate: shell.splashEnabled && !gestures.reduceMotion
    property real clock: 0  // segundos desde que a abertura apareceu (para quando o final começa)
    property real finale: 0 // 0..1, o final (depois de pronto)
    readonly property bool introDone: clock >= shell.splashIntro
    readonly property bool failed: shell.startupError !== ""
    // a abertura vira como uma página (eixo no alto da tela) nos últimos 38% do final
    readonly property real pageTurn: Math.max(0, Math.min(1, (finale - 0.62) / 0.38))
    readonly property Theme theme: Theme {}

    TextureItem { // a mesa de papel laranja (a mesma do Teatro: a passagem de uma para o outro é contínua)
        anchors.fill: parent
        kind: "papel"
        color: root.theme.orangePaper
        color2: root.theme.orangePaperDark
        strength: 1.2
    }

    Item {
        id: sheet
        anchors.fill: parent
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

        Text { // a legenda da tira (o texto vem da cena: o mesmo da folha de contatos da marca)
            objectName: "splashCaption"
            visible: !root.failed
            x: scene.captionRect.x
            y: scene.captionRect.y
            width: scene.captionRect.width
            horizontalAlignment: Text.AlignHCenter
            text: scene.caption
            opacity: scene.stripOpacity * 0.85
            color: root.theme.ink
            font.pixelSize: Math.max(12, Math.round(scene.captionRect.height * 0.6))
            font.bold: true
        }

        PaperCard { // demorando bem mais que o normal: diz isso, sem esconder nada (a montagem continua)
            objectName: "splashSlowNote"
            visible: shell.startupSlow && !root.failed
            anchors.horizontalCenter: parent.horizontalCenter
            y: Math.min(parent.height - height - 12, scene.captionRect.bottom + 6)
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
                text: "Está demorando mais que o normal. O ateliê continua sendo montado…"
                font.pixelSize: root.theme.textBody
                color: root.theme.ink
            }
        }
    }

    PaperCard { // o bilhete do erro: a interface não montou (o registro tem os detalhes)
        id: errorNote
        objectName: "splashErrorNote"
        property bool copied: false
        visible: root.failed
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(12, Math.min(parent.height - height - 12, scene.stageRect.bottom - 8))
        width: Math.min(parent.width - 24, 520)
        // cobre o nome e a tira (que continuaria com as bolinhas de "montando"): o bilhete é o que vale agora
        height: Math.max(errorColumn.implicitHeight + 34, scene.captionRect.bottom + 18 - scene.stageRect.bottom)
        rotation: -1.2
        color: "#FFF4C9" // bilhete amarelo, colado à mão
        edgeColor: root.theme.cutInk
        edgeWidth: 2
        radius: 12
        shadow: 3
        scale: visible ? 1 : 0.9
        Behavior on scale { enabled: root.animate; NumberAnimation { duration: 260; easing.type: Easing.OutBack } }
        Column {
            id: errorColumn
            x: 18
            y: 16
            width: parent.width - 36
            spacing: 8
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: "Não deu para montar o ateliê"
                font.pixelSize: root.theme.textTitle
                font.bold: true
                color: root.theme.ink
            }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: "A interface não carregou. Os detalhes abaixo (e o registro da abertura) mostram o motivo."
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
                spacing: 10
                FlipButton {
                    objectName: "splashRetry"
                    text: "Tentar de novo"
                    primary: true
                    onClicked: shell.retryInterface()
                }
                FlipButton {
                    objectName: "splashCopyLog"
                    text: errorNote.copied ? "Registro copiado!" : "Copiar registro"
                    onClicked: { shell.copyStartupLog(); errorNote.copied = true }
                }
            }
        }
    }

    NumberAnimation on clock { // o relógio da entrada e da espera; para quando o final começa (a cena termina a folha)
        running: root.visible && root.animate && root.finale <= 0
        from: 0
        to: 3600
        duration: 3600 * 1000
    }
    NumberAnimation on finale {
        running: root.visible && root.animate && shell.interfaceReady && root.introDone && !root.failed
        from: 0
        to: 1
        duration: shell.splashFinale * 1000
        onFinished: shell.splashFinished()
    }
    onVisibleChanged: if (visible) root.finale = 0 // mostrada de novo: o final recomeça do zero
    Timer { // sem animação: sai assim que a interface fica pronta (o AppShell espera as duas coisas)
        running: root.visible && !root.animate
        interval: 1
        onTriggered: shell.splashFinished()
    }
    TapHandler { onTapped: if (!root.failed) shell.splashFinished() } // pula assim que a interface estiver pronta
}
