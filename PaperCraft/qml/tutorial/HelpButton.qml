import QtQuick
import PaperCraft 1.0

// O "?" de uma área do editor: um botãozinho redondo de papel que abre a explicação curta dela (HelpCard). Some com "Botões de ajuda"
// desligado (Configurações > Acessibilidade > Geral). F1 abre a mesma ajuda pelo teclado.
FlipButton {
    id: root
    property string topic: ""
    readonly property bool keyboardAside: true // ao entrar numa área pelo teclado, o foco começa no que vem depois dele
    objectName: "help_" + topic
    visible: Access.helpButtons
    implicitWidth: Math.round(28 * Access.targetScale)
    implicitHeight: Math.round(27 * Access.targetScale)
    cornerRadius: height / 2
    icon: "help"
    iconSize: 15
    label: qsTr("Ajuda desta área")
    opens: true
    active: Tutorial.helpTopic === topic
    onClicked: Tutorial.showHelp(topic, root)
}
