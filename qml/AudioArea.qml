import QtQuick
import QtQuick.Layouts
import FlipPad 1.0

// ÁREA DE ÁUDIO (Mega Update, Parte 1): o editor de som do flipbook. Ocupa a tela do editor enquanto aberta.
//   - Albums (biblioteca de sons) à esquerda;
//   - faixas: cabeçalho (nome, mudo, solo, bloqueio, visível, volume) e os clipes com forma de onda e envelope;
//   - régua com os quadros, agulha (o quadro atual), seleção de um trecho (arrastar na régua com Shift, ou o botão);
//   - propriedades do clipe selecionado (ou da faixa atual): posição exata, trecho, volume, fades, keyframes;
//   - ações: importar, gravar, nova faixa, dividir, duplicar, copiar, recortar, colar, excluir, agrupar, apagar trecho,
//     desfazer/refazer, zoom, encaixe no quadro, keyframes, tocar.
// Edição não destrutiva: o arquivo original nunca muda. Cada ação é um passo do histórico; um arraste também.
Rectangle {
    id: area
    objectName: "audioArea"
    readonly property Theme theme: Theme {}
    signal closeRequested()
    signal importRequested()
    signal libraryImportRequested()
    property var askFirst: null           // antes de apagar um som da biblioteca (SoundLibraryPanel)
    property Component headerExtra: null  // um botão a mais na barra de cima (PaperCraft: a ajuda)

    readonly property bool narrow: width < 760
    property bool libraryOpen: !narrow
    property bool snap: true
    property bool keyMode: false
    property real pps: 140                       // pixels por segundo (zoom)
    readonly property real laneH: narrow ? 66 : 80
    readonly property real headerW: narrow ? 118 : 176 // estreito: 4 botões de 26 px + margens (112 cortava o "mais")
    readonly property real rulerH: 30
    property real rangeStart: -1
    property real rangeEnd: -1
    readonly property bool hasRange: rangeStart >= 0 && rangeEnd > rangeStart
    // arraste de clipes: deslocamento VISUAL dos selecionados até soltar (aí vira um passo do histórico)
    property real dragDx: 0
    property int dragLanes: 0
    property bool draggingClips: false
    // relido a cada edição do áudio (revision) e a cada troca de clipe atual
    readonly property var clipInfo: { audioTrack.revision; return audioTrack.currentClip > 0 && audioTrack.selectedCount > 0 ? audioTrack.clipInfo(audioTrack.currentClip) : ({}) }
    readonly property bool hasClip: clipInfo.id !== undefined

    color: theme.cream

    // ================================================================== barra de cima
    Rectangle {
        id: topBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 52
        color: area.theme.paper
        border.width: 1
        border.color: area.theme.panelEdge
        Flickable {
            anchors.fill: parent
            anchors.margins: 6
            contentWidth: actions.implicitWidth
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Row {
                id: actions
                spacing: 4
                height: parent.height
                FlipButton { objectName: "audioAreaClose"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "arrowLeft"; label: qsTr("Voltar ao desenho"); onClicked: area.closeRequested() }
                Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Área de Áudio"); font.pixelSize: 16; font.bold: true; color: area.theme.ink; visible: !area.narrow }
                Loader { anchors.verticalCenter: parent.verticalCenter; sourceComponent: area.headerExtra; visible: area.headerExtra !== null }
                Item { width: 8; height: 1 }
                FlipButton { objectName: "audioAreaPlay"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; primary: true; icon: editor.playing ? "pause" : "play"; onClicked: editor.playing ? editor.pause() : editor.play() }
                Text { objectName: "audioAreaTime"; anchors.verticalCenter: parent.verticalCenter; width: 92; text: audioTrack.timeText(audioTrack.playhead) + "\n" + qsTr("quadro %1").arg(editor.currentIndex + 1); font.pixelSize: 11; color: area.theme.ink }
                FlipButton { objectName: "audioAreaLibraryToggle"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "library"; opens: true; active: area.libraryOpen; onClicked: area.libraryOpen = !area.libraryOpen }
                FlipButton { objectName: "audioAreaImport"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "import"; label: qsTr("Importar áudio"); onClicked: area.importRequested() }
                FlipButton {
                    objectName: "audioAreaRecord"
                    width: 40; height: 40; iconSize: 20
                    visible: audioTrack.canRecord
                    icon: audioTrack.recording ? "stop" : "mic"
                    danger: audioTrack.recording
                    label: audioTrack.recording ? qsTr("Parar gravação") : qsTr("Gravar (a partir da agulha)")
                    onClicked: audioTrack.recording ? audioTrack.stopRecording() : audioTrack.startRecording(false)
                }
                FlipButton { objectName: "audioAreaAddLane"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "laneAdd"; onClicked: audioTrack.addLane("") }
                Rectangle { width: 1; height: 34; anchors.verticalCenter: parent.verticalCenter; color: area.theme.panelEdge }
                FlipButton { objectName: "audioAreaSplit"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "split"; label: qsTr("Dividir na agulha"); enabled: audioTrack.hasAudio; onClicked: audioTrack.splitAtPlayhead() }
                FlipButton { objectName: "audioAreaDuplicate"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "duplicate"; enabled: audioTrack.selectedCount > 0; onClicked: audioTrack.duplicateSelection() }
                FlipButton { objectName: "audioAreaCopy"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "copy"; enabled: audioTrack.selectedCount > 0; onClicked: audioTrack.copySelection() }
                FlipButton { objectName: "audioAreaCut"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "cut"; enabled: audioTrack.selectedCount > 0; onClicked: audioTrack.cutSelection() }
                FlipButton { objectName: "audioAreaPaste"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "paste"; enabled: audioTrack.canPaste; onClicked: audioTrack.paste() }
                FlipButton { objectName: "audioAreaDelete"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "trash"; label: qsTr("Excluir clipes"); enabled: audioTrack.selectedCount > 0; onClicked: audioTrack.deleteSelection() }
                FlipButton { objectName: "audioAreaGroup"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "group"; enabled: audioTrack.selectedCount > 1; onClicked: audioTrack.groupSelection() }
                FlipButton { objectName: "audioAreaUngroup"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "ungroup"; enabled: audioTrack.selectedCount > 0; onClicked: audioTrack.ungroupSelection() }
                FlipButton {
                    objectName: "audioAreaDeleteRange"
                    width: 40; height: 40; iconSize: 20; icon: "range"
                    label: area.hasRange ? qsTr("Apagar o trecho marcado") : qsTr("Marque um trecho na régua (Shift + arrastar)")
                    enabled: area.hasRange
                    onClicked: { audioTrack.deleteRange(area.rangeStart, area.rangeEnd, false); area.rangeStart = -1; area.rangeEnd = -1 }
                }
                Rectangle { width: 1; height: 34; anchors.verticalCenter: parent.verticalCenter; color: area.theme.panelEdge }
                FlipButton { objectName: "audioAreaUndo"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "undo"; enabled: editor.canUndo; onClicked: editor.undo() }
                FlipButton { objectName: "audioAreaRedo"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "redo"; enabled: editor.canRedo; onClicked: editor.redo() }
                FlipButton { objectName: "audioAreaZoomOut"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "zoomOut"; onClicked: area.pps = Math.max(10, area.pps / 1.4) }
                FlipButton { objectName: "audioAreaZoomIn"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "zoomIn"; onClicked: area.pps = Math.min(2000, area.pps * 1.4) }
                FlipButton { objectName: "audioAreaSnap"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "magnet"; label: qsTr("Encaixar nos quadros"); active: area.snap; onClicked: area.snap = !area.snap }
                FlipButton { objectName: "audioAreaKeyMode"; implicitWidth: 40; implicitHeight: 40; iconSize: 20; icon: "keyframe"; label: qsTr("Tocar no clipe cria keyframe de volume"); active: area.keyMode; onClicked: area.keyMode = !area.keyMode }
            }
        }
    }

    // ================================================================== corpo
    Item {
        id: body
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: topBar.bottom
        anchors.bottom: props.top

        SoundLibraryPanel {
            id: libraryPanel
            visible: area.libraryOpen
            x: 6
            y: 6
            width: area.narrow ? Math.min(320, area.width - 12) : 280
            height: parent.height - 12
            z: area.narrow ? 20 : 1
            onImportRequested: area.libraryImportRequested()
            askFirst: area.askFirst
        }

        Item {
            id: editorPane
            x: area.libraryOpen && !area.narrow ? libraryPanel.width + 12 : 0
            width: parent.width - x
            height: parent.height

            // ---- régua (s e quadros); toque leva a agulha; Shift + arrastar marca um trecho
            Rectangle {
                id: ruler
                objectName: "audioAreaRuler"
                x: area.headerW
                width: parent.width - area.headerW
                height: area.rulerH
                color: area.theme.creamDark
                clip: true
                Repeater {
                    model: Math.max(0, Math.ceil(ruler.width / Math.max(4, area.pps / editor.fps)) + 2)
                    Rectangle { // um tique por quadro (os de segundo, mais altos)
                        readonly property real t: (Math.floor(lanesFlick.contentX / (area.pps / editor.fps)) + index) / editor.fps
                        readonly property bool second: Math.abs(t * editor.fps % editor.fps) < 0.001
                        visible: area.pps / editor.fps >= 4 || second
                        x: t * area.pps - lanesFlick.contentX
                        y: second ? 0 : area.rulerH * 0.55
                        width: 1
                        height: area.rulerH - y
                        color: second ? area.theme.ink : area.theme.pencil
                        Text { visible: parent.second; x: 3; y: 1; text: Math.round(parent.t) + " s"; font.pixelSize: 10; color: area.theme.ink }
                    }
                }
                Rectangle { // trecho marcado
                    visible: area.hasRange
                    x: area.rangeStart * area.pps - lanesFlick.contentX
                    width: (area.rangeEnd - area.rangeStart) * area.pps
                    height: parent.height
                    color: "#55FF9F1C"
                }
                MouseArea {
                    anchors.fill: parent
                    property real pressT: 0
                    property bool ranging: false
                    onPressed: (m) => {
                        pressT = (m.x + lanesFlick.contentX) / area.pps
                        ranging = (m.modifiers & Qt.ShiftModifier) !== 0
                        if (ranging) { area.rangeStart = pressT; area.rangeEnd = pressT }
                        else audioTrack.seekToTime(pressT)
                    }
                    onPositionChanged: (m) => {
                        const t = Math.max(0, (m.x + lanesFlick.contentX) / area.pps)
                        if (ranging) { area.rangeStart = Math.min(pressT, t); area.rangeEnd = Math.max(pressT, t) }
                        else audioTrack.seekToTime(t)
                    }
                    onDoubleClicked: { area.rangeStart = -1; area.rangeEnd = -1 }
                    Accessible.role: Accessible.Slider
                    Accessible.name: qsTr("Agulha em %1").arg(audioTrack.timeText(audioTrack.playhead))
                    Accessible.focusable: true
                    Accessible.onIncreaseAction: audioTrack.seekToTime(audioTrack.playhead + 1 / editor.fps)
                    Accessible.onDecreaseAction: audioTrack.seekToTime(Math.max(0, audioTrack.playhead - 1 / editor.fps))
                }
            }

            // ---- cabeçalhos das faixas (rolam junto com as faixas)
            Flickable {
                id: headers
                y: area.rulerH
                width: area.headerW
                height: parent.height - area.rulerH
                contentHeight: audioTrack.lanes.count * area.laneH
                contentY: lanesFlick.contentY
                interactive: false
                clip: true
                Repeater {
                    model: audioTrack.lanes
                    Rectangle {
                        objectName: "audioLaneHeader_" + index
                        y: index * area.laneH
                        width: area.headerW
                        height: area.laneH
                        color: audioTrack.currentLane === laneId ? area.theme.blueSoft : area.theme.paper
                        border.width: 1
                        border.color: area.theme.panelEdge
                        Accessible.role: Accessible.ListItem
                        Accessible.name: qsTr("Faixa %1").arg(name) + (muted ? ", " + qsTr("sem som") : "") + (locked ? ", " + qsTr("bloqueada") : "")
                        Accessible.checkable: true
                        Accessible.checked: audioTrack.currentLane === laneId
                        Accessible.focusable: true
                        Accessible.onPressAction: audioTrack.currentLane = laneId
                        MouseArea { anchors.fill: parent; onClicked: audioTrack.currentLane = laneId }
                        Column {
                            x: 4
                            y: 3
                            width: parent.width - 8
                            spacing: 2
                            TextInput {
                                objectName: "audioLaneName_" + index
                                Accessible.role: Accessible.EditableText
                                Accessible.name: qsTr("Nome da faixa")
                                width: parent.width
                                text: name
                                font.pixelSize: 12
                                font.bold: true
                                color: audible ? area.theme.ink : area.theme.inkSoft
                                clip: true
                                onEditingFinished: if (text !== name) audioTrack.renameLane(laneId, text)
                            }
                            Row {
                                spacing: 2
                                FlipButton { objectName: "audioLaneMute_" + index; implicitWidth: 26; implicitHeight: 26; iconSize: 14; icon: muted ? "mute" : "speaker"; active: muted; label: muted ? qsTr("Ligar o som") : qsTr("Silenciar"); onClicked: audioTrack.setLaneMuted(laneId, !muted) }
                                FlipButton { objectName: "audioLaneSolo_" + index; implicitWidth: 26; implicitHeight: 26; iconSize: 14; icon: "solo"; active: solo; label: qsTr("Solo"); onClicked: audioTrack.setLaneSolo(laneId, !solo) }
                                FlipButton { objectName: "audioLaneLock_" + index; implicitWidth: 26; implicitHeight: 26; iconSize: 14; icon: locked ? "lock" : "unlock"; active: locked; onClicked: audioTrack.setLaneLocked(laneId, !locked) }
                                FlipButton { objectName: "audioLaneVisible_" + index; implicitWidth: 26; implicitHeight: 26; iconSize: 14; icon: shown ? "eye" : "eyeOff"; label: shown ? qsTr("Ocultar na timeline") : qsTr("Mostrar na timeline"); onClicked: audioTrack.setLaneVisible(laneId, !shown); visible: !area.narrow }
                                FlipButton { objectName: "audioLaneMore_" + index; implicitWidth: 26; implicitHeight: 26; iconSize: 14; icon: "more"; label: qsTr("Mais opções da faixa"); onClicked: { laneMenu.lane = laneId; laneMenu.row = index; laneMenu.visible = true } }
                            }
                            MiniSlider { // volume da faixa
                                objectName: "audioLaneVolume_" + index
                                width: parent.width
                                visible: area.laneH >= 70
                                from: 0; to: 2; value: volume
                                text: qsTr("Vol. %1%").arg(Math.round(volume * 100))
                                onMoved: (v, dragging) => audioTrack.setLaneVolume(laneId, v, dragging)
                                onReleased: audioTrack.endDrag()
                            }
                        }
                    }
                }
            }

            // ---- faixas e clipes
            Flickable {
                id: lanesFlick
                objectName: "audioLanesView"
                x: area.headerW
                y: area.rulerH
                width: parent.width - area.headerW
                height: parent.height - area.rulerH
                contentWidth: Math.max(width, (audioTrack.contentDuration + 4) * area.pps)
                contentHeight: Math.max(height, audioTrack.lanes.count * area.laneH)
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                interactive: !area.draggingClips
                WheelHandler { // Ctrl + roda: zoom; roda: rola no tempo
                    acceptedModifiers: Qt.ControlModifier
                    onWheel: (w) => area.pps = Math.max(10, Math.min(2000, area.pps * (w.angleDelta.y > 0 ? 1.15 : 1 / 1.15)))
                }

                Repeater { // linhas das faixas
                    model: audioTrack.lanes
                    Rectangle {
                        y: index * area.laneH
                        width: lanesFlick.contentWidth
                        height: area.laneH
                        color: index % 2 ? "#F7F0DD" : area.theme.cream
                        border.width: 1
                        border.color: "#E6DAC0"
                        opacity: locked ? 0.7 : 1
                        MouseArea { // tocar no vazio: agulha ali, faixa atual, nada selecionado
                            anchors.fill: parent
                            onClicked: (m) => {
                                audioTrack.currentLane = laneId
                                audioTrack.clearSelection()
                                audioTrack.seekToTime(m.x / area.pps)
                            }
                        }
                    }
                }
                Repeater { // quadros (linhas verticais finas) quando o zoom deixa
                    model: area.pps / editor.fps >= 12 ? Math.min(2000, editor.frameCount + 1) : 0
                    Rectangle {
                        x: audioTrack.timeOfFrame(index) * area.pps
                        width: 1
                        height: lanesFlick.contentHeight
                        color: "#22000000"
                    }
                }

                Repeater {
                    id: clipRepeater
                    model: audioTrack.clips
                    delegate: Rectangle {
                        id: clipItem
                        objectName: "audioClip_" + index
                        readonly property bool moving: area.draggingClips && selected
                        x: start * area.pps + (moving ? area.dragDx : 0)
                        y: (laneRow + (moving ? area.dragLanes : 0)) * area.laneH + 4
                        width: Math.max(4, length * area.pps)
                        height: area.laneH - 8
                        radius: 6
                        color: selected ? "#CFE2FF" : "#E3EEFB"
                        border.width: selected ? 2 : 1
                        border.color: selected ? area.theme.blueDark : area.theme.blue
                        opacity: locked ? 0.6 : 1
                        z: selected ? 2 : 1
                        clip: true
                        // o clipe pelo teclado e pelo leitor de tela: apertar escolhe (e abre os ajustes); aumentar e diminuir o
                        // levam um quadro para a frente ou para trás
                        Accessible.role: Accessible.SpinBox
                        Accessible.name: qsTr("Som %1, começa em %2, dura %3").arg(name).arg(audioTrack.timeText(start)).arg(audioTrack.timeText(length)) + (selected ? ", " + qsTr("escolhido") : "")
                        Accessible.focusable: true
                        Accessible.onPressAction: audioTrack.selectClip(clipId, false)
                        Accessible.onIncreaseAction: step(1)
                        Accessible.onDecreaseAction: step(-1)
                        signal step(int way)
                        onStep: (way) => {
                            if (locked)
                                return
                            audioTrack.selectClip(clipId, false)
                            audioTrack.moveSelection(way / editor.fps, 0, area.snap)
                        }
                        Waveform {
                            anchors.fill: parent
                            anchors.topMargin: 16
                            anchors.bottomMargin: 2
                            mode: "clip"
                            peaks: model.peaks
                            duration: sourceDuration
                            trimStart: model.trimStart
                            trimEnd: model.trimEnd
                            volume: gain
                            fadeIn: model.fadeIn
                            fadeOut: model.fadeOut
                            keys: model.keys
                            color: area.theme.blue
                        }
                        Text {
                            x: 6
                            y: 1
                            width: parent.width - 12
                            text: (groupId > 0 ? "🔗 " : "") + name + (decoded ? "" : qsTr("  (lendo…)"))
                            elide: Text.ElideRight
                            font.pixelSize: 11
                            font.bold: true
                            color: area.theme.ink
                        }
                        // corpo: selecionar e arrastar (tempo e faixa); no modo keyframe, criar keyframe
                        MouseArea {
                            id: clipBody
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            property real pressX: 0
                            property real pressY: 0
                            property bool moved: false
                            onPressed: (m) => {
                                // posição no conteúdo das faixas (o clipe anda junto com o arraste: a conta não pode ser
                                // relativa a ele)
                                const p0 = mapToItem(lanesFlick.contentItem, m.x, m.y)
                                pressX = p0.x; pressY = p0.y; moved = false
                                if (area.keyMode && !locked) {
                                    const t = (m.x + 10) / area.pps
                                    const g = Math.max(0, Math.min(1, 1 - (m.y + 0) / (clipItem.height - 16)))
                                    audioTrack.selectClip(clipId, false)
                                    audioTrack.addVolumeKey(clipId, t, g)
                                    return
                                }
                                const additive = (m.modifiers & (Qt.ControlModifier | Qt.ShiftModifier | Qt.MetaModifier)) !== 0
                                if (!selected || additive)
                                    audioTrack.selectClip(clipId, additive)
                            }
                            onPositionChanged: (m) => {
                                if (area.keyMode || locked) return
                                const p = mapToItem(lanesFlick.contentItem, m.x, m.y)
                                const dx = p.x - pressX, dy = p.y - pressY
                                if (!moved && Math.abs(dx) < 4 && Math.abs(dy) < 6) return
                                moved = true
                                area.draggingClips = true
                                area.dragDx = dx
                                area.dragLanes = Math.round(dy / area.laneH)
                            }
                            onReleased: {
                                if (moved) {
                                    audioTrack.moveSelection(area.dragDx / area.pps, area.dragLanes, area.snap)
                                    area.draggingClips = false
                                    area.dragDx = 0
                                    area.dragLanes = 0
                                }
                            }
                            onCanceled: { area.draggingClips = false; area.dragDx = 0; area.dragLanes = 0 }
                        }
                        // bordas: aparar (o som continua no lugar)
                        Repeater {
                            model: 2
                            MouseArea {
                                objectName: "audioClipEdge_" + (index === 0 ? "left" : "right")
                                readonly property bool isLeft: index === 0
                                x: isLeft ? 0 : clipItem.width - width
                                width: 10
                                height: clipItem.height
                                cursorShape: Qt.SizeHorCursor
                                enabled: !locked
                                Rectangle { anchors.fill: parent; color: parent.containsMouse || parent.pressed ? "#553C8DFF" : "transparent" }
                                hoverEnabled: true
                                onPressed: audioTrack.selectClip(clipId, false)
                                onPositionChanged: (m) => {
                                    if (!pressed) return
                                    const p = mapToItem(lanesFlick.contentItem, m.x, m.y)
                                    let t = p.x / area.pps
                                    if (area.snap) t = audioTrack.timeOfFrame(audioTrack.frameAtTime(t + 0.5 / editor.fps))
                                    audioTrack.trimClip(clipId, isLeft, t, true)
                                }
                                onReleased: audioTrack.endDrag()
                            }
                        }
                        // keyframes: losangos (arrastar move; toque duplo remove)
                        Repeater {
                            model: keys
                            Rectangle {
                                objectName: "audioKey_" + index
                                readonly property real gainY: 16 + (1 - Math.min(1, modelData.gain)) * (clipItem.height - 20)
                                x: (modelData.time / Math.max(0.001, length)) * clipItem.width - 6
                                y: gainY - 6
                                width: 12; height: 12
                                rotation: 45
                                color: area.theme.orange
                                border.width: 1
                                border.color: area.theme.ink
                                MouseArea {
                                    anchors.fill: parent
                                    anchors.margins: -6
                                    onPositionChanged: (m) => {
                                        if (!pressed) return
                                        const p = mapToItem(clipItem, m.x, m.y)
                                        const t = Math.max(0, Math.min(length, p.x / clipItem.width * length))
                                        const g = Math.max(0, Math.min(1, 1 - (p.y - 16) / (clipItem.height - 20)))
                                        audioTrack.moveVolumeKey(clipId, index, t, g, true)
                                    }
                                    onReleased: audioTrack.endDrag()
                                    onDoubleClicked: audioTrack.removeVolumeKey(clipId, index)
                                }
                            }
                        }
                    }
                }

                Rectangle { // agulha
                    objectName: "audioAreaPlayhead"
                    x: audioTrack.playhead * area.pps
                    width: 2
                    height: lanesFlick.contentHeight
                    color: area.theme.danger
                    z: 5
                }
                Rectangle { // trecho marcado, sobre as faixas
                    visible: area.hasRange
                    x: area.rangeStart * area.pps
                    width: (area.rangeEnd - area.rangeStart) * area.pps
                    height: lanesFlick.contentHeight
                    color: "#22FF9F1C"
                    z: 4
                }
            }
            Text {
                anchors.centerIn: lanesFlick
                width: Math.min(360, lanesFlick.width - 20)
                visible: audioTrack.lanes.count === 0
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: qsTr("Nenhum som ainda. Importe um arquivo (%1), grave pelo microfone ou escolha um som nos Albums.").arg(audioTrack.formatsLabel)
                font.pixelSize: 13
                color: area.theme.inkSoft
            }
        }
    }

    // ================================================================== propriedades
    Rectangle {
        id: props
        objectName: "audioAreaProperties"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: area.hasClip ? (area.narrow ? 176 : 132) : 44
        color: area.theme.paper
        border.width: 1
        border.color: area.theme.panelEdge
        Text {
            visible: !area.hasClip
            anchors.verticalCenter: parent.verticalCenter
            x: 12
            text: audioTrack.hasAudio ? qsTr("Toque num clipe para editar. Ctrl/Shift + toque: vários. Arraste a borda: aparar.")
                                      : qsTr("Albums à esquerda: toque em + para pôr um som na agulha.")
            font.pixelSize: 12
            color: area.theme.inkSoft
        }
        Flow {
            visible: area.hasClip
            anchors.fill: parent
            anchors.margins: 8
            spacing: 10
            Column {
                width: 190
                spacing: 3
                TextInput {
                    objectName: "audioClipName"
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Nome do som")
                    width: parent.width
                    text: area.clipInfo.name || ""
                    font.pixelSize: 14
                    font.bold: true
                    color: area.theme.ink
                    clip: true
                    onEditingFinished: if (area.hasClip && text !== area.clipInfo.name) audioTrack.renameClip(area.clipInfo.id, text)
                }
                Text {
                    text: (area.clipInfo.format || "") + " · " + Atelier.number((area.clipInfo.sampleRate || 0) / 1000, -1) + " kHz · "
                          + (area.clipInfo.channels === 1 ? qsTr("mono") : qsTr("estéreo")) + " · " + Math.round((area.clipInfo.bytes || 0) / 1024) + " KB"
                    font.pixelSize: 10
                    color: area.theme.inkSoft
                }
                Text {
                    text: (area.clipInfo.locked ? qsTr("Faixa: %1 (bloqueada)") : qsTr("Faixa: %1")).arg(area.clipInfo.laneName || "")
                    font.pixelSize: 11
                    color: area.theme.ink
                }
                Text {
                    text: qsTr("Duração: %1 (arquivo: %2)").arg(audioTrack.timeText(area.clipInfo.length || 0)).arg(audioTrack.timeText(area.clipInfo.sourceDuration || 0))
                    font.pixelSize: 11
                    color: area.theme.ink
                }
            }
            Column { // posição exata: quadro + ms
                spacing: 3
                Text { text: qsTr("Começa no quadro"); font.pixelSize: 11; color: area.theme.inkSoft }
                Row {
                    spacing: 4
                    NumberField {
                        objectName: "audioClipFrame"
                        title: qsTr("Começa no quadro")
                        value: area.clipInfo.startFrame || 1
                        minimum: 1
                        maximum: editor.frameCount
                        onCommitted: (v) => audioTrack.setClipStart(area.clipInfo.id, audioTrack.timeOfFrame(v - 1) + (area.clipInfo.offsetMs || 0) / 1000)
                    }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: "+"; font.pixelSize: 12; color: area.theme.ink }
                    NumberField {
                        objectName: "audioClipOffset"
                        title: qsTr("Ajuste fino do começo")
                        value: Math.round(area.clipInfo.offsetMs || 0)
                        minimum: -600000
                        maximum: 600000
                        suffix: " ms"
                        onCommitted: (v) => audioTrack.setClipStart(area.clipInfo.id, audioTrack.timeOfFrame((area.clipInfo.startFrame || 1) - 1) + v / 1000)
                    }
                }
                Text { text: qsTr("em %1").arg(audioTrack.timeText(area.clipInfo.start || 0)); font.pixelSize: 10; color: area.theme.inkSoft }
            }
            Column {
                width: 180
                spacing: 2
                MiniSlider {
                    objectName: "audioClipGain"
                    width: parent.width
                    from: 0; to: 2; value: area.clipInfo.gain !== undefined ? area.clipInfo.gain : 1
                    text: qsTr("Volume %1%").arg(Math.round(value * 100))
                    onMoved: (v, dragging) => audioTrack.setClipGain(area.clipInfo.id, v, dragging)
                    onReleased: audioTrack.endDrag()
                }
                MiniSlider {
                    objectName: "audioClipFadeIn"
                    width: parent.width
                    from: 0; to: Math.max(0.01, area.clipInfo.length || 1); value: area.clipInfo.fadeIn || 0
                    text: qsTr("Fade in %1 s").arg(Atelier.number(value, 2))
                    onMoved: (v, dragging) => audioTrack.setClipFades(area.clipInfo.id, v, area.clipInfo.fadeOut, dragging)
                    onReleased: audioTrack.endDrag()
                }
                MiniSlider {
                    objectName: "audioClipFadeOut"
                    width: parent.width
                    from: 0; to: Math.max(0.01, area.clipInfo.length || 1); value: area.clipInfo.fadeOut || 0
                    text: qsTr("Fade out %1 s").arg(Atelier.number(value, 2))
                    onMoved: (v, dragging) => audioTrack.setClipFades(area.clipInfo.id, area.clipInfo.fadeIn, v, dragging)
                    onReleased: audioTrack.endDrag()
                }
            }
            Column { // keyframes de volume
                spacing: 3
                Text { text: qsTr("Keyframes de volume: %1").arg(area.clipInfo.keys ? area.clipInfo.keys.length : 0); font.pixelSize: 11; color: area.theme.ink }
                Row {
                    spacing: 4
                    Rectangle {
                        objectName: "audioKeyAddAtPlayhead"
                        width: addKey.implicitWidth + 14; height: 26; radius: 6
                        color: area.theme.orangeSoft
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Keyframe de volume na agulha")
                        Accessible.focusable: true
                        Accessible.onPressAction: addKeyArea.clicked(null)
                        Text { id: addKey; anchors.centerIn: parent; text: qsTr("+ na agulha"); font.pixelSize: 11; color: area.theme.ink }
                        MouseArea {
                            id: addKeyArea
                            anchors.fill: parent
                            onClicked: {
                                const rel = audioTrack.playhead - area.clipInfo.start
                                if (rel >= 0 && rel <= area.clipInfo.length) audioTrack.addVolumeKey(area.clipInfo.id, rel, 1.0)
                            }
                        }
                    }
                    Rectangle {
                        width: clearKeys.implicitWidth + 14; height: 26; radius: 6
                        color: area.theme.cream
                        border.width: 1
                        border.color: area.theme.panelEdge
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Limpar os keyframes de volume")
                        Accessible.focusable: true
                        Accessible.onPressAction: audioTrack.clearVolumeKeys(area.clipInfo.id)
                        Text { id: clearKeys; anchors.centerIn: parent; text: qsTr("Limpar"); font.pixelSize: 11; color: area.theme.ink }
                        MouseArea { anchors.fill: parent; onClicked: audioTrack.clearVolumeKeys(area.clipInfo.id) }
                    }
                }
                Row {
                    spacing: 3
                    Text { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Curva:"); font.pixelSize: 11; color: area.theme.ink }
                    Repeater {
                        model: [{ key: "linear", text: qsTr("Linear") }, { key: "smooth", text: qsTr("Suave") }, { key: "hold", text: qsTr("Degrau") }]
                        Rectangle {
                            readonly property bool on: !!(area.clipInfo.keys && area.clipInfo.keys.length > 0 && area.clipInfo.keys[0].curve === modelData.key)
                            width: c.implicitWidth + 12; height: 24; radius: 6
                            color: on ? area.theme.blue : area.theme.cream
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: qsTr("Curva: %1").arg(modelData.text)
                            Accessible.checkable: true
                            Accessible.checked: on
                            Accessible.focusable: true
                            Accessible.onPressAction: curveArea.clicked(null)
                            Text { id: c; anchors.centerIn: parent; text: modelData.text; font.pixelSize: 11; color: parent.on ? "white" : area.theme.ink }
                            MouseArea {
                                id: curveArea
                                anchors.fill: parent
                                onClicked: { // vale para todos os keyframes do clipe
                                    for (let i = 0; i < area.clipInfo.keys.length; ++i)
                                        audioTrack.setVolumeKeyCurve(area.clipInfo.id, i, modelData.key)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ================================================================== menu da faixa
    Rectangle {
        id: laneMenu
        objectName: "audioLaneMenu"
        property real lane: 0
        property int row: 0
        visible: false
        z: 50
        x: area.headerW - 20
        y: topBar.height + area.rulerH + row * area.laneH - lanesFlick.contentY + 10
        width: 190
        height: menuColumn.implicitHeight + 12
        radius: 10
        color: area.theme.paper
        border.width: 2
        border.color: area.theme.panelEdge
        Column {
            id: menuColumn
            x: 6
            y: 6
            width: parent.width - 12
            Repeater {
                model: [{ key: "up", text: qsTr("Mover para cima") }, { key: "down", text: qsTr("Mover para baixo") },
                        { key: "dup", text: qsTr("Duplicar faixa") }, { key: "group", text: qsTr("Grupo: \"Trilha\"") },
                        { key: "ungroup", text: qsTr("Tirar do grupo") }, { key: "remove", text: qsTr("Remover faixa") }]
                Rectangle {
                    objectName: "audioLaneMenu_" + modelData.key
                    width: parent.width
                    height: 30
                    radius: 6
                    color: menuArea.containsMouse ? area.theme.blueSoft : "transparent"
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: modelData.text
                    Accessible.focusable: true
                    Accessible.onPressAction: menuArea.clicked(null)
                    Text { anchors.verticalCenter: parent.verticalCenter; x: 6; text: modelData.text; font.pixelSize: 12; color: modelData.key === "remove" ? area.theme.danger : area.theme.ink }
                    MouseArea {
                        id: menuArea
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            const id = laneMenu.lane
                            if (modelData.key === "up") audioTrack.moveLane(id, laneMenu.row - 1)
                            else if (modelData.key === "down") audioTrack.moveLane(id, laneMenu.row + 1)
                            else if (modelData.key === "dup") audioTrack.duplicateLane(id)
                            else if (modelData.key === "group") audioTrack.setLaneGroup(id, "Trilha")
                            else if (modelData.key === "ungroup") audioTrack.setLaneGroup(id, "")
                            else if (modelData.key === "remove") audioTrack.removeLane(id)
                            laneMenu.visible = false
                        }
                    }
                }
            }
        }
    }

    // atalhos de teclado (computador)
    focus: visible
    Keys.onPressed: (e) => {
        if (e.key === Qt.Key_Delete || e.key === Qt.Key_Backspace) { audioTrack.deleteSelection(); e.accepted = true }
        else if (e.key === Qt.Key_S && !(e.modifiers & Qt.ControlModifier)) { audioTrack.splitAtPlayhead(); e.accepted = true }
        else if (e.key === Qt.Key_D && (e.modifiers & Qt.ControlModifier)) { audioTrack.duplicateSelection(); e.accepted = true }
        else if (e.key === Qt.Key_C && (e.modifiers & Qt.ControlModifier)) { audioTrack.copySelection(); e.accepted = true }
        else if (e.key === Qt.Key_X && (e.modifiers & Qt.ControlModifier)) { audioTrack.cutSelection(); e.accepted = true }
        else if (e.key === Qt.Key_V && (e.modifiers & Qt.ControlModifier)) { audioTrack.paste(); e.accepted = true }
        else if (e.key === Qt.Key_A && (e.modifiers & Qt.ControlModifier)) { audioTrack.selectAllClips(); e.accepted = true }
        else if (e.key === Qt.Key_G && (e.modifiers & Qt.ControlModifier)) {
            (e.modifiers & Qt.ShiftModifier) ? audioTrack.ungroupSelection() : audioTrack.groupSelection(); e.accepted = true
        }
        else if (e.key === Qt.Key_Space) { editor.playing ? editor.pause() : editor.play(); e.accepted = true }
        else if (e.key === Qt.Key_Escape) { area.closeRequested(); e.accepted = true }
    }
}
