import QtQuick
import FlipPad 1.0

// Botão do FlipPad: um cartãozinho de papel recortado à mão (ateliê, V.3 redesign). Ao pressionar, "quica" (animação
// elástica), no espírito lúdico do Flipnote. `art` troca o ícone por uma ilustração da marca (lápis, borracha...).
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
    property real iconSize: 26
    property real cornerRadius: theme.radius
    property string label: "" // nome para leitores de tela (botões só com ícone)
    
    readonly property Theme theme: Theme {}
    signal clicked()

    implicitWidth: root.text !== "" ? row.implicitWidth + 28 : 52
    implicitHeight: 52
    opacity: enabled ? 1.0 : 0.4
    // papel na mão (dez/2026): ao apontar (computador) o cartão levanta (a sombra cresce, sem mudar de tamanho: nada
    // sai do painel que o recorta); ao tocar, amassa e quica; ao ligar (ferramenta escolhida, aba trocada) leva um
    // "carimbo": balança e assenta
    scale: area.pressed ? 0.88 : 1.0
    Behavior on scale { enabled: !gestures.reduceMotion; NumberAnimation { duration: 200; easing.type: Easing.OutBack; easing.overshoot: 3.0 } }
    onActiveChanged: if (active && !gestures.reduceMotion && visible) stamp.restart()
    SequentialAnimation {
        id: stamp
        NumberAnimation { target: root; property: "rotation"; to: -5; duration: 70; easing.type: Easing.OutQuad }
        NumberAnimation { target: root; property: "rotation"; to: 3; duration: 90; easing.type: Easing.InOutQuad }
        NumberAnimation { target: root; property: "rotation"; to: 0; duration: 140; easing.type: Easing.OutBack }
    }

    Accessible.role: Accessible.Button
    readonly property string spokenName: root.label !== "" ? root.label : (root.text !== "" ? root.text : Atelier.iconLabel(root.icon))
    Accessible.name: root.spokenName
    Accessible.checkable: false
    Accessible.onPressAction: if (root.enabled) root.clicked()

    PaperCard {
        anchors.fill: parent
        radius: root.cornerRadius
        seedKey: root.objectName !== "" ? root.objectName : root.icon + root.text
        color: root.primary ? root.theme.action : (root.active ? root.theme.blueSoft : root.theme.paper)
        edgeColor: root.primary ? root.theme.actionEdge : (root.active ? root.theme.blue : root.theme.panelEdge)
        edgeWidth: root.primary || root.active ? 2.2 : 1.6
        wobble: 0.7
        shadow: area.pressed ? 0 : (area.containsMouse && root.enabled ? 2.6 : 1.6)
    }
    Row {
        id: row
        anchors.centerIn: parent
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
            color: root.primary ? "white" : (root.danger ? root.theme.danger : (root.active ? root.theme.blueDark : root.theme.ink))
        }
        Text {
            visible: root.text !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            font.pixelSize: 15
            font.bold: true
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
