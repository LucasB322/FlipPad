import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// IDIOMA: dez fichas, cada uma escrita no próprio idioma (quem abriu no idioma errado reconhece o seu). A troca vale na hora. O
// idioma do aparelho só é oferecido: o aplicativo nunca troca sozinho.
Column {
    id: root
    readonly property Theme theme: Theme {}
    spacing: Math.round(10 * Access.gap)
    readonly property var offered: Language.languages.find((l) => l.code === Language.deviceLanguage && l.code !== Language.current) || null
    readonly property var names: ({ // o nome de cada um no idioma atual
        "pt_BR": qsTr("Português"), "en": qsTr("Inglês"), "es": qsTr("Espanhol"), "fr": qsTr("Francês"), "de": qsTr("Alemão"),
        "it": qsTr("Italiano"), "ja": qsTr("Japonês"), "ko": qsTr("Coreano"), "zh_CN": qsTr("Chinês simplificado"), "ru": qsTr("Russo") })

    Text {
        width: parent.width
        wrapMode: Text.Wrap
        text: qsTr("Escolha o idioma do FlipPad. A troca vale na hora, em todas as telas, e seus projetos não mudam.")
        font.pixelSize: root.theme.textBody
        color: root.theme.inkSoft
    }
    SectionCard { // o idioma do aparelho, se for outro dos dez
        visible: root.offered !== null
        Item {
            width: parent.width
            height: Math.max(deviceText.implicitHeight, deviceButton.height) + 4
            Text {
                id: deviceText
                anchors.left: parent.left
                anchors.leftMargin: 4
                anchors.right: deviceButton.left
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                wrapMode: Text.Wrap
                text: qsTr("Este aparelho usa outro idioma:") + " " + (root.offered ? root.offered.name : "")
                font.pixelSize: root.theme.textBody
                color: root.theme.ink
            }
            FlipButton {
                id: deviceButton
                objectName: "useDeviceLanguage"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                implicitHeight: Math.round(40 * Access.targetScale)
                primary: true
                text: root.offered ? root.offered.name : ""
                label: qsTr("Usar o idioma do aparelho: %1").arg(text)
                onClicked: Language.current = Language.deviceLanguage
            }
        }
    }
    Grid {
        id: grid
        width: parent.width
        columns: width >= 330 * Math.min(1.4, Access.textScale) ? 2 : 1
        columnSpacing: Math.round(10 * Access.gap)
        rowSpacing: Math.round(10 * Access.gap)
        Repeater {
            model: Language.languages
            Item {
                id: card
                required property var modelData
                readonly property bool current: Language.current === modelData.code
                objectName: "language_" + modelData.code
                width: (grid.width - (grid.columns - 1) * grid.columnSpacing) / grid.columns
                height: Math.round(Math.max(58 * Access.targetScale, words.implicitHeight + 18))
                activeFocusOnTab: true
                Accessible.role: Accessible.RadioButton
                Accessible.name: modelData.name + ", " + root.names[modelData.code]
                Accessible.checkable: true
                Accessible.checked: current
                Accessible.focusable: true
                Accessible.onPressAction: card.choose()
                function choose() {
                    Sounds.play("rascunho")
                    Language.current = card.modelData.code
                }
                Slab {
                    anchors.fill: parent
                    color: card.current ? root.theme.blueSoft : root.theme.paper
                    sideColor: card.current ? root.theme.blueWall : root.theme.cardWall
                    accent: card.current ? root.theme.actionWall : "transparent"
                    accentWidth: card.current ? (Access.strongOutlines ? 3 : 1.8) : 0
                    thickness: 5
                    radius: 11
                    elevation: area.containsMouse && !area.pressed ? 2 : 0
                    press: area.pressed ? 1 : (card.current ? 0.4 : 0)
                    Behavior on press { enabled: !gestures.reduceMotion; NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
                    Column {
                        id: words
                        x: 14
                        width: parent.width - 28 - (seal.visible ? 24 : 0)
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 1
                        Text { Accessible.ignored: true; width: parent.width; text: card.modelData.name; wrapMode: Text.Wrap; font.pixelSize: root.theme.textSubtitle; font.bold: true; color: root.theme.ink }
                        Text { Accessible.ignored: true; width: parent.width; text: card.modelData.greeting; wrapMode: Text.Wrap; font.pixelSize: root.theme.textTool; color: root.theme.inkSoft }
                    }
                    FlipIcon { id: seal; visible: card.current; anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter; name: "check"; size: 20; color: root.theme.blueDark }
                }
                MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: card.choose() }
            }
        }
    }
}
