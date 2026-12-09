import QtQuick
import QtQuick.Layouts
import FlipPad 1.0

// Faixa de ÁUDIO complementar (V.3 fase 7): importar ou gravar, forma de onda com o trecho aproveitado, início e fim,
// quadro onde começa, volume, substituir e remover. Uma faixa só; toca junto com a animação (botão Tocar da barra).
Rectangle {
    id: root
    readonly property Theme theme: Theme {}
    PaperPanel { seedKey: "AudioPanel" }
    property bool withAnimation: true
    signal importRequested()
    signal closeRequested()

    radius: theme.radius
    color: "transparent" // o papel é o PaperPanel (ateliê)
    border.width: 0
    border.color: theme.panelEdge
    implicitHeight: column.implicitHeight + 24

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            FlipIcon { name: "audio"; size: 22; color: root.theme.ink }
            Text { Layout.fillWidth: true; text: "Áudio"; font.pixelSize: 17; font.bold: true; color: root.theme.ink }
            FlipButton { objectName: "audioCloseButton"; implicitWidth: 36; implicitHeight: 36; iconSize: 18; icon: "close"; onClicked: root.closeRequested() }
        }
        Text {
            objectName: "audioPlaybackNote"
            visible: !audioTrack.canPlay
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: "Este aparelho não toca o áudio (" + audioTrack.playbackNote + "). Ele continua guardado no projeto."
            font.pixelSize: 11; color: root.theme.danger
        }

        // ---------------------------------------------------------------- gravando
        ColumnLayout {
            visible: audioTrack.recording
            Layout.fillWidth: true
            spacing: 6
            RowLayout {
                spacing: 8
                Rectangle { width: 14; height: 14; radius: 7; color: root.theme.danger }
                Text { objectName: "audioRecordTime"; text: "Gravando " + audioTrack.recordSeconds.toFixed(1) + " s"; font.pixelSize: 15; font.bold: true; color: root.theme.ink }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 10
                radius: 5
                color: root.theme.creamDark
                Rectangle { width: parent.width * Math.min(1, audioTrack.recordLevel); height: parent.height; radius: 5; color: root.theme.blue }
            }
            RowLayout {
                spacing: 8
                FlipButton { objectName: "audioStopButton"; implicitHeight: 42; primary: true; icon: "stop"; iconSize: 20; text: "Parar e usar"; onClicked: audioTrack.stopRecording() }
                FlipButton { objectName: "audioDiscardButton"; implicitHeight: 42; text: "Descartar"; onClicked: audioTrack.cancelRecording() }
            }
        }

        // ---------------------------------------------------------------- sem áudio
        Text {
            visible: !audioTrack.hasAudio && !audioTrack.recording
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: audioTrack.decoding ? "Lendo o áudio…" : "Uma faixa de apoio para a animação: " + audioTrack.formatsLabel + "."
            font.pixelSize: 13; color: root.theme.inkSoft
        }

        // ---------------------------------------------------------------- com áudio
        Text {
            visible: audioTrack.hasAudio && !audioTrack.recording
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: audioTrack.name + " · " + audioTrack.formatLabel + " · " + audioTrack.duration.toFixed(2) + " s"
            font.pixelSize: 13; font.bold: true; color: root.theme.ink
        }
        Rectangle {
            visible: audioTrack.hasAudio && !audioTrack.recording
            Layout.fillWidth: true
            Layout.preferredHeight: 64
            radius: 8
            color: "white"
            border.width: 1
            border.color: root.theme.panelEdge
            Waveform {
                objectName: "audioWaveform"
                anchors.fill: parent
                anchors.margins: 3
                mode: "file"
                peaks: audioTrack.peaks
                duration: audioTrack.duration
                trimStart: audioTrack.trimStart
                trimEnd: audioTrack.trimEnd
                volume: audioTrack.volume
                color: root.theme.blue
            }
        }
        Text { visible: audioTrack.hasAudio && !audioTrack.recording; text: "Início: " + audioTrack.trimStart.toFixed(2) + " s"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
        FlipSlider {
            objectName: "audioTrimStartSlider"
            visible: audioTrack.hasAudio && !audioTrack.recording
            Layout.fillWidth: true
            value: audioTrack.duration > 0 ? audioTrack.trimStart / audioTrack.duration : 0
            onMoved: (v) => audioTrack.setTrim(v * audioTrack.duration, audioTrack.trimEnd, true)
            onReleased: audioTrack.endDrag()
        }
        Text { visible: audioTrack.hasAudio && !audioTrack.recording; text: "Fim: " + audioTrack.trimEnd.toFixed(2) + " s"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
        FlipSlider {
            objectName: "audioTrimEndSlider"
            visible: audioTrack.hasAudio && !audioTrack.recording
            Layout.fillWidth: true
            value: audioTrack.duration > 0 ? audioTrack.trimEnd / audioTrack.duration : 1
            onMoved: (v) => audioTrack.setTrim(audioTrack.trimStart, v * audioTrack.duration, true)
            onReleased: audioTrack.endDrag()
        }
        Row {
            visible: audioTrack.hasAudio && !audioTrack.recording
            spacing: 6
            Text { anchors.verticalCenter: parent.verticalCenter; text: "Começa no quadro"; font.pixelSize: 13; color: root.theme.ink }
            FlipButton { objectName: "audioStartMinus"; implicitWidth: 34; implicitHeight: 34; iconSize: 16; icon: "minus"; onClicked: audioTrack.setStartFrame(audioTrack.startFrame - 1) }
            Text { objectName: "audioStartText"; anchors.verticalCenter: parent.verticalCenter; width: 36; horizontalAlignment: Text.AlignHCenter; text: audioTrack.startFrame; font.pixelSize: 15; font.bold: true; color: root.theme.ink }
            FlipButton { objectName: "audioStartPlus"; implicitWidth: 34; implicitHeight: 34; iconSize: 16; icon: "plus"; onClicked: audioTrack.setStartFrame(audioTrack.startFrame + 1) }
            FlipButton { objectName: "audioStartHere"; implicitHeight: 34; text: "Aqui"; label: "Começar no quadro atual"; onClicked: audioTrack.setStartFrame(editor.currentIndex + 1) }
        }
        Text { visible: audioTrack.hasAudio && !audioTrack.recording; text: "Volume: " + Math.round(audioTrack.volume * 100) + "%"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
        FlipSlider {
            objectName: "audioVolumeSlider"
            visible: audioTrack.hasAudio && !audioTrack.recording
            Layout.fillWidth: true
            value: audioTrack.volume / 2
            onMoved: (v) => audioTrack.setVolume(v * 2, true)
            onReleased: audioTrack.endDrag()
        }

        // ---------------------------------------------------------------- ações
        Flow {
            visible: !audioTrack.recording
            Layout.fillWidth: true
            spacing: 6
            FlipButton { objectName: "audioImportButton"; implicitHeight: 40; icon: "import"; iconSize: 20; text: audioTrack.hasAudio ? "Substituir" : "Importar arquivo"; enabled: !audioTrack.decoding; onClicked: root.importRequested() }
            FlipButton {
                objectName: "audioRecordButton"
                visible: audioTrack.canRecord
                implicitHeight: 40
                icon: "record"; iconSize: 18
                text: "Gravar"
                onClicked: audioTrack.startRecording(root.withAnimation)
            }
            FlipButton { objectName: "audioWithAnimationButton"; visible: audioTrack.canRecord; implicitHeight: 40; text: "Com a animação"; active: root.withAnimation; onClicked: root.withAnimation = !root.withAnimation }
            FlipButton { objectName: "audioRemoveButton"; visible: audioTrack.hasAudio; implicitHeight: 40; icon: "trash"; iconSize: 20; danger: true; label: "Remover áudio"; onClicked: audioTrack.removeAudio() }
        }
        Text {
            visible: !audioTrack.canRecord && !audioTrack.recording
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: "Gravação indisponível neste aparelho (sem microfone ou sem permissão)."
            font.pixelSize: 11; color: root.theme.inkSoft
        }
    }
}
