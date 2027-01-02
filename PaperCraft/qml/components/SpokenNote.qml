import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// O desenho (ou a timeline, ou a ferramenta) em palavras: o que o leitor de tela diz com F2, F3 e F4, escrito num bilhete para quem
// prefere ler. Fica até ser fechado, ou até se abrir uma janela.
Item {
    id: root
    property string text: ""
    property string shown: ""
    property bool behind: false // há uma janela aberta: com um leitor de tela, Esc é dela (quem não vê o bilhete não espera fechá-lo antes)
    onBehindChanged: if (behind) root.text = ""
    readonly property Theme theme: Theme {}
    function show(what) {
        root.text = what
        root.shown = what
        Announce.sayNow(what)
    }
    anchors.fill: parent
    Shortcut { sequence: "Escape"; enabled: root.text !== "" && !(root.behind && Access.readerActive); onActivated: root.text = "" }
    Item {
        id: card
        objectName: "spokenNote"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 20
        width: Math.min(root.width - 28, 560)
        height: Math.min(root.height * 0.5, words.implicitHeight + 34)
        Accessible.role: Accessible.StaticText
        Accessible.name: root.shown
        Slab { anchors.fill: parent; color: root.theme.paper; sideColor: root.theme.cardWall; thickness: 6; radius: 13; elevation: 8; accent: root.theme.contrast ? root.theme.ink : "transparent"; accentWidth: root.theme.contrast ? 2 : 0 }
        Flickable {
            x: 16
            y: 12
            width: parent.width - 32 - shut.width - 8
            height: parent.height - 26
            clip: true
            contentHeight: words.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            Text { id: words; width: parent.width; wrapMode: Text.Wrap; text: root.shown; font.pixelSize: root.theme.textSubtitle; lineHeight: 1.12; color: root.theme.ink }
        }
        FlipButton { id: shut; objectName: "spokenNoteClose"; anchors.right: parent.right; anchors.rightMargin: 12; y: 10; implicitWidth: Math.round(38 * Access.targetScale); implicitHeight: Math.round(36 * Access.targetScale); iconSize: 16; icon: "close"; label: qsTr("Fechar"); onClicked: root.text = "" }
    }
    PaperMotion { target: card; open: root.text !== ""; from: "bottom" }
}
