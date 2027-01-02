import QtQuick
import PaperCraft 1.0

// O QUE O LEITOR DE TELA OUVE enquanto se trabalha no editor: a ferramenta, o pincel, a cor, o quadro, a camada, tocar e pausar,
// desfazer, os painéis e as mensagens. Não aparece na tela. Quem decide se e como falar é o Announcer (Configurações >
// Acessibilidade > Leitores de tela); aqui só se diz o que mudou. Durante a reprodução ele se cala (12 quadros por segundo).
Item {
    id: root
    property Item view: null // o EditorView
    readonly property bool ready: root.view !== null && root.view.visible && !root.view.assembling
    visible: false
    property bool playing: false
    property int frame: 0
    property int frames: 0
    property string layerText: ""
    onReadyChanged: {
        if (ready)
            note()
        else
            Announce.forget() // ao sair, o editor se arruma (volta ao quadro 1, larga a ferramenta): isso ninguém precisa ouvir
    }
    Component.onCompleted: note()
    function note() { // o ponto de partida: daqui em diante, só o que mudar
        root.playing = editor.playing
        root.frame = editor.currentIndex
        root.frames = editor.frameCount
        root.layerText = Reader.layer()
    }

    function tellFrame() {
        const moved = editor.currentIndex !== root.frame, count = editor.frameCount !== root.frames
        root.frame = editor.currentIndex
        root.frames = editor.frameCount
        if ((moved || count) && !editor.playing)
            root.tell("quadro", (count ? qsTr("Agora são %1 quadros").arg(editor.frameCount) + ". " : "") + Reader.place())
    }

    function tell(subject, text) { if (root.ready) Announce.say(text, subject) }
    function sayNow(text) { if (root.ready && text !== "") Announce.sayNow(text) }

    Connections {
        target: stage
        function onToolChanged() { root.tell("ferramenta", qsTr("Ferramenta: %1").arg(Reader.toolName())) }
    }
    Connections {
        target: brushes
        function onPresetChanged() { root.tell("pincel", qsTr("Pincel: %1").arg(brushes.presetName)) }
        function onColorChanged() { root.tell("cor", qsTr("Cor: %1").arg(Reader.colorName(brushes.color))) }
        function onStatusChanged() { root.sayNow(brushes.status) }
    }
    Connections {
        target: editor
        function onFrameStateChanged() { Qt.callLater(root.tellFrame) } // (um quadro novo muda a conta e depois a posição: um aviso só)
        function onLayerStateChanged() {
            const now = Reader.layer()
            if (now !== root.layerText) {
                root.layerText = now
                root.tell("camada", now)
            }
        }
        function onPlayingChanged() { // (o sinal também vem ao parar o que já estava parado)
            if (editor.playing !== root.playing)
                root.sayNow(editor.playing ? qsTr("Tocando") : qsTr("Pausado") + ". " + Reader.place())
            root.playing = editor.playing
        }
        function onUndone(what) { root.tell("historico", qsTr("Desfeito: %1").arg(what)) }
        function onRedone(what) { root.tell("historico", qsTr("Refeito: %1").arg(what)) }
        function onErrorChanged() { root.sayNow(editor.lastError) }
        function onNoticeChanged() { root.sayNow(editor.notice) }
        function onBusyChanged() { if (editor.busy) root.tell("andamento", editor.busyText) }
    }
    Connections { target: timeline; function onSelectionChanged() { if (timeline.selectionCount > 1) root.tell("selecao", timeline.selectionLabel) } }
    Connections { target: workspace; function onModeChanged() { root.tell("modo", qsTr("Modo %1").arg(workspace.modeLabel(workspace.mode))) } }
    Connections { target: importer; function onStatusChanged() { root.sayNow(importer.status) } }
    Connections { target: textTool; function onStatusChanged() { root.sayNow(textTool.status) } }
    Connections { target: audioTrack; function onStatusChanged() { root.sayNow(audioTrack.status) } }
    Connections { target: exporter; function onStatusChanged() { root.sayNow(exporter.status) } }

    // os painéis, pelo nome
    component Panel: QtObject {
        property string name: ""
        property bool open: false
        property Item window: null // uma janela solta: quem usa o teclado entra nela
        onOpenChanged: {
            if (open && window)
                Guide.enter(window)
            root.tell("painel " + name, open ? qsTr("%1: painel aberto").arg(name) : qsTr("%1: painel fechado").arg(name))
        }
    }
    property list<QtObject> panels: [
        Panel { name: qsTr("Camadas"); open: root.view.layersOpen },
        Panel { name: qsTr("Pincéis"); open: root.view.brushLibraryOpen; window: root.view.brushWindow },
        Panel { name: qsTr("Cores"); open: root.view.colorPanelOpen; window: root.view.colorWindow },
        Panel { name: qsTr("Efeitos (VFX)"); open: root.view.filtersOpen; window: root.view.effectsWindow },
        Panel { name: qsTr("Configurações"); open: root.view.settingsOpen; window: root.view.settingsWindow },
        Panel { name: qsTr("Exportar"); open: root.view.exportOpen },
        Panel { name: qsTr("Adicionar"); open: root.view.addOpen },
        Panel { name: qsTr("Ateliê"); open: root.view.modeMenuOpen },
        Panel { name: qsTr("Área de Áudio"); open: root.view.audioOpen },
        Panel { name: qsTr("Tela cheia"); open: stage.fullscreen },
        Panel { name: qsTr("Timeline"); open: !stage.timelineCollapsed },
        Panel { name: qsTr("Vista da timeline"); open: root.view.viewWindow.open; window: root.view.viewWindow },
        Panel { name: qsTr("Painel do Onion skin"); open: root.view.onionWindow.open; window: root.view.onionWindow },
        Panel { name: qsTr("Onion skin"); open: editor.onionSkin }
    ]
}
