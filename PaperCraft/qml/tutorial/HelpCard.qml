import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// A ajuda contextual: um cartão de papel perto do "?" que foi tocado, com o essencial da área, três dicas e o caminho para o capítulo
// inteiro. Não segura nada: o editor continua funcionando com ele aberto, e um toque fora (ou Esc) o fecha.
Item {
    id: root
    anchors.fill: parent
    readonly property Theme theme: Theme {}
    readonly property var info: loader.item && root.topic !== "" ? loader.item.help[root.topic] || null : null
    property string topic: "" // continua com o último enquanto o cartão se fecha
    property rect from: Qt.rect(0, 0, 0, 0)
    readonly property bool open: Tutorial.helpTopic !== ""
    Loader { id: loader; active: false; sourceComponent: Component { TutorialBook {} } }
    Connections {
        target: Tutorial
        function onHelpChanged() {
            if (Tutorial.helpTopic === "")
                return
            loader.active = true
            root.topic = Tutorial.helpTopic
            const item = Tutorial.helpItem
            const at = item ? item.mapToItem(root, 0, 0) : Qt.point(root.width / 2, root.height * 0.3)
            root.from = Qt.rect(at.x, at.y, item ? item.width : 0, item ? item.height : 0)
            if (root.info)
                Announce.sayNow(root.info.title + ". " + root.info.text + " " + root.info.tips.join(" "))
        }
    }
    Shortcut { sequence: "Escape"; enabled: root.open; onActivated: Tutorial.closeHelp() }
    Connections { // um toque fora fecha, sem segurar o toque: um traço que começa com a ajuda aberta sai inteiro
        target: Guide
        enabled: root.open
        function onPointerPressed(x, y) {
            const p = card.mapFromItem(null, x, y)
            if (!card.contains(p))
                Qt.callLater(Tutorial.closeHelp)
        }
    }

    Item {
        id: card
        objectName: "helpCard"
        width: Math.min(root.width - 20, Math.round(290 * (0.5 + 0.5 * Access.textScale)))
        height: words.implicitHeight + 34
        // de um lado do botão, sem cobri-lo, sempre dentro da tela
        x: Math.max(10, Math.min(root.width - width - 10, root.from.x + root.from.width / 2 - width / 2))
        y: root.from.y + root.from.height + 8 + height <= root.height - 8 ? root.from.y + root.from.height + 8 : Math.max(8, root.from.y - height - 8)
        Accessible.role: Accessible.Grouping
        Accessible.name: root.info ? root.info.title : ""
        Slab { anchors.fill: parent; color: root.theme.paper; sideColor: root.theme.cardWall; thickness: 6; radius: 13; elevation: 8; accent: root.theme.contrast ? root.theme.ink : "transparent"; accentWidth: root.theme.contrast ? 2 : 0 }
        Column {
            id: words
            x: 15
            y: 12
            width: parent.width - 30
            spacing: 7
            Item {
                width: parent.width
                height: Math.max(title.implicitHeight, shut.height)
                Text { id: title; width: parent.width - shut.width - 8; anchors.verticalCenter: parent.verticalCenter; wrapMode: Text.Wrap; text: root.info ? root.info.title : ""; font.pixelSize: root.theme.textSubtitle; font.bold: true; color: root.theme.ink; Accessible.role: Accessible.Heading; Accessible.name: text }
                FlipButton { id: shut; objectName: "helpClose"; anchors.right: parent.right; implicitWidth: Math.round(32 * Access.targetScale); implicitHeight: Math.round(30 * Access.targetScale); iconSize: 14; icon: "close"; label: qsTr("Fechar a ajuda"); onClicked: Tutorial.closeHelp() }
            }
            Text { objectName: "helpText"; width: parent.width; wrapMode: Text.Wrap; text: root.info ? root.info.text : ""; font.pixelSize: root.theme.textBody; color: root.theme.ink; Accessible.role: Accessible.StaticText; Accessible.name: text }
            Repeater {
                model: root.info ? root.info.tips : []
                Item {
                    required property string modelData
                    width: words.width
                    height: tip.implicitHeight
                    Rectangle { x: 2; y: 5 * Access.textScale; width: 6; height: 6; radius: 3; color: root.theme.orange }
                    Text { id: tip; x: 16; width: parent.width - 16; wrapMode: Text.Wrap; text: parent.modelData; font.pixelSize: root.theme.textTool; color: root.theme.inkSoft; Accessible.role: Accessible.StaticText; Accessible.name: text }
                }
            }
            FlipButton {
                objectName: "helpMore"
                implicitHeight: Math.round(38 * Access.targetScale)
                icon: "book"
                iconSize: 17
                text: qsTr("Ver no Tutorial")
                onClicked: Tutorial.openChapter(root.info.chapter)
            }
        }
    }
    PaperMotion { target: card; open: root.open && root.info !== null; from: "top"; distance: 10 }
}
