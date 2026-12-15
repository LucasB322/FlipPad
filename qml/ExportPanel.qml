import QtQuick
import QtQuick.Layouts

// Janela de EXPORTAÇÃO (V.3 fase 8): prévia do resultado + barra de miniaturas navegável à esquerda (no celular, em
// cima), escolhas à direita (formato, resolução, reprodução, transparência e as do formato) e, embaixo, progresso,
// Cancelar e Exportar. Toda regra mora no ExportController; a prévia é gerada por ele com as escolhas atuais (nunca é
// uma captura da tela) e o xadrez atrás dela é só da interface.
Rectangle {
    id: root
    readonly property Theme theme: Theme {}
    PaperPanel { seedKey: "ExportPanel" }
    readonly property var o: exporter.options
    readonly property var info: exporter.info
    readonly property bool wide: width >= 760
    readonly property bool typing: customWidth.typing || customHeight.typing || loopCount.typing || paletteField.typing
                                   || stepDelay.typing || allDelays.typing || fileName.typing
    property bool actualSize: false
    signal closeRequested()

    radius: theme.radius
    color: "transparent" // o papel é o PaperPanel (ateliê)
    border.width: 0
    border.color: theme.panelEdge
    onVisibleChanged: visible ? exporter.open() : exporter.close()

    // ------------------------------------------------------------------ cabeçalho
    RowLayout {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 12
        spacing: 8
        FlipIcon { name: "export"; size: 22; color: root.theme.ink }
        Text { text: "Exportar"; font.pixelSize: 17; font.bold: true; color: root.theme.ink }
        Text {
            objectName: "exportSummary"
            Layout.fillWidth: true
            text: root.info.summary || ""
            elide: Text.ElideRight
            font.pixelSize: 12
            color: root.theme.inkSoft
        }
        FlipButton { objectName: "closeExportButton"; implicitWidth: 36; implicitHeight: 36; iconSize: 18; icon: "close"; label: "Fechar"; enabled: !exporter.busy; onClicked: root.closeRequested() }
    }

    // ------------------------------------------------------------------ prévia + miniaturas
    Item {
        id: previewArea
        x: 12
        y: header.y + header.height + 8
        width: root.wide ? Math.round((root.width - 36) * 0.56) : root.width - 24
        height: root.wide ? footer.y - y - 8 : Math.min(Math.round(root.height * 0.38), 330)

        Rectangle {
            id: previewFrame
            objectName: "exportPreview"
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: strip.top
            anchors.bottomMargin: 8
            radius: 10
            clip: true
            color: root.theme.creamDark
            border.width: 1
            border.color: root.theme.panelEdge
            Flickable {
                id: previewFlick
                anchors.fill: parent
                anchors.margins: 6
                contentWidth: root.actualSize ? Math.max(width, previewImage.implicitWidth) : width
                contentHeight: root.actualSize ? Math.max(height, previewImage.implicitHeight) : height
                interactive: root.actualSize
                clip: true
                Item {
                    width: previewFlick.contentWidth
                    height: previewFlick.contentHeight
                    // xadrez: só a interface o desenha, atrás da imagem (ela não o contém)
                    Image {
                        objectName: "exportChecker"
                        x: previewImage.x + (previewImage.width - previewImage.paintedWidth) / 2
                        y: previewImage.y + (previewImage.height - previewImage.paintedHeight) / 2
                        width: previewImage.paintedWidth
                        height: previewImage.paintedHeight
                        source: "image://flipexport/checker"
                        fillMode: Image.Tile
                        smooth: false
                    }
                    Image {
                        id: previewImage
                        objectName: "exportPreviewImage"
                        anchors.centerIn: parent
                        width: root.actualSize ? implicitWidth : parent.width
                        height: root.actualSize ? implicitHeight : parent.height
                        source: "image://flipexport/preview/" + exporter.previewRevision
                        fillMode: Image.PreserveAspectFit
                        smooth: !root.actualSize
                        cache: false
                    }
                }
            }
            Rectangle {
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.margins: 8
                radius: 6
                color: "#CC2B3040"
                width: previewLabel.implicitWidth + 14
                height: 24
                Text {
                    id: previewLabel
                    anchors.centerIn: parent
                    text: (exporter.previewBusy ? "Gerando prévia…  " : "") + "Quadro " + (root.info.stepFrame || 1)
                          + (root.info.stepReversed ? " (volta)" : "") + "  ·  " + (root.info.outputWidth || 0) + " × " + (root.info.outputHeight || 0)
                    font.pixelSize: 11
                    color: "white"
                }
            }
            FlipButton {
                objectName: "exportActualSize"
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 6
                implicitHeight: 30
                text: root.actualSize ? "Ajustar" : "100%"
                active: root.actualSize
                onClicked: root.actualSize = !root.actualSize
            }
        }
        ListView {
            id: strip
            objectName: "exportThumbnails"
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 96
            orientation: ListView.Horizontal
            spacing: 6
            clip: true
            model: root.info.stepCount || 0
            currentIndex: exporter.previewStep
            highlightFollowsCurrentItem: false
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
            Accessible.name: "Miniaturas da exportação"
            delegate: Rectangle {
                id: thumb
                required property int index
                readonly property real aspect: (root.info.outputWidth || 1) / Math.max(1, root.info.outputHeight || 1)
                readonly property int imageWidth: Math.max(40, Math.min(120, Math.round(72 * aspect)))
                readonly property int imageHeight: Math.min(72, Math.round(imageWidth / aspect))
                width: imageWidth + 8
                height: strip.height
                radius: 8
                color: index === exporter.previewStep ? root.theme.blueSoft : "white"
                border.width: index === exporter.previewStep ? 2 : 1
                border.color: index === exporter.previewStep ? root.theme.blue : root.theme.panelEdge
                Accessible.role: Accessible.Button
                Accessible.name: "Passo " + (index + 1) + ": quadro " + exporter.stepLabel(index)
                Image {
                    x: 4
                    y: 4 + (72 - thumb.imageHeight) / 2
                    width: thumb.imageWidth
                    height: thumb.imageHeight
                    source: "image://flipexport/checker"
                    fillMode: Image.Tile
                }
                Image {
                    x: 4
                    y: 4 + (72 - thumb.imageHeight) / 2
                    width: thumb.imageWidth
                    height: thumb.imageHeight
                    source: "image://flipexport/thumb/" + exporter.thumbRevision + "/" + thumb.index
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: false
                }
                Text {
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 3
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: (exporter.stepReversed(thumb.index) ? "↩ " : "") + (root.o ? exporter.stepLabel(thumb.index) : "")
                    font.pixelSize: 10
                    color: root.theme.ink
                }
                MouseArea { anchors.fill: parent; onClicked: exporter.previewStep = thumb.index }
            }
        }
    }

    // ------------------------------------------------------------------ escolhas
    Flickable {
        id: settingsFlick
        objectName: "exportSettings"
        x: root.wide ? previewArea.x + previewArea.width + 12 : 12
        y: root.wide ? previewArea.y : previewArea.y + previewArea.height + 8
        width: root.wide ? root.width - x - 12 : root.width - 24
        height: footer.y - y - 8
        contentHeight: settings.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: settings
            width: settingsFlick.width - 4
            spacing: 12

            ExportChoice {
                title: "Formato"
                key: "kind"
                current: root.o.kind
                model: [{id: "video", label: "Vídeo", enabled: root.info.videoAvailable === true},
                        {id: "gif", label: "GIF"}, {id: "image", label: "Quadro atual"}, {id: "sequence", label: "Sequência"}]
            }
            Text {
                visible: root.info.videoAvailable !== true
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: root.info.videoReason || ""
                font.pixelSize: 11
                color: root.theme.inkSoft
            }

            // ---- resolução
            ExportChoice {
                title: "Resolução"
                key: "resolution"
                current: root.o.resolution
                model: [{id: "document", label: "Documento"}, {id: "480p", label: "480p"}, {id: "720p", label: "720p"},
                        {id: "1080p", label: "1080p"}, {id: "4k", label: "4K"}, {id: "custom", label: "Personalizada"}]
            }
            RowLayout {
                visible: root.o.resolution === "custom"
                spacing: 6
                ExportField {
                    id: customWidth
                    objectName: "exportCustomWidth"
                    text: String(root.info.outputWidth || "")
                    suffix: "px"
                    placeholder: "Largura"
                    maximum: 8192
                    onCommitted: (v) => exporter.set("customWidth", parseInt(v) || 0)
                }
                Text { text: "×"; color: root.theme.inkSoft }
                ExportField {
                    id: customHeight
                    objectName: "exportCustomHeight"
                    text: String(root.info.outputHeight || "")
                    suffix: "px"
                    placeholder: "Altura"
                    maximum: 8192
                    onCommitted: (v) => exporter.set("customHeight", parseInt(v) || 0)
                }
            }
            Text {
                objectName: "exportSizeText"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: "Saída " + (root.info.outputWidth || 0) + " × " + (root.info.outputHeight || 0) + " px, na proporção do documento ("
                      + (root.info.documentWidth || 0) + " × " + (root.info.documentHeight || 0) + ")."
                      + (root.info.upscaled ? " Maior que o documento: o desenho é ampliado e pode ficar suave." : "")
                font.pixelSize: 11
                color: root.info.upscaled ? root.theme.danger : root.theme.inkSoft
            }

            // ---- reprodução
            ExportChoice {
                visible: root.o.kind !== "image"
                title: "Reprodução"
                key: "playback"
                current: root.o.playback
                model: [{id: "oneshot", label: "One Shot"}, {id: "pingpong", label: "Ping Pong"}]
            }
            ExportChoice {
                visible: root.o.kind === "gif"
                title: "Laço"
                key: "gifLoop"
                current: root.o.gifLoop
                model: [{id: "forever", label: "Repetir sempre"}, {id: "once", label: "Tocar uma vez"}, {id: "count", label: "Tocar N vezes"}]
            }
            ExportField {
                id: loopCount
                visible: root.o.kind === "gif" && root.o.gifLoop === "count"
                text: String(root.o.gifLoopCount)
                suffix: "vezes"
                maximum: 1000
                onCommitted: (v) => exporter.set("gifLoopCount", parseInt(v) || 2)
            }

            // ---- transparência
            FlipButton {
                objectName: "transparentToggle"
                implicitHeight: 36
                text: root.o.transparent ? "✓ Fundo transparente" : "Fundo: papel"
                active: root.o.transparent
                enabled: root.info.transparencyAvailable === true && !exporter.busy
                onClicked: exporter.set("transparent", !root.o.transparent)
            }
            Text {
                visible: root.info.transparencyAvailable !== true
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: root.info.transparencyReason || ""
                font.pixelSize: 11
                color: root.theme.inkSoft
            }

            // ---- vídeo
            ColumnLayout {
                visible: root.o.kind === "video"
                Layout.fillWidth: true
                spacing: 10
                ExportChoice { title: "Contêiner"; key: "container"; current: root.o.container; model: root.info.containers || [] }
                ExportChoice { title: "Codec"; key: "codec"; current: root.o.codec; model: root.info.codecs || [] }
                ExportChoice {
                    visible: root.o.codec === "prores"
                    title: "Perfil ProRes"
                    key: "proresProfile"
                    current: root.o.proresProfile
                    model: root.info.proresProfiles || []
                }
                ExportChoice {
                    visible: root.o.codec !== "prores"
                    title: "Qualidade"
                    key: "quality"
                    current: root.o.quality
                    model: [{id: "low", label: "Baixa"}, {id: "medium", label: "Média"}, {id: "high", label: "Alta"}, {id: "max", label: "Máxima"}]
                }
                ExportChoice { title: "Áudio"; key: "audioCodec"; current: root.o.audioCodec; model: root.info.audioCodecs || [] }
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: root.info.hasAudioTrack ? "Faixa: " + root.info.audioName + " (sincronizada pelos quadros)"
                                                  : "O projeto não tem faixa de áudio: o vídeo sai sem som."
                    font.pixelSize: 11
                    color: root.theme.inkSoft
                }
            }

            // ---- GIF
            ColumnLayout {
                visible: root.o.kind === "gif"
                Layout.fillWidth: true
                spacing: 10
                ExportChoice {
                    title: "Paleta"
                    key: "gifPaletteMode"
                    current: root.o.gifPaletteMode
                    model: [{id: "adaptive", label: "Automática"}, {id: "custom", label: "Personalizada"}]
                }
                Text {
                    visible: root.o.gifPaletteMode === "adaptive"
                    text: "Cores: " + root.o.gifColors
                    font.pixelSize: 12
                    font.bold: true
                    color: root.theme.inkSoft
                }
                FlipSlider {
                    objectName: "gifColorsSlider"
                    visible: root.o.gifPaletteMode === "adaptive"
                    Layout.fillWidth: true
                    value: (root.o.gifColors - 2) / 254
                    onMoved: (v) => exporter.set("gifColors", Math.round(2 + v * 254))
                }
                ExportField {
                    id: paletteField
                    objectName: "gifPaletteField"
                    visible: root.o.gifPaletteMode === "custom"
                    Layout.fillWidth: true
                    numeric: false
                    text: root.o.gifPalette
                    placeholder: "#000000 #ffffff #ff3b30 …"
                    onCommitted: (v) => exporter.set("gifPalette", v)
                }
                Text {
                    visible: root.o.gifPaletteMode === "custom"
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: root.info.gifPaletteCount + " cores (2 a 256)" + (root.info.gifPaletteError ? " — " + root.info.gifPaletteError : "")
                    font.pixelSize: 11
                    color: root.info.gifPaletteError ? root.theme.danger : root.theme.inkSoft
                }
                Text {
                    visible: root.o.transparent
                    text: "Limiar de alfa: " + root.o.gifAlphaThreshold + " (abaixo disso = transparente)"
                    font.pixelSize: 12
                    font.bold: true
                    color: root.theme.inkSoft
                }
                FlipSlider {
                    visible: root.o.transparent
                    Layout.fillWidth: true
                    value: (root.o.gifAlphaThreshold - 1) / 254
                    onMoved: (v) => exporter.set("gifAlphaThreshold", Math.round(1 + v * 254))
                }
                ExportChoice {
                    title: "Dithering"
                    key: "gifDither"
                    current: root.o.gifDither
                    model: [{id: "none", label: "Nenhum"}, {id: "floyd", label: "Floyd-Steinberg"}, {id: "ordered", label: "Ordenado"}]
                }
                Text {
                    visible: root.o.gifDither === "ordered"
                    text: "Intensidade: " + root.o.gifDitherStrength + "%"
                    font.pixelSize: 12
                    font.bold: true
                    color: root.theme.inkSoft
                }
                FlipSlider {
                    objectName: "gifDitherSlider"
                    visible: root.o.gifDither === "ordered"
                    Layout.fillWidth: true
                    value: root.o.gifDitherStrength / 100
                    onMoved: (v) => exporter.set("gifDitherStrength", Math.round(v * 100))
                }
                ExportChoice {
                    title: "Duração dos quadros"
                    key: "gifTiming"
                    current: root.o.gifTiming
                    model: [{id: "auto", label: "Pelo FPS (" + (root.info.fps || 0) + " fps)"}, {id: "custom", label: "Personalizada"}]
                }
                RowLayout {
                    visible: root.o.gifTiming === "custom"
                    spacing: 6
                    Text { text: "Quadro " + (root.info.stepFrame || 1) + ":"; font.pixelSize: 12; color: root.theme.ink }
                    ExportField {
                        id: stepDelay
                        objectName: "gifStepDelay"
                        text: String(root.info.stepDelayMs || 0)
                        suffix: "ms"
                        maximum: 60000
                        onCommitted: (v) => exporter.setStepDelay(parseInt(v) || 100)
                    }
                    Text { text: "Todos:"; font.pixelSize: 12; color: root.theme.ink }
                    ExportField {
                        id: allDelays
                        text: String(root.o.gifDefaultDelay)
                        suffix: "ms"
                        maximum: 60000
                        onCommitted: (v) => exporter.setAllDelays(parseInt(v) || 100)
                    }
                }
            }

            // ---- imagens
            ColumnLayout {
                visible: root.o.kind === "image" || root.o.kind === "sequence"
                Layout.fillWidth: true
                spacing: 10
                ExportChoice { title: "Formato de imagem"; key: "imageFormat"; current: root.o.imageFormat; model: root.info.imageFormats || [] }
                Text {
                    visible: root.o.imageFormat === "jpg" || root.o.imageFormat === "webp"
                    text: "Qualidade do " + (root.o.imageFormat === "webp" ? "WebP" : "JPG") + ": " + root.o.jpegQuality
                          + (root.o.imageFormat === "webp" && root.o.jpegQuality === 100 ? " (sem perdas)" : "")
                    font.pixelSize: 12
                    font.bold: true
                    color: root.theme.inkSoft
                }
                FlipSlider {
                    visible: root.o.imageFormat === "jpg"
                    Layout.fillWidth: true
                    value: (root.o.jpegQuality - 1) / 99
                    onMoved: (v) => exporter.set("jpegQuality", Math.round(1 + v * 99))
                }
                FlipButton {
                    visible: root.o.kind === "sequence"
                    implicitHeight: 34
                    text: root.o.expandHolds ? "Um arquivo por tick (respeita as exposições)" : "Um arquivo por quadro"
                    active: root.o.expandHolds
                    onClicked: exporter.set("expandHolds", !root.o.expandHolds)
                }
            }

            // ---- destino
            Text { text: "Nome"; font.pixelSize: 12; font.bold: true; color: root.theme.inkSoft }
            ExportField {
                id: fileName
                objectName: "exportFileName"
                Layout.fillWidth: true
                numeric: false
                text: root.o.fileName
                placeholder: "Nome do projeto"
                onCommitted: (v) => exporter.set("fileName", v)
            }
            Text {
                objectName: "exportTarget"
                Layout.fillWidth: true
                wrapMode: Text.WrapAnywhere
                text: "Destino: " + (root.info.target || "")
                font.pixelSize: 11
                color: root.theme.inkSoft
            }
        }
    }

    // ------------------------------------------------------------------ rodapé
    ColumnLayout {
        id: footer
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 12
        spacing: 6
        Text {
            objectName: "exportError"
            visible: text !== "" && !exporter.busy
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: root.info.error || ""
            font.pixelSize: 12
            color: root.theme.danger
        }
        Text {
            visible: text !== "" && !exporter.busy && (root.info.error || "") === ""
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: root.info.notes || ""
            font.pixelSize: 11
            color: root.theme.inkSoft
        }
        Rectangle {
            objectName: "exportProgress"
            visible: exporter.busy
            Layout.fillWidth: true
            height: 12
            radius: 6
            color: "white"
            border.width: 1
            border.color: root.theme.panelEdge
            Rectangle { width: parent.width * exporter.progress; height: parent.height; radius: 6; color: root.theme.blue }
        }
        Text {
            objectName: "exportStatus"
            visible: text !== ""
            Layout.fillWidth: true
            wrapMode: Text.WrapAnywhere
            maximumLineCount: 3
            elide: Text.ElideRight
            text: exporter.busy ? exporter.stageText : exporter.status
            font.pixelSize: 12
            color: root.theme.ink
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Item { Layout.fillWidth: true }
            FlipButton {
                objectName: "cancelExportButton"
                implicitHeight: 44
                text: "Cancelar"
                onClicked: exporter.busy ? exporter.cancel() : root.closeRequested()
            }
            FlipButton {
                objectName: "startExportButton"
                implicitHeight: 44
                primary: true
                icon: "export"
                iconSize: 20
                text: "Exportar"
                enabled: root.info.canExport === true && !exporter.busy
                onClicked: exporter.startExport()
            }
        }
    }
}
