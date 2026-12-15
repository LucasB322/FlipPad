import QtQuick
import QtQuick.Layouts

// Opções da importação (V.3 fase 7): imagem (destino e tamanho inicial), GIF animado (escala, camada, ponto de inserção,
// inserir ou pôr sobre os quadros, FPS sugerido), progresso com CANCELAR e a confirmação antes de substituir desenho.
// Tudo é do ImportController; aqui só se mostra e repassa.
Rectangle {
    id: root
    readonly property Theme theme: Theme {}
    PaperPanel { seedKey: "ImportPanel" }
    radius: theme.radius
    color: "transparent" // o papel é o PaperPanel (ateliê)
    border.width: 0
    border.color: theme.panelEdge
    implicitHeight: content.implicitHeight + 24

    ColumnLayout {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            FlipIcon { name: importer.mode === "image" ? "image" : importer.mode === "video" ? "play" : "gif"; size: 22; color: root.theme.ink }
            Text {
                Layout.fillWidth: true
                text: importer.mode === "image" ? "Adicionar imagem" : importer.mode === "video" ? "Adicionar vídeo"
                      : importer.mode === "confirm" ? "Substituir quadros?" : "Adicionar GIF animado"
                font.pixelSize: 17; font.bold: true; color: root.theme.ink
            }
            FlipButton { objectName: "importCloseButton"; implicitWidth: 36; implicitHeight: 36; iconSize: 18; icon: "close"; label: "Cancelar"; onClicked: importer.cancel() }
        }
        Text {
            Layout.fillWidth: true
            text: importer.fileName + (importer.summary !== "" ? " · " + importer.summary : "")
            wrapMode: Text.Wrap; font.pixelSize: 12; color: root.theme.inkSoft
        }

        // ---------------------------------------------------------------- imagem
        Text { visible: importer.mode === "image"; text: "Onde"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
        Flow {
            visible: importer.mode === "image"
            Layout.fillWidth: true
            spacing: 6
            FlipButton { objectName: "imageAsLayerButton"; implicitHeight: 38; text: "Camada de imagem (editável)"; active: importer.imageLayer; onClicked: importer.imageLayer = true }
            FlipButton { objectName: "imageToCelButton"; implicitHeight: 38; text: "Desenhar neste quadro"; active: !importer.imageLayer && !importer.newLayer; onClicked: importer.newLayer = false }
            FlipButton { objectName: "imageToLayerButton"; implicitHeight: 38; text: "Desenhar em camada nova"; active: !importer.imageLayer && importer.newLayer && !importer.allFrames; onClicked: { importer.allFrames = false; importer.newLayer = true } }
            FlipButton { objectName: "imageAllFramesButton"; implicitHeight: 38; text: "Desenhar em todos os quadros"; active: !importer.imageLayer && importer.allFrames; onClicked: importer.allFrames = true }
        }
        Text {
            visible: importer.mode === "image"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: importer.imageLayer ? "Uma camada de imagem a partir deste quadro: o arquivo original fica no projeto e dá para mover, escalar, girar, recortar e mudar os quadros depois."
                  : importer.newLayer ? (importer.allFrames ? "A mesma imagem em todos os quadros (sem copiar pixels): bom para fundos e cenários."
                                                         : "Uma camada só para a imagem, neste quadro.")
                                    : "Por cima do desenho da camada \"" + timeline.currentLayerName + "\" neste quadro."
            font.pixelSize: 11; color: root.theme.inkSoft
        }
        Text { visible: importer.mode === "image"; text: "Tamanho inicial"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
        Row {
            visible: importer.mode === "image"
            spacing: 6
            FlipButton { objectName: "imageFitButton"; implicitHeight: 38; text: "Caber no Stage"; active: importer.fitToStage; onClicked: importer.fitToStage = true }
            FlipButton { objectName: "imageOriginalButton"; implicitHeight: 38; text: "Tamanho real"; active: !importer.fitToStage; onClicked: importer.fitToStage = false }
        }

        // ---------------------------------------------------------------- GIF
        Text { visible: importer.mode === "gif"; text: "Escala"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
        Row {
            visible: importer.mode === "gif"
            spacing: 6
            FlipButton { objectName: "gifFitButton"; implicitHeight: 36; text: "Caber no Stage"; active: importer.gifFit; onClicked: importer.gifFit = true }
            FlipButton { objectName: "gifScaleButton"; implicitHeight: 36; text: importer.gifScale + "%"; active: !importer.gifFit; onClicked: importer.gifFit = false }
        }
        FlipSlider {
            objectName: "gifScaleSlider"
            visible: importer.mode === "gif" && !importer.gifFit
            Layout.fillWidth: true
            value: (importer.gifScale - 5) / 395
            onMoved: (v) => importer.gifScale = Math.round(5 + v * 395)
        }
        Text { visible: importer.mode === "gif"; text: "Camada"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
        Flow {
            visible: importer.mode === "gif"
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: importer.layerChoices
                FlipButton {
                    required property var modelData
                    objectName: "gifLayer_" + modelData.id
                    implicitHeight: 34
                    text: modelData.name
                    active: importer.gifLayer === modelData.id
                    onClicked: importer.gifLayer = modelData.id
                }
            }
        }
        Text { visible: importer.mode === "gif"; text: "Onde entram os quadros"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
        Row {
            visible: importer.mode === "gif"
            spacing: 6
            FlipButton { objectName: "gifInsertButton"; implicitHeight: 36; text: "Quadros novos"; active: !importer.gifReplace; onClicked: importer.gifReplace = false }
            FlipButton { objectName: "gifReplaceButton"; implicitHeight: 36; text: "Sobre os quadros"; active: importer.gifReplace; onClicked: importer.gifReplace = true }
        }
        Row {
            visible: importer.mode === "gif"
            spacing: 6
            Text { anchors.verticalCenter: parent.verticalCenter; text: importer.gifReplace ? "a partir do quadro" : "antes do quadro"; font.pixelSize: 13; color: root.theme.ink }
            FlipButton { objectName: "gifAtMinus"; implicitWidth: 34; implicitHeight: 34; iconSize: 16; icon: "minus"; onClicked: importer.gifAt = importer.gifAt - 1 }
            Text { objectName: "gifAtText"; anchors.verticalCenter: parent.verticalCenter; width: 36; horizontalAlignment: Text.AlignHCenter; text: importer.gifAt; font.pixelSize: 15; font.bold: true; color: root.theme.ink }
            FlipButton { objectName: "gifAtPlus"; implicitWidth: 34; implicitHeight: 34; iconSize: 16; icon: "plus"; onClicked: importer.gifAt = importer.gifAt + 1 }
            Text { anchors.verticalCenter: parent.verticalCenter; text: importer.gifAt === importer.gifAtMax && !importer.gifReplace ? "(no fim)" : ""; font.pixelSize: 12; color: root.theme.inkSoft }
        }
        FlipButton {
            objectName: "gifAdjustFpsButton"
            visible: importer.mode === "gif" && importer.gifSuggestedFps > 0
            implicitHeight: 36
            text: "Usar " + importer.gifSuggestedFps + " fps (durações exatas)"
            active: importer.gifAdjustFps
            onClicked: importer.gifAdjustFps = !importer.gifAdjustFps
        }
        Text {
            objectName: "gifInfoText"
            visible: importer.mode === "gif"
            Layout.fillWidth: true
            text: importer.gifInfo
            wrapMode: Text.Wrap; font.pixelSize: 12; color: root.theme.ink
        }
        Text {
            objectName: "gifWarningText"
            visible: importer.mode === "gif" && importer.gifWarning !== ""
            Layout.fillWidth: true
            text: importer.gifWarning
            wrapMode: Text.Wrap; font.pixelSize: 12; color: root.theme.danger
        }

        // ---------------------------------------------------------------- vídeo (Mega Update)
        Text {
            visible: importer.mode === "video"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: "Uma camada de vídeo a partir deste quadro, do tamanho do Stage. O arquivo original fica no projeto; desenhe por cima numa camada de desenho (rotoscopia)."
            font.pixelSize: 11; color: root.theme.inkSoft
        }
        FlipButton {
            objectName: "videoFramesToggle"
            visible: importer.mode === "video"
            Layout.fillWidth: true
            implicitHeight: 38
            text: "Criar quadros até o fim do vídeo"
            active: importer.videoFrames
            onClicked: importer.videoFrames = !importer.videoFrames
        }
        FlipButton {
            objectName: "videoAudioToggle"
            visible: importer.mode === "video" && importer.videoHasAudio
            Layout.fillWidth: true
            implicitHeight: 38
            text: "Separar o áudio numa faixa (alinhado)"
            active: importer.videoAudio
            onClicked: importer.videoAudio = !importer.videoAudio
        }
        // ---------------------------------------------------------------- decodificando / confirmação
        Rectangle {
            objectName: "importProgress"
            visible: importer.mode === "decoding"
            Layout.fillWidth: true
            Layout.preferredHeight: 14
            radius: 7
            color: root.theme.creamDark
            Rectangle { width: parent.width * importer.progress; height: parent.height; radius: 7; color: root.theme.blue }
        }
        Text {
            visible: importer.mode === "decoding"
            text: "Lendo quadros… " + Math.round(importer.progress * 100) + "%"
            font.pixelSize: 13; color: root.theme.ink
        }
        Text {
            objectName: "importConfirmText"
            visible: importer.mode === "confirm"
            Layout.fillWidth: true
            text: importer.confirmText
            wrapMode: Text.Wrap; font.pixelSize: 14; color: root.theme.ink
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 4
            spacing: 8
            Item { Layout.fillWidth: true }
            FlipButton { objectName: "importCancelButton"; implicitHeight: 42; text: "Cancelar"; onClicked: importer.cancel() }
            FlipButton {
                objectName: "importConfirmButton"
                visible: importer.mode !== "decoding"
                implicitHeight: 42
                primary: true
                danger: importer.mode === "confirm"
                text: importer.mode === "image" || importer.mode === "video" ? "Colocar" : importer.mode === "confirm" ? "Substituir" : "Importar"
                onClicked: importer.mode === "image" ? importer.placeImage() : importer.mode === "video" ? importer.placeVideo()
                           : importer.mode === "confirm" ? importer.confirmReplace() : importer.startGif()
            }
        }
    }
}
