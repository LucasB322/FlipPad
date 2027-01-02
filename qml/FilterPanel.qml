import QtQuick
import QtQuick.Layouts
import FlipPad 1.0

// Filtros e efeitos (V.3 fase 5; Mega Update, Parte 2: 24 efeitos em 4 grupos, chaves de animação). Escolher um efeito
// abre a pré-visualização no Stage; "Aplicar" grava (um passo no histórico) e "Cancelar" descarta. Com seleção, o filtro
// age só dentro dela (pixels); sem seleção, vira um efeito NÃO destrutivo na cadeia da camada, que pode ser ajustado e
// animado com chaves, ligado/desligado, removido ou aplicado definitivamente. Embaixo, a máscara da camada. As regras
// ficam no SelectionController (SelectionFilters.cpp e SelectionEffects.cpp) e no catálogo (EffectCatalog).
Rectangle {
    id: root
    readonly property Theme theme: Theme {}
    PaperPanel { seedKey: "FilterPanel" }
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
                Text { Layout.fillWidth: true; text: qsTr("Filtros e efeitos"); font.pixelSize: 17; font.bold: true; color: root.theme.ink }
                FlipButton { implicitWidth: 36; implicitHeight: 36; iconSize: 18; icon: "close"; onClicked: root.closeRequested() }
            }
            // grupos (Imagem, Artísticos, Animados, Linha viva) e os efeitos do grupo
            Flow {
                visible: selection.editingEffect < 0
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: selection.filterGroups
                    Item { // a aba de papel do grupo (ateliê de papel 3D): cor e ícone próprios; a escolhida fica erguida
                        objectName: "filterGroup_" + index
                        readonly property bool current: selection.filterGroup === modelData
                        readonly property var look: [["#BFD9F2", "image"], ["#F5A9B8", "palette"], ["#D9C8F5", "sparkle"],
                                                     ["#F7B7D2", "loop"]][index % 4]
                        width: groupText.implicitWidth + 44
                        height: 34
                        Accessible.role: Accessible.PageTab
                        Accessible.name: groupText.text
                        Accessible.checkable: true
                        Accessible.checked: current
                        Accessible.selectable: true
                        Accessible.selected: current
                        Accessible.focusable: true
                        Accessible.onPressAction: selection.filterGroup = modelData
                        PaperCard {
                            width: parent.width
                            height: parent.height
                            y: parent.current ? -3 : 0
                            Behavior on y { enabled: !gestures.reduceMotion; NumberAnimation { duration: 160; easing.type: Easing.OutBack; easing.overshoot: 2.4 } }
                            radius: 10
                            color: parent.current ? parent.look[0] : Qt.tint(parent.look[0], "#99FFFFFF")
                            edgeColor: parent.current ? "#231F20" : root.theme.panelEdge
                            edgeWidth: parent.current ? 1.8 : 1.2
                            wobble: 0.7
                            thickness: 3
                            press: groupTap.pressed ? 1 : (parent.current ? 0 : 0.45)
                            shadow: parent.current ? 2.2 : 0.8
                            highlight: parent.current
                            seedKey: "abaEfeito" + index
                            Row {
                                x: 10
                                y: (parent.height - 3 - parent.shadow - height) / 2 + parent.press * 3
                                spacing: 5
                                FlipIcon { anchors.verticalCenter: parent.verticalCenter; name: look[1]; size: 14; color: root.theme.ink }
                                Text {
                                    id: groupText
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: qsTr(modelData)
                                    font.pixelSize: 12
                                    font.bold: true
                                    color: root.theme.ink
                                }
                            }
                        }
                        TapHandler { id: groupTap; onTapped: selection.filterGroup = modelData }
                    }
                }
            }
            Flow {
                visible: selection.editingEffect < 0
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: selection.groupTypes
                    FlipButton {
                        objectName: "filterType_" + modelData
                        implicitHeight: 38
                        text: selection.groupLabels[index]
                        choice: true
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
                    objectName: "filterTitle"
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: selection.editingEffect >= 0 ? qsTr("Ajustar: %1").arg(selection.filterLabel) : selection.filterLabel
                    font.pixelSize: 14
                    font.bold: true
                    color: root.theme.ink
                }
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: selection.filterDescription
                    font.pixelSize: 12
                    color: root.theme.inkSoft
                }
                Flow { // Flow, não RowLayout: com uma fonte mais larga (DejaVu, por exemplo) os botões descem de linha
                    visible: selection.editingEffect < 0 && !selection.filterAnimated
                    Layout.fillWidth: true
                    spacing: 6
                    FlipButton {
                        objectName: "filterTargetSelection"
                        implicitHeight: 36
                        text: qsTr("Na seleção")
                        enabled: selection.hasSelection
                        choice: true
                        active: selection.filterTarget === "selection"
                        onClicked: selection.filterTarget = "selection"
                    }
                    FlipButton {
                        objectName: "filterTargetLayer"
                        implicitHeight: 36
                        text: qsTr("Na camada")
                        choice: true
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
                          ? qsTr("Efeito da camada: não muda o desenho (dá para desligar ou remover depois).")
                          : qsTr("Só dentro da seleção. Fora dela, nada muda.")
                }
                Repeater {
                    model: selection.filterControls
                    ValueSlider { Layout.fillWidth: true; control: modelData }
                }
                Flow {
                    visible: selection.filterSeeded
                    Layout.fillWidth: true
                    spacing: 6
                    FlipButton { objectName: "noiseMonoToggle"; visible: selection.filterType === "noise"; implicitHeight: 36; text: qsTr("Monocromático"); active: selection.monochrome; onClicked: selection.monochrome = !selection.monochrome }
                    FlipButton { objectName: "filterReseedButton"; implicitHeight: 36; icon: "replay"; text: qsTr("Variar"); onClicked: selection.reseedNoise() }
                }
                // cor do contorno (Cartoon Outline)
                Text { visible: selection.filterUsesColor; text: qsTr("Cor do contorno"); font.pixelSize: 12; color: root.theme.inkSoft }
                Flow {
                    visible: selection.filterUsesColor
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: selection.outlineColors
                        Rectangle {
                            objectName: "outlineColor_" + index
                            width: 30
                            height: 30
                            radius: 15
                            color: modelData
                            border.width: selection.filterColor === modelData ? 3 : 1
                            border.color: selection.filterColor === modelData ? root.theme.blueDark : root.theme.panelEdge
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: qsTr("Cor do contorno") + " " + (index + 1)
                            Accessible.checkable: true
                            Accessible.checked: selection.filterColor === modelData
                            Accessible.focusable: true
                            Accessible.onPressAction: selection.filterColor = modelData
                            MouseArea { anchors.fill: parent; onClicked: selection.filterColor = modelData }
                        }
                    }
                }

                // --- animação com chaves (keyframes): só na camada, nos efeitos com valores ------------------------------
                ColumnLayout {
                    objectName: "keySection"
                    visible: selection.filterKeyable
                    Layout.fillWidth: true
                    spacing: 6
                    Rectangle { Layout.fillWidth: true; height: 1; color: root.theme.panelEdge }
                    RowLayout {
                        Layout.fillWidth: true
                        FlipIcon { name: "keyframe"; size: 16; color: root.theme.ink }
                        Text {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: qsTr("Animar com chaves · quadro %1").arg(selection.currentFrameNumber)
                            font.pixelSize: 13
                            font.bold: true
                            color: root.theme.ink
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: root.theme.inkSoft
                        text: selection.filterKeys.length === 0
                              ? qsTr("Grave uma chave, vá para outro quadro e mude os valores: entre as chaves o efeito muda sozinho.")
                              : qsTr("Mexer num valor grava a chave deste quadro. Toque numa chave para ir até ela.")
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        // os botões ficam sempre no mesmo lugar (desabilitados quando não valem): nada pula na tela ao gravar uma
                        // chave ou trocar de quadro
                        FlipButton { objectName: "recordKeyButton"; implicitHeight: 36; icon: "keyframe"; text: qsTr("Gravar chave"); onClicked: selection.recordKey() }
                        FlipButton { objectName: "removeKeyButton"; implicitHeight: 36; text: qsTr("Apagar chave"); enabled: selection.keyHere; onClicked: selection.removeKey() }
                        FlipButton { objectName: "clearKeysButton"; implicitHeight: 36; text: qsTr("Tirar animação"); enabled: selection.filterKeys.length > 0; onClicked: selection.clearKeys() }
                    }
                    Flow {
                        visible: selection.filterKeys.length > 0
                        Layout.fillWidth: true
                        spacing: 4
                        Repeater {
                            model: selection.filterKeys
                            FlipButton {
                                objectName: "key_" + modelData.frame
                                implicitHeight: 30
                                implicitWidth: 44
                                text: modelData.label
                                active: modelData.current
                                onClicked: selection.goToKey(modelData.frame)
                            }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: selection.keyHere ? qsTr("Da chave deste quadro até a próxima:") : qsTr("Sem chave neste quadro.")
                        font.pixelSize: 11
                        color: root.theme.inkSoft
                    }
                    Flow {
                        objectName: "keyEaseRow"
                        Layout.fillWidth: true
                        spacing: 4
                        Repeater {
                            model: selection.keyEases
                            FlipButton {
                                objectName: "ease_" + modelData
                                implicitHeight: 30
                                text: selection.keyEaseLabels[index]
                                enabled: selection.keyHere
                                choice: true
                                active: selection.keyHere && selection.keyEase === modelData
                                onClicked: selection.keyEase = modelData
                            }
                        }
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    FlipButton { objectName: "filterCancelButton"; implicitHeight: 42; text: qsTr("Cancelar"); onClicked: selection.cancelFilter() }
                    FlipButton { objectName: "filterApplyButton"; implicitHeight: 42; primary: true; text: selection.editingEffect >= 0 ? qsTr("Gravar") : qsTr("Aplicar"); enabled: selection.filterAllowed; onClicked: selection.confirmFilter() }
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
            Text { text: qsTr("Efeitos da camada"); font.pixelSize: 13; font.bold: true; color: root.theme.inkSoft }
            Text {
                visible: selection.layerEffects.length === 0
                text: qsTr("Nenhum efeito nesta camada.")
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
                        FlipIcon { visible: modelData.animated; name: "wave"; size: 16; color: root.theme.blueDark }
                        Column {
                            Layout.fillWidth: true
                            Text { width: parent.width; text: modelData.label; elide: Text.ElideRight; font.pixelSize: 12; font.bold: true; color: root.theme.ink }
                            Text { width: parent.width; text: modelData.summary; elide: Text.ElideRight; font.pixelSize: 11; color: root.theme.inkSoft }
                        }
                        FlipButton {
                            objectName: "effectEdit" + index
                            implicitWidth: 36; implicitHeight: 36; iconSize: 18
                            icon: "settings"
                            active: selection.editingEffect === index
                            onClicked: selection.editLayerEffect(index)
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
                text: qsTr("Aplicar definitivamente")
                onClicked: selection.bakeLayerEffects()
            }

            // --- máscara da camada -------------------------------------------------------------------------------
            Rectangle { Layout.fillWidth: true; height: 2; color: root.theme.panelEdge }
            Text { text: qsTr("Máscara (pela camada de baixo)"); font.pixelSize: 13; font.bold: true; color: root.theme.inkSoft }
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
                        choice: true
                        active: selection.layerMask === modelData
                        onClicked: selection.setLayerMask(modelData)
                    }
                }
            }
        }
    }
}
