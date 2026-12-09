import QtQuick
import QtQuick.Window
import FlipPad 1.0

// Janela do FlipPad 3D (V.3): ABERTURA -> TEATRO (projetos) -> EDITOR. Quem decide a tela é o AppShell (C++); aqui só
// se monta. A interface pesada (editor + Teatro) carrega por trás da abertura, sem travar a animação.
Window {
    id: win
    visible: true
    width: 1180
    height: 720
    minimumWidth: 360
    minimumHeight: 360 // V.3: celular deitado (paisagem) também
    title: shell.screen === "editor" ? editor.projectName + (editor.modified ? " •" : "") + " — FlipPad 3D" : "FlipPad 3D"
    color: "#DEC59D"

    Loader {
        id: screens
        objectName: "screensLoader"
        anchors.fill: parent
        asynchronous: shell.asyncInterface
        sourceComponent: Component {
            Item {
                EditorView {
                    objectName: "editorView"
                    anchors.fill: parent
                    visible: shell.screen === "editor"
                    onTheaterRequested: shell.showTheater()
                }
                TheaterView {
                    objectName: "theaterView"
                    anchors.fill: parent
                    visible: shell.screen === "teatro"
                }
            }
        }
        onLoaded: shell.interfaceLoaded()
    }

    SplashScreen {
        anchors.fill: parent
        visible: shell.screen === "abertura"
        z: 10
    }

    PaperCard { // aviso curto do aplicativo (ex.: "Projeto criado"): some sozinho
        objectName: "shellNotice"
        visible: shell.notice !== "" && shell.screen !== "abertura"
        z: 20
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 18
        width: Math.min(parent.width - 32, shellNoticeText.implicitWidth + 40)
        height: shellNoticeText.implicitHeight + 26
        color: "#2A2F45"
        edgeColor: "#2A2F45"
        radius: 14
        Text {
            id: shellNoticeText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, win.width - 72)
            text: shell.notice
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: 14
            font.bold: true
            color: "#FFF9EC"
        }
        Timer { running: parent.visible; interval: 3200; onTriggered: shell.clearNotice() }
        TapHandler { onTapped: shell.clearNotice() }
    }
}
