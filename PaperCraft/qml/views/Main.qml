import QtQuick
import QtQuick.Window
import FlipPad 1.0
import PaperCraft 1.0

// Janela do FlipPad, versão PAPERCRAFT: ABERTURA -> TEATRO (projetos) -> EDITOR. Quem decide a tela é o AppShell (C++),
// o mesmo da versão atual; aqui só se monta. A interface pesada (editor + Teatro) carrega por trás da abertura. A abertura 3D
// acontece em cima da mesa do Teatro: pronta a interface, ele já fica embaixo dela (coberto), e a maquete, ao ser guardada
// no cabeçalho, o descobre.
// Trocar de tela é uma passagem curta (sem giro nem quique); na primeira entrada no editor, no lugar dela acontece a
// montagem do ateliê (EditorView).
//
// Tudo menos a abertura fica dentro de `room`, que é ampliada inteira por "Tamanho da interface" (Configurações >
// Acessibilidade): as telas veem uma janela menor e se arrumam como já fazem no celular.
Window {
    id: win
    visible: true
    width: 1180
    height: 720
    minimumWidth: 360
    minimumHeight: 360 // V.3: celular deitado (paisagem) também
    title: shell.screen === "editor" ? editor.projectName + (editor.modified ? " •" : "") + " — FlipPad" : "FlipPad"
    color: theme.table
    // a ampliação pedida, até onde as telas ainda cabem (elas precisam de uns 330 px de cada lado)
    readonly property real zoom: Math.max(1, Math.min(Access.uiScale, win.width / 330, win.height / 330))
    onZoomChanged: Access.scale = win.zoom
    Component.onCompleted: { Access.scale = win.zoom; Guide.watch(room) }

    TextureItem { // a mesa, enquanto o Teatro chega: por baixo dele há a mesma folha, não a cor da janela
        objectName: "arrivalTable"
        anchors.fill: parent
        visible: splash.leaving || (shell.screen === "teatro" && screens.item !== null && screens.item.arriving)
        kind: "papel"
        color: theme.orangePaper
        color2: theme.orangePaperDark
        strength: Access.flat ? 0 : 1.2
    }
    Theme { id: theme }

    Item {
        id: room
        objectName: "room"
        width: win.width / win.zoom
        height: win.height / win.zoom
        scale: win.zoom
        transformOrigin: Item.TopLeft

        Loader {
            id: screens
            objectName: "screensLoader"
            anchors.fill: parent
            active: shell.interfaceActive // "Tentar de novo" na abertura: solta e monta outra vez
            asynchronous: shell.asyncInterface
            // com as configurações abertas por cima, as telas de trás ficam desligadas (o leitor de tela não passeia por elas)
            enabled: !settingsSheet.open
            sourceComponent: Component {
                Item {
                    property alias theater: theaterView
                    property alias editorScreen: editorView
                    readonly property bool arriving: theaterArrival.running
                    EditorView { // a chegada (e a montagem, na primeira vez) é dele
                        id: editorView
                        objectName: "editorView"
                        anchors.fill: parent
                        visible: shell.screen === "editor"
                        onTheaterRequested: shell.showTheater()
                    }
                    TheaterView {
                        id: theaterView
                        objectName: "theaterView"
                        anchors.fill: parent
                        settingsAvailable: true
                        settingsOpen: settingsSheet.open
                        onSettingsRequested: settingsSheet.show("")
                        onDeleted: Sounds.play("chocalho") // só depois de confirmar, e se o projeto saiu mesmo
                        projectSheetExtra: MusicButton {}
                        function ask() { if (dialog !== "" && dialog !== "menu") Announce.say(dialogWords, "dialogo") }
                        onDialogChanged: Qt.callLater(ask) // quem não vê a pergunta precisa ouvi-la antes de responder
                        readonly property bool arrived: shell.screen === "teatro" || splash.leaving
                        visible: shell.screen === "teatro" || (shell.screen === "abertura" && splash.uncovers)
                        transform: Translate { y: 14 * (1 - theaterArrival.value) }
                        opacity: Math.min(1, 0.25 + theaterArrival.value * 1.5)
                        onArrivedChanged: if (arrived && !gestures.reduceMotion) theaterArrival.restart()
                        // a logo do cabeçalho é a própria maquete, até ela pousar
                        Binding { target: theaterView.logoItem; property: "opacity"; value: shell.screen === "abertura" && splash.uncovers ? 0 : 1 }
                    }
                    // um número só anima a chegada do Teatro (0..1); parado, ele vale 1
                    NumberAnimation { id: theaterArrival; property real value: 1; target: theaterArrival; property: "value"; from: 0; to: 1; duration: 200; easing.type: Easing.OutCubic }
                }
            }
            onLoaded: shell.interfaceLoaded()
            // a falha não fica muda (era um "Montando o ateliê…" eterno): a abertura mostra o erro e o registro guarda os detalhes
            onStatusChanged: if (status === Loader.Error) shell.interfaceFailed()
        }

        // a música ambiente: só na tela de criar projetos, e só com ela à vista (AtelierSounds decide o resto)
        Binding { target: Sounds; property: "musicRoom"; value: shell.screen === "teatro" && screens.item !== null && screens.item.theater.newOpen }
        Binding { target: Sounds; property: "quiet"; value: audioTrack.recording }

        Shortcut { // Esc, e "voltar" no Android, fecham o que o Teatro abriu (antes, "voltar" saía do aplicativo com o diálogo aberto)
            readonly property Item theater: screens.item ? screens.item.theater : null
            sequences: ["Escape", "Back"]
            enabled: shell.screen === "teatro" && theater !== null && (theater.dialog !== "" || theater.newOpen) && !settingsSheet.open
            onActivated: {
                if (theater.dialog !== "") { library.clearError(); theater.dialog = "" }
                else theater.newOpen = false
            }
        }
        SettingsSheet { // Configurações, aberta pela engrenagem do Teatro (no editor, elas são uma janela dele)
            id: settingsSheet
            objectName: "settingsSheet"
            anchors.fill: parent
            z: 15
        }
        LessonCoach { // as lições no editor, com o projeto de demonstração
            objectName: "lessonCoach"
            z: 12
            enabled: !settingsSheet.open
            view: screens.item ? screens.item.editorScreen : null
        }
        HelpCard { objectName: "helpLayer"; z: 13 } // o "?" das áreas
        Connections { // os avisos do Teatro (excluído, restaurado, renomeado...), também para quem não os vê
            target: library
            function onMessageChanged() { if (library.message !== "" && shell.screen === "teatro") Announce.say(library.message, "teatro") }
            function onErrorChanged() { if (library.lastError !== "") Announce.sayNow(library.lastError) }
        }
        Connections {
            target: Tutorial
            function onChapterRequested(id) { // "Ver no Tutorial": a tela em que se está abre as Configurações no capítulo
                if (shell.screen === "editor" && screens.item)
                    screens.item.editorScreen.openSettings("tutorial", id)
                else
                    settingsSheet.show("tutorial", id)
            }
        }

        CraftCard { // aviso curto do aplicativo (ex.: "Projeto criado"): um bilhete que sobe, assenta e some sozinho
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
                width: Math.min(implicitWidth, room.width - 72)
                text: shell.notice
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: Math.round(14 * Access.textScale)
                font.bold: true
                color: "#FFF9EC"
                onTextChanged: Announce.sayNow(shell.notice)
            }
            Timer { running: parent.visible; interval: 3200 * Math.max(1, Access.textScale); onTriggered: shell.clearNotice() }
            TapHandler { onTapped: shell.clearNotice() }
        }
        PaperMotion { target: shellNotice; open: shell.notice !== "" && shell.screen !== "abertura"; from: "bottom"; foldOnClose: false }
    }

    SplashScreen {
        id: splash
        anchors.fill: parent
        theater: screens.item ? screens.item.theater : null
        zoom: win.zoom
        visible: shell.screen === "abertura"
        z: 10
    }

    FocusRing { // o anel do teclado, por cima de tudo (em coordenadas da janela)
        z: 1000
    }
    Connections { // a voz do próprio aplicativo (Configurações > Acessibilidade > Leitores de tela)
        target: Announce
        function onSaid(text) { if (Access.speak && Access.announce) Speech.say(text) }
    }
}
