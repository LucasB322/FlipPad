import QtQuick
import QtQuick.Layouts
import FlipPad 1.0

// Camada de IMAGEM ou de VÍDEO (Mega Update, Parte 1): aparece ao escolher uma camada de mídia. Mover, escalar e girar
// com a mão é a caixa de transformação (botão "Ajustar na tela"); aqui ficam os números, o recorte, os quadros em que
// ela aparece, o trecho do vídeo, espelhar, tamanho original, caber no Stage e copiar/colar a camada. O arquivo original
// nunca muda: tudo pode ser refeito.
Rectangle {
    id: root
    objectName: "mediaLayerPanel"
    readonly property Theme theme: Theme {}
    readonly property bool video: mediaLayer.kind === "video"
    signal transformRequested()
    radius: theme.radius
    color: theme.paper
    border.width: 2
    border.color: theme.panelEdge
    implicitHeight: column.implicitHeight + 20

    Flickable { // em janelas baixas o painel rola (nada fica cortado)
        id: scroller
        objectName: "mediaPanelScroll"
        anchors.fill: parent
        anchors.margins: 2
        clip: true
        contentWidth: width
        contentHeight: column.implicitHeight + 16
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height

        ColumnLayout {
            id: column
            x: 8
            y: 8
            width: scroller.width - 16
            spacing: 6
            RowLayout {
                Layout.fillWidth: true
                FlipIcon { name: root.video ? "play" : "image"; size: 20; color: root.theme.ink }
                Text {
                    Layout.fillWidth: true
                    text: (root.video ? qsTr("Vídeo: ") : qsTr("Imagem: ")) + (mediaLayer.info.layerName || "")
                    elide: Text.ElideRight
                    font.pixelSize: 14
                    font.bold: true
                    color: root.theme.ink
                }
                FlipButton { objectName: "mediaPanelClose"; implicitWidth: 32; implicitHeight: 32; iconSize: 16; icon: "close"; onClicked: mediaLayer.hidePanel() }
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: (mediaLayer.info.format || "") + " " + (mediaLayer.info.width || 0) + " × " + (mediaLayer.info.height || 0)
                      + " · " + Math.round((mediaLayer.info.bytes || 0) / 1024) + " KB"
                      + (root.video ? " · " + audioTrack.timeText(mediaLayer.info.duration || 0) + " · " + Atelier.number(mediaLayer.info.frameRate || 0, 2) + " fps" : "")
                font.pixelSize: 11
                color: root.theme.inkSoft
            }
            FlipButton {
                objectName: "mediaTransformButton"
                Layout.fillWidth: true
                implicitHeight: 36
                text: qsTr("Ajustar na tela (mover, escalar, girar)")
                primary: true
                onClicked: root.transformRequested()
            }
            GridLayout { // posição e tamanho em números
                columns: 4
                columnSpacing: 4
                rowSpacing: 4
                Text { text: "X"; font.pixelSize: 11; color: root.theme.ink }
                NumberField { objectName: "mediaX"; title: qsTr("Posição X"); value: Math.round(mediaLayer.positionX); minimum: -100000; maximum: 100000; onCommitted: (v) => mediaLayer.setPosition(v, mediaLayer.positionY, false) }
                Text { text: "Y"; font.pixelSize: 11; color: root.theme.ink }
                NumberField { objectName: "mediaY"; title: qsTr("Posição Y"); value: Math.round(mediaLayer.positionY); minimum: -100000; maximum: 100000; onCommitted: (v) => mediaLayer.setPosition(mediaLayer.positionX, v, false) }
                Text { text: qsTr("Larg."); font.pixelSize: 11; color: root.theme.ink }
                NumberField { objectName: "mediaWidth"; title: qsTr("Largura"); value: Math.round(mediaLayer.widthPx); minimum: 1; maximum: 100000; onCommitted: (v) => mediaLayer.setSize(v, mediaLayer.heightPx, true, false) }
                Text { text: qsTr("Giro"); font.pixelSize: 11; color: root.theme.ink }
                NumberField { objectName: "mediaRotation"; title: qsTr("Giro"); value: Math.round(mediaLayer.rotation); minimum: -360; maximum: 360; suffix: "°"; onCommitted: (v) => mediaLayer.setRotation(v, false) }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                FlipButton { implicitWidth: 34; implicitHeight: 34; iconSize: 18; icon: "flipH"; active: mediaLayer.flippedH; onClicked: mediaLayer.flipHorizontal() }
                FlipButton { implicitWidth: 34; implicitHeight: 34; iconSize: 18; icon: "flipV"; active: mediaLayer.flippedV; onClicked: mediaLayer.flipVertical() }
                FlipButton { objectName: "mediaFitButton"; implicitHeight: 34; text: qsTr("Caber no Stage"); onClicked: mediaLayer.fitToStage() }
                FlipButton { objectName: "mediaResetButton"; implicitHeight: 34; text: qsTr("Tamanho original"); onClicked: mediaLayer.resetPlacement() }
            }
            Text { text: qsTr("Recortar"); font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
            MiniSlider {
                objectName: "mediaCropLeft"
                Layout.fillWidth: true
                from: 0; to: 0.95; value: mediaLayer.cropLeft
                text: qsTr("Esquerda %1%").arg(Math.round(value * 100))
                onMoved: (v, dragging) => mediaLayer.setCrop(v, mediaLayer.cropTop, mediaLayer.cropRight, mediaLayer.cropBottom, dragging)
                onReleased: mediaLayer.endDrag()
            }
            MiniSlider {
                objectName: "mediaCropRight"
                Layout.fillWidth: true
                from: 0; to: 0.95; value: mediaLayer.cropRight
                text: qsTr("Direita %1%").arg(Math.round(value * 100))
                onMoved: (v, dragging) => mediaLayer.setCrop(mediaLayer.cropLeft, mediaLayer.cropTop, v, mediaLayer.cropBottom, dragging)
                onReleased: mediaLayer.endDrag()
            }
            MiniSlider {
                objectName: "mediaCropTop"
                Layout.fillWidth: true
                from: 0; to: 0.95; value: mediaLayer.cropTop
                text: qsTr("Em cima %1%").arg(Math.round(value * 100))
                onMoved: (v, dragging) => mediaLayer.setCrop(mediaLayer.cropLeft, v, mediaLayer.cropRight, mediaLayer.cropBottom, dragging)
                onReleased: mediaLayer.endDrag()
            }
            MiniSlider {
                objectName: "mediaCropBottom"
                Layout.fillWidth: true
                from: 0; to: 0.95; value: mediaLayer.cropBottom
                text: qsTr("Embaixo %1%").arg(Math.round(value * 100))
                onMoved: (v, dragging) => mediaLayer.setCrop(mediaLayer.cropLeft, mediaLayer.cropTop, mediaLayer.cropRight, v, dragging)
                onReleased: mediaLayer.endDrag()
            }
            Text { text: qsTr("Quadros"); font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
            RowLayout {
                spacing: 4
                Text { text: qsTr("do"); font.pixelSize: 11; color: root.theme.ink }
                NumberField { objectName: "mediaStartFrame"; title: qsTr("Primeiro quadro"); value: mediaLayer.startFrame; minimum: 1; maximum: editor.frameCount; onCommitted: (v) => mediaLayer.setFrames(v, mediaLayer.frameCount) }
                Text { text: qsTr("por"); font.pixelSize: 11; color: root.theme.ink }
                NumberField { objectName: "mediaFrameCount"; title: qsTr("Quantos quadros"); value: mediaLayer.frameCount; minimum: 0; maximum: editor.frameCount; onCommitted: (v) => mediaLayer.setFrames(mediaLayer.startFrame, v) }
                Text { text: mediaLayer.frameCount === 0 ? qsTr("(até o fim)") : qsTr("quadros"); font.pixelSize: 11; color: root.theme.inkSoft }
            }
            ColumnLayout { // vídeo: o trecho do arquivo, a posição, o áudio e a rotoscopia
                visible: root.video
                Layout.fillWidth: true
                spacing: 2
                Text { // honesto: sem o FFmpeg, a camada fica vazia aqui, mas o arquivo continua no projeto
                    objectName: "mediaVideoUnsupported"
                    visible: !mediaLayer.videoSupported
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("Este aparelho ainda não mostra vídeo (precisa do FFmpeg das versões para computador). O arquivo continua guardado no projeto.")
                    font.pixelSize: 11
                    color: root.theme.danger
                }
                Text {
                    objectName: "mediaVideoTime"
                    visible: mediaLayer.videoSupported
                    text: mediaLayer.videoTime !== "" ? qsTr("Neste quadro: %1 do vídeo").arg(mediaLayer.videoTime) : qsTr("O vídeo não aparece neste quadro")
                    font.pixelSize: 11
                    color: root.theme.ink
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 4
                    FlipButton { objectName: "mediaSeparateAudio"; visible: mediaLayer.info.hasAudio === true; implicitHeight: 34; icon: "audio"; text: qsTr("Separar áudio"); onClicked: mediaLayer.separateAudio() }
                    FlipButton { objectName: "mediaRotoscope"; implicitHeight: 34; icon: "brushes"; text: qsTr("Preparar rotoscopia"); onClicked: mediaLayer.prepareRotoscope() }
                }
                MiniSlider {
                    objectName: "mediaTrimStart"
                    Layout.fillWidth: true
                    from: 0; to: Math.max(0.1, mediaLayer.info.duration || 1); value: mediaLayer.trimStart
                    text: qsTr("Começa em %1").arg(audioTrack.timeText(value))
                    onMoved: (v, dragging) => mediaLayer.setTrim(v, mediaLayer.trimEnd, dragging)
                    onReleased: mediaLayer.endDrag()
                }
                MiniSlider {
                    objectName: "mediaTrimEnd"
                    Layout.fillWidth: true
                    from: 0; to: Math.max(0.1, mediaLayer.info.duration || 1); value: mediaLayer.trimEnd
                    text: qsTr("Termina em %1").arg(audioTrack.timeText(value))
                    onMoved: (v, dragging) => mediaLayer.setTrim(mediaLayer.trimStart, v, dragging)
                    onReleased: mediaLayer.endDrag()
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                FlipButton { objectName: "mediaCopyLayer"; implicitHeight: 34; icon: "copy"; text: qsTr("Copiar camada"); onClicked: mediaLayer.copyLayer() }
                FlipButton { objectName: "mediaPasteLayer"; implicitHeight: 34; icon: "paste"; text: qsTr("Colar"); enabled: mediaLayer.canPaste; onClicked: mediaLayer.pasteLayer() }
            }
            Text {
                visible: mediaLayer.status !== ""
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: mediaLayer.status
                font.pixelSize: 11
                color: root.theme.danger
                MouseArea { anchors.fill: parent; onClicked: mediaLayer.clearStatus() }
            }
        }
    }
}
