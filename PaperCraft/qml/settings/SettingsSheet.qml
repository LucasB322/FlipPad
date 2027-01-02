import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// As Configurações por cima do Teatro (a engrenagem do cabeçalho): uma peça de papelão que desce sobre a mesa e volta para cima.
// Só existe depois da primeira vez que abre. No editor, as mesmas Configurações são uma janela dele (SettingsPanel).
Item {
    id: root
    property bool open: false
    property bool made: false
    property string inputTab: "" // gestos ou atalhos, por cima do fichário
    readonly property Theme theme: Theme {}
    signal lessonStarted()

    function show(page, what) {
        root.made = true
        if (page && loader.item)
            loader.item.book.show(page, what || "")
        root.open = true
        loader.item.book.forceActiveFocus()
        Announce.say(qsTr("Configurações: abertas"))
    }
    function close() {
        if (root.inputTab !== "") {
            keymap.cancelRecording()
            root.inputTab = ""
            return
        }
        root.open = false
        Announce.say(qsTr("Configurações: fechadas"))
    }
    Shortcut { sequences: ["Escape", "Back"]; enabled: root.open && keymap.recording === ""; onActivated: root.close() }

    MouseArea { // a mesa escurece um pouco; tocar fora fecha
        anchors.fill: parent
        visible: opacity > 0.01
        opacity: root.open ? 1 : 0
        Behavior on opacity { enabled: !gestures.reduceMotion; NumberAnimation { duration: 180 } }
        enabled: root.open // fechando, o fundo ainda some aos poucos, mas os toques já são da tela de trás
        hoverEnabled: true
        onClicked: root.close()
        onWheel: (wheel) => wheel.accepted = true
        Rectangle { anchors.fill: parent; color: "#66301C08" }
    }
    Loader {
        id: loader
        active: root.made
        anchors.centerIn: parent
        width: Math.min(820, root.width - (root.width < 560 ? 12 : 32))
        height: Math.min(640, root.height - (root.height < 480 ? 12 : 32))
        visible: false
        sourceComponent: Component {
            Item {
                id: piece
                objectName: "settingsPiece"
                property alias book: book
                property bool keyboardScope: true
                Accessible.role: Accessible.Dialog
                Accessible.name: qsTr("Configurações")
                Slab { // a capa do fichário
                    anchors.fill: parent
                    material: "papelao"
                    color: root.theme.kraft
                    sideColor: root.theme.kraftWall
                    thickness: 10
                    radius: 16
                    elevation: 14
                    roughness: 1
                }
                SettingsBook {
                    id: book
                    objectName: "settingsBook"
                    anchors.fill: parent
                    anchors.margins: root.width < 560 ? 9 : 14
                    anchors.bottomMargin: (root.width < 560 ? 9 : 14) + 9
                    enabled: root.inputTab === ""
                    onCloseRequested: root.close()
                    onInputRequested: (tab) => root.inputTab = tab
                    onLessonStarted: root.open = false
                }
                Item { // gestos e atalhos: a mesma tela do editor, sobre a folha
                    id: inputPiece
                    property bool keyboardScope: true
                    anchors.fill: parent
                    anchors.margins: 8
                    Loader {
                        anchors.fill: parent
                        active: inputPiece.visible
                        sourceComponent: Component { InputPanel { objectName: "settingsInput"; tab: root.inputTab || "gestures"; onCloseRequested: root.inputTab = "" } }
                    }
                }
                PaperMotion { target: inputPiece; open: root.inputTab !== ""; from: "bottom" }
            }
        }
    }
    PaperMotion { target: loader; open: root.open; from: "top"; distance: 26 }
}
