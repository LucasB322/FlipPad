import QtQuick
import FlipPad 1.0

// Botão do FlipPad: uma PEÇA de papel grosso (as imagens de referência, dez/2026): face creme com luz em cima, a
// espessura embaixo e sombra macia — sem contorno de tinta. Ao apertar, a face AFUNDA na espessura (o texto e o ícone
// descem junto) e volta; ligado (ferramenta escolhida, opção ativa) fica azul-claro, levemente afundado, com o fio azul.
// `primary` = azul cheio (ação principal). `iconColor` dá a cor de cada ação (pasta âmbar, salvar azul...), como nas
// referências; `faceColor` troca o papel da face (ex.: o cadeado bege). `art` troca o ícone por uma ilustração da marca.
// Acessibilidade (V.3 fase 6): papel "botão", nome falado (`label`, o texto ou o nome do ícone em português) e ação de
// pressionar para leitores de tela; "reduzir animações" (preferências) desliga o quique.
Item {
    id: root
    property string icon: ""
    property string art: ""        // ilustração de branding/ (ex.: "ferramentas/lapis.svg") no lugar do ícone
    property string text: ""
    property bool primary: false   // azul cheio: ação principal
    property bool active: false    // ligado (ferramenta/opção selecionada)
    property bool danger: false
    property color iconColor: theme.iconInk // a cor do ícone (cada ação com a sua)
    property color faceColor: "transparent" // papel da face (transparente = o creme dos botões)
    property real iconSize: 26
    property real cornerRadius: theme.radius
    property string label: "" // nome para leitores de tela (botões só com ícone)
    property bool opens: false // `active` diz se o painel deste botão está aberto (a versão PaperCraft o anuncia como botão)
    property bool choice: false // `active` diz qual é a escolhida entre várias (a versão PaperCraft a anuncia como escolha, não como liga e desliga)
    // espessura do papelão (px): proporcional ao botão (os pequenos são mais finos)
    property real depth: Math.max(2, Math.min(4, Math.round(Math.min(width, height) / 13)))
    readonly property real sunk: card.press * depth // quanto a face desceu (o conteúdo acompanha)
    
    readonly property Theme theme: Theme {}
    signal clicked()

    implicitWidth: root.text !== "" ? row.implicitWidth + 28 : 52
    implicitHeight: 52
    opacity: enabled || (parent && !parent.enabled) ? 1.0 : 0.4 // (desligado junto com a tela, atrás de um diálogo, não esmaece)
    // ao ligar (ferramenta escolhida) a peça ENCAIXA: desce um pouco além e assenta no lugar (sem girar)
    onActiveChanged: if (active && !gestures.reduceMotion && visible) snap.restart()
    SequentialAnimation {
        id: snap
        NumberAnimation { target: card; property: "press"; to: 0.9; duration: 60; easing.type: Easing.OutQuad }
        NumberAnimation { target: card; property: "press"; to: 0.35; duration: 150; easing.type: Easing.OutCubic }
    }

    Accessible.role: Accessible.Button
    readonly property string spokenName: root.label !== "" ? root.label : (root.text !== "" ? root.text : (Atelier.language, Atelier.iconLabel(root.icon)))
    Accessible.name: root.spokenName
    Accessible.checkable: false
    Accessible.onPressAction: if (root.enabled) root.clicked()

    PaperCard {
        id: card
        anchors.fill: parent
        radius: root.cornerRadius
        seedKey: root.objectName !== "" ? root.objectName : root.icon + root.text
        color: root.primary ? root.theme.action : (root.active ? root.theme.blueSoft
               : (root.faceColor.a > 0 ? root.faceColor : root.theme.paper))
        edgeColor: root.primary ? root.theme.actionEdge : (root.active ? root.theme.blue : root.theme.panelEdge)
        edgeWidth: root.active ? 1.8 : 1.0
        wobble: 0
        thickness: root.depth
        highlight: !area.pressed
        // apertado: a face desce até o fundo; ligado: fica levemente afundada; apontado (computador): a sombra cresce
        press: area.pressed ? 1 : (root.active ? 0.35 : 0)
        Behavior on press { enabled: !gestures.reduceMotion && !snap.running; NumberAnimation { duration: area.pressed ? 50 : 150; easing.type: Easing.OutCubic } }
        shadow: area.pressed ? 0.8 : (area.containsMouse && root.enabled ? 3 : 2)
    }
    Row {
        id: row
        anchors.centerIn: parent
        // o conteúdo fica no centro da FACE (acima da espessura) e desce com ela (um Translate: mexer nele não refaz âncoras)
        transform: Translate { y: root.sunk - (root.depth + card.shadow) / 2 }
        spacing: 6
        ArtItem {
            visible: root.art !== ""
            anchors.verticalCenter: parent.verticalCenter
            width: root.iconSize * 1.25
            height: root.iconSize * 1.25
            source: root.art
        }
        FlipIcon {
            visible: root.icon !== "" && root.art === ""
            anchors.verticalCenter: parent.verticalCenter
            name: root.icon
            size: root.iconSize
            color: root.primary ? "white" : (root.danger ? root.theme.danger : (root.active ? root.theme.blueDark : root.iconColor))
        }
        Text {
            visible: root.text !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            font.pixelSize: 15
            font.weight: Font.DemiBold
            color: root.primary ? "white" : root.theme.ink
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.clicked()
    }
}
