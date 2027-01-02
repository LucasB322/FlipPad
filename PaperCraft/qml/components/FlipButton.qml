import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// BOTÃO FÍSICO de cartolina: tem espessura (a parede aparece embaixo e à direita) e o ícone é um recorte colado. Sob o
// ponteiro sobe um pouco; apertado, a face AFUNDA ao longo da parede e volta quando se solta; ligado (ferramenta
// escolhida, opção ativa) fica azul-claro e meio afundado. Um movimento só, sem quique: `press`.
// A interface é a do botão atual (as telas reaproveitadas usam sem mudança).
//
// ACESSIBILIDADE. Para leitores de tela e teclado: papel, nome falado, o que faz (`hint`), se está ligado e a ação de apertar.
// Quem define `active` é um botão que liga e desliga (ou escolhe): é anunciado assim. As preferências mudam a área de toque
// (maior que o botão), o nome embaixo do ícone, o destaque do escolhido e o tempo em que um segundo toque não conta.
Item {
    id: root
    property string icon: ""
    property string art: ""        // ilustração de branding/ (ex.: "ferramentas/lapis.svg") no lugar do ícone
    property string text: ""
    property bool primary: false   // azul cheio: ação principal
    property var active: undefined // true/false: ligado ou não (ferramenta/opção); undefined: um botão comum
    property bool danger: false
    property color iconColor: theme.iconInk // a cor do ícone (cada ação com a sua)
    property color faceColor: "transparent" // papel da face (transparente = o creme dos botões)
    property real iconSize: 26
    property real cornerRadius: Math.min(theme.radius, Math.min(root.width, root.height) * 0.27)
    property string label: "" // nome para leitores de tela (botões só com ícone)
    property string hint: ""  // o que faz, quando o nome não basta
    property string caption: "" // o nome embaixo do ícone, se o falado for comprido demais
    property bool opens: false  // `active` diz se o painel dele está aberto: continua sendo um botão, não uma opção ligada ou desligada
    property bool choice: false // `active` diz qual é a escolhida entre várias (as ferramentas, os modos de tocar)
    property bool silent: false // sem o som do lápis (teclas de ajuste repetidas, por exemplo)
    // espessura (px): proporcional ao botão
    property real depth: Math.max(2.5, Math.min(8, Math.round(Math.min(width, height) / 6.4)))
    readonly property real sunk: card.surface.sinkY // quanto a face desceu (o conteúdo acompanha)
    readonly property bool on: root.active === true
    property bool captions: Access.iconLabels // a área pode desligar onde o nome não cabe (timeline baixa)
    readonly property bool captioned: root.captions && root.text === "" && root.height >= 40 && root.width >= 44 && root.spokenName !== ""
    readonly property Theme theme: Theme {}
    signal clicked()

    implicitWidth: root.text !== "" ? row.implicitWidth + 28 : 52
    implicitHeight: 52
    opacity: enabled || (parent && !parent.enabled) ? 1.0 : (theme.contrast ? 0.6 : 0.42) // (desligado com a tela, atrás de um diálogo, não esmaece)
    activeFocusOnTab: true

    Accessible.role: root.active === undefined || root.opens ? Accessible.Button : (root.choice ? Accessible.RadioButton : Accessible.CheckBox)
    readonly property string spokenName: root.label !== "" ? root.label : (root.text !== "" ? root.text : (Atelier.language, Atelier.iconLabel(root.icon)))
    Accessible.name: root.spokenName
    Accessible.description: root.hint !== "" ? root.hint : (root.opens && root.on ? qsTr("Aberto") : "")
    Accessible.checkable: root.active !== undefined && !root.opens
    Accessible.checked: root.on && !root.opens
    Accessible.focusable: true
    Accessible.onPressAction: root.activate()
    Accessible.onToggleAction: root.activate()

    // um botão que diz o valor no próprio nome ("Mais quadros. Agora: 9"): quem o apertou ouve o valor novo
    onSpokenNameChanged: if (root.label !== "" && root.activeFocus && Date.now() - root.lastTap < 700) Announce.say(root.spokenName, "valor")

    property double lastTap: 0
    function activate() {
        if (!root.enabled)
            return
        const now = Date.now()
        if (Access.repeatGuard > 0 && now - root.lastTap < Access.repeatGuard)
            return // a mão tremeu: o segundo toque seguido não conta (Acessibilidade > Mobilidade)
        root.lastTap = now
        if (!root.silent)
            Sounds.play("rascunho")
        root.clicked()
    }

    Slab {
        id: card
        anchors.fill: parent
        material: "cartolina"
        color: root.primary ? root.theme.action : (root.on ? root.theme.blueSoft
               : (root.faceColor.a > 0 ? root.faceColor : root.theme.paper))
        sideColor: root.primary ? root.theme.actionWall : (root.on ? root.theme.blueWall
                   : (root.faceColor.a > 0 ? Qt.darker(root.faceColor, 1.32) : root.theme.cardWall))
        thickness: root.depth
        radius: root.cornerRadius
        elevation: area.containsMouse && !area.pressed && root.enabled ? 2 : 0
        press: area.pressed ? 1 : (root.on ? 0.42 : 0)
        accent: root.on && Access.strongOutlines ? root.theme.blueDark : "transparent"
        accentWidth: root.on && Access.strongOutlines ? 3 : 0
        Behavior on press { enabled: !gestures.reduceMotion; NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
        Row {
            id: row
            anchors.centerIn: parent
            anchors.verticalCenterOffset: root.captioned ? -root.captionSpace / 2 : 0
            spacing: 6
            ArtItem {
                visible: root.art !== ""
                anchors.verticalCenter: parent.verticalCenter
                width: root.drawn * 1.2
                height: root.drawn * 1.2
                source: root.art
            }
            FlipIcon {
                visible: root.icon !== "" && root.art === ""
                anchors.verticalCenter: parent.verticalCenter
                name: root.icon
                size: root.drawn
                color: root.primary ? "#FFFDF6" : (root.danger ? root.theme.danger : (root.on ? root.theme.blueDark : root.iconColor))
            }
            Text {
                Accessible.ignored: true // (o nome é o do botão)
                visible: root.text !== ""
                anchors.verticalCenter: parent.verticalCenter
                text: root.text
                font.pixelSize: Math.round(15 * Access.textScale)
                font.weight: Font.DemiBold
                font.underline: root.on && root.theme.contrast // não só a cor diz qual é o escolhido
                color: root.primary ? "white" : root.theme.ink
            }
        }
        Text { // "Nomes nos ícones" (Acessibilidade > Visão)
            id: caption
            Accessible.ignored: true
            visible: root.captioned
            // uma palavra só não quebra no meio: encolhe um pouco (e tudo o que tem uma linha só); duas ou mais, em até duas linhas
            readonly property bool single: text.indexOf(" ") < 0 || root.height < 50
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 2
            width: parent.width - 4
            height: caption.single ? implicitHeight : Math.round(18.5 * Access.textScale) // o lugar de duas linhas: um nome mais comprido encolhe para caber
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignBottom
            wrapMode: caption.single ? Text.NoWrap : Text.WordWrap
            fontSizeMode: caption.single ? Text.HorizontalFit : Text.Fit
            minimumPixelSize: 7
            elide: Text.ElideRight
            lineHeight: 0.86
            maximumLineCount: root.height >= 50 ? 2 : 1
            text: !root.captioned ? "" : (root.caption !== "" ? root.caption : root.spokenName)
            font.pixelSize: Math.round(10 * Access.textScale)
            font.weight: Font.DemiBold
            color: root.primary ? "white" : root.theme.ink
        }
    }
    // com o nome embaixo o ícone cede espaço; com "Controles maiores" ele cresce junto com o botão
    readonly property real captionSpace: root.captioned ? Math.round(10 * Access.textScale * (caption.lineCount > 1 ? 2.2 : 1.25)) : 0
    readonly property real drawn: root.captioned ? Math.min(root.iconSize, root.height - root.captionSpace - 12) : root.iconSize * Access.targetScale

    MouseArea {
        id: area
        anchors.fill: parent
        anchors.margins: -Access.touchMargin
        hoverEnabled: true
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.activate()
    }
}
