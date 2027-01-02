import QtQuick
import QtQuick.Window
import FlipPad 1.0

// Janela do FlipPad (V.3): ABERTURA -> TEATRO (projetos) -> EDITOR. Quem decide a tela é o AppShell (C++); aqui só
// se monta. A interface pesada (editor + Teatro) carrega por trás da abertura, sem travar a animação.
Window {
    id: win
    visible: true
    width: 1180
    height: 720
    minimumWidth: 360
    minimumHeight: 360 // V.3: celular deitado (paisagem) também
    title: shell.screen === "editor" ? editor.projectName + (editor.modified ? " •" : "") + " — FlipPad" : "FlipPad"
    color: "#DEC59D"

    Loader {
        id: screens
        objectName: "screensLoader"
        anchors.fill: parent
        active: shell.interfaceActive // "Tentar de novo" na abertura: solta e monta outra vez
        asynchronous: shell.asyncInterface
        sourceComponent: Component {
            Item {
                // trocar de tela é pôr outra folha na mesa: a que chega assenta, inclinada para quem olha (dez/2026)
                EditorView {
                    id: editorScreen
                    objectName: "editorView"
                    anchors.fill: parent
                    visible: shell.screen === "editor"
                    onTheaterRequested: shell.showTheater()
                    transform: Rotation { id: editorPage; origin.x: win.width / 2; origin.y: 0; axis { x: 1; y: 0; z: 0 } }
                    onVisibleChanged: if (visible && !gestures.reduceMotion) editorEnter.restart()
                    ParallelAnimation {
                        id: editorEnter
                        NumberAnimation { target: editorPage; property: "angle"; from: -14; to: 0; duration: 320; easing.type: Easing.OutBack }
                        NumberAnimation { target: editorScreen; property: "opacity"; from: 0.35; to: 1; duration: 200 }
                    }
                }
                TheaterView {
                    id: theaterScreen
                    objectName: "theaterView"
                    anchors.fill: parent
                    visible: shell.screen === "teatro"
                    transform: Rotation { id: theaterPage; origin.x: win.width / 2; origin.y: 0; axis { x: 1; y: 0; z: 0 } }
                    onVisibleChanged: if (visible && !gestures.reduceMotion) theaterEnter.restart()
                    ParallelAnimation {
                        id: theaterEnter
                        NumberAnimation { target: theaterPage; property: "angle"; from: -14; to: 0; duration: 320; easing.type: Easing.OutBack }
                        NumberAnimation { target: theaterScreen; property: "opacity"; from: 0.35; to: 1; duration: 200 }
                    }
                }
            }
        }
        onLoaded: shell.interfaceLoaded()
        // a falha não fica muda (era um "Montando o ateliê…" eterno): a abertura mostra o erro e o registro guarda os detalhes
        onStatusChanged: if (status === Loader.Error) shell.interfaceFailed()
    }

    SplashScreen {
        anchors.fill: parent
        visible: shell.screen === "abertura"
        z: 10
    }

    Loader { // dez/2026: o protótipo 3D do editor (Ajustes); só existe enquanto está aberto
        objectName: "prototypeLoader"
        anchors.fill: parent
        z: 9
        active: shell.screen === "prototipo"
        source: "Prototipo3D.qml"
        onLoaded: item.closeRequested.connect(shell.closePrototype)
    }

    PaperCard { // aviso curto do aplicativo (ex.: "Projeto criado"): um bilhete que sobe, assenta e some sozinho
        id: shellNotice
        objectName: "shellNotice"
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
    PaperMotion { target: shellNotice; open: shell.notice !== "" && shell.screen !== "abertura"; from: "bottom"; tilt: -1.8; foldOnClose: false }
}
