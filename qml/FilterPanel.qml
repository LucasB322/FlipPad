import QtQuick
import QtQuick.Layouts

// Filtros e efeitos (V.3 fase 5). Escolher um filtro abre a pré-visualização no Stage; "Aplicar" grava (um passo no
// histórico) e "Cancelar" descarta. Com seleção, o filtro age só dentro dela (pixels); sem seleção, vira um efeito NÃO
// destrutivo na cadeia da camada, que pode ser ligado/desligado, removido ou aplicado definitivamente. Embaixo, a máscara
// da camada (recorte, alfa, luminância) sobre a camada de baixo. As regras ficam no SelectionController.
Rectangle {
    id: root
    readonly property Theme theme: Theme {}
    PaperPanel { seedKey: "FilterPanel" }
    // rótulos curtos dos botões (os completos vêm do controlador)
    readonly property var shortLabels: ({ "hsb": "Cor", "gaussian": "Desfoque", "noise": "Ruído", "sharpen": "Nitidez", "lens": "Lente" })
    signal closeRequested()

    radius: theme.radius
    color: "transparent" // o papel é o PaperPanel (ateliê)
    border.width: 0
    border.color: theme.panelEdge

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.margins: 12
        clip: true
        layer.enabled: true // recorta também os ícones vetoriais (o renderizador por software não recorta Shapes)
        contentHeight: content.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        Rectangle { // fundo opaco dentro da camada (sem ele a camada transparente sai preta no renderizador por software)
            width: flick.width
            height: Math.max(flick.height, content.implicitHeight)
            color: root.theme.panel
        }

        ColumnLayout {
            id: content
            width: parent.width
            spacing: 10
            RowLayout {
                Layout.fillWidth: true
                FlipIcon { name: "filter"; size: 22; color: root.theme.ink }
                Text { Layout.fillWidth: true; text: "Filtros e efeitos"; font.pixelSize: 17; font.bold: true; color: root.theme.ink }
                FlipButton { implicitWidth: 36; implicitHeight: 36; iconSize: 18; icon: "close"; onClicked: root.closeRequested() }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: selection.filterTypes
                    FlipButton {
                        objectName: "filterType_" + modelData
                        implicitHeight: 38
                        text: root.shortLabels[modelData]
                        active: selection.filtering && selection.filterType === modelData
                        onClicked: selection.filtering ? selection.filterType = modelData : selection.beginFilter(modelData)
                    }
                }
            }

            // --- filtro em edição ------------------------------------------------------------------------------
            ColumnLayout {
                visible: selection.filtering
                Layout.fillWidth: true
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    text: selection.filterLabels[selection.filterTypes.indexOf(selection.filterType)]
                    font.pixelSize: 14
                    font.bold: true
                    color: root.theme.ink
                }
                RowLayout {
                    spacing: 6
                    FlipButton {
                        objectName: "filterTargetSelection"
                        implicitHeight: 36
                        text: "Na seleção"
                        enabled: selection.hasSelection
                        active: selection.filterTarget === "selection"
                        onClicked: selection.filterTarget = "selection"
                    }
                    FlipButton {
                        objectName: "filterTargetLayer"
                        implicitHeight: 36
                        text: "Na camada"
                        active: selection.filterTarget === "layer"
                        onClicked: selection.filterTarget = "layer"
                    }
                }
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.pixelSize: 12
                    color: root.theme.inkSoft
                    text: selection.filterTarget === "layer"
                          ? "Efeito da camada: não muda o desenho (dá para desligar ou remover depois)."
                          : "Só dentro da seleção. Fora dela, nada muda."
                }
                Repeater {
                    model: selection.filterControls
                    ValueSlider { Layout.fillWidth: true; control: modelData }
                }
                RowLayout {
                    visible: selection.filterType === "noise"
                    spacing: 6
                    FlipButton { objectName: "noiseMonoToggle"; implicitHeight: 36; text: "Monocromático"; active: selection.monochrome; onClicked: selection.monochrome = !selection.monochrome }
                    FlipButton { implicitHeight: 36; text: "Variar"; onClicked: selection.reseedNoise() }
                }
                RowLayout {
                    spacing: 8
                    FlipButton { objectName: "filterCancelButton"; implicitHeight: 42; text: "Cancelar"; onClicked: selection.cancelFilter() }
                    FlipButton { objectName: "filterApplyButton"; implicitHeight: 42; primary: true; text: "Aplicar"; enabled: selection.filterAllowed; onClicked: selection.confirmFilter() }
                }
            }
            Text {
                objectName: "filterStatus"
                visible: selection.status !== ""
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: selection.status
                font.pixelSize: 12
                color: root.theme.danger
            }

            // --- cadeia de efeitos da camada atual ------------------------------------------------------------------
            Rectangle { Layout.fillWidth: true; height: 2; color: root.theme.panelEdge }
            Text { text: "Efeitos da camada"; font.pixelSize: 13; font.bold: true; color: root.theme.inkSoft }
            Text {
                visible: selection.layerEffects.length === 0
                text: "Nenhum efeito nesta camada."
                font.pixelSize: 12
                color: root.theme.inkSoft
            }
            Repeater {
                model: selection.layerEffects
                Rectangle {
                    Layout.fillWidth: true
                    height: 46
                    radius: 10
                    color: "white"
                    border.width: 1
                    border.color: root.theme.panelEdge
                    opacity: modelData.enabled ? 1.0 : 0.55
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 4
                        spacing: 4
                        Column {
                            Layout.fillWidth: true
                            Text { width: parent.width; text: modelData.label; elide: Text.ElideRight; font.pixelSize: 12; font.bold: true; color: root.theme.ink }
                            Text { width: parent.width; text: modelData.summary; elide: Text.ElideRight; font.pixelSize: 11; color: root.theme.inkSoft }
                        }
                        FlipButton {
                            objectName: "effectToggle" + index
                            implicitWidth: 36; implicitHeight: 36; iconSize: 18
                            icon: modelData.enabled ? "eye" : "eyeOff"
                            onClicked: selection.setLayerEffectEnabled(index, !modelData.enabled)
                        }
                        FlipButton {
                            objectName: "effectRemove" + index
                            implicitWidth: 36; implicitHeight: 36; iconSize: 18
                            icon: "trash"
                            danger: true
                            onClicked: selection.removeLayerEffect(index)
                        }
                    }
                }
            }
            FlipButton {
                objectName: "bakeEffectsButton"
                visible: selection.layerEffects.length > 0
                implicitHeight: 40
                text: "Aplicar definitivamente"
                onClicked: selection.bakeLayerEffects()
            }

            // --- máscara da camada -------------------------------------------------------------------------------
            Rectangle { Layout.fillWidth: true; height: 2; color: root.theme.panelEdge }
            Text { text: "Máscara (pela camada de baixo)"; font.pixelSize: 13; font.bold: true; color: root.theme.inkSoft }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: selection.maskModes
                    FlipButton {
                        objectName: "mask_" + modelData
                        implicitHeight: 36
                        text: selection.maskLabels[index]
                        enabled: modelData === "none" || selection.canMask
                        active: selection.layerMask === modelData
                        onClicked: selection.setLayerMask(modelData)
                    }
                }
            }
        }
    }
}
