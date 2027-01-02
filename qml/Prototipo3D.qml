import QtQuick
import QtQuick.Shapes
import FlipPad 1.0

// PROTÓTIPO 3D DO EDITOR (dez/2026) — para aprovar ANTES de aplicar ao resto do aplicativo.
//
// A mesma composição das imagens de referência (logo + projeto + botões em cima; estojo de ferramentas e pincel à
// esquerda; Stage no meio; camadas à direita; caderno de animação embaixo), mas cada coisa é um OBJETO: papelão ondulado
// (com a parede das ondas), cartolina, folhas empilhadas, madeira clara e espiral de arame, todos com espessura,
// altura e sombra projetada pela mesma luz (do alto à esquerda). Ver CraftItems.h (C++) e CraftBox/CraftButton/CraftLift.
//
// A demonstração (15,6 s) é uma função do tempo `t`: gravada quadro a quadro (demoTime >= 0, determinística) ou tocada
// ao vivo (o relógio corre ao abrir; os botões repetem cada trecho). Conteúdo de exemplo: nada aqui mexe em projetos.
Item {
    id: root
    objectName: "prototipo3d"
    width: 1344
    height: 756
    property real demoTime: -1
    readonly property bool live: demoTime < 0
    property real clock: 0
    readonly property real t: live ? clock : demoTime
    readonly property real demoLength: 15.6
    readonly property bool phone: width < 560
    property int selectedTool: 0
    signal closeRequested()

    // ao vivo: um trecho da demonstração (de a até b segundos)
    readonly property var play: (a, b) => {
        player.stop();
        player.from = a;
        player.to = b;
        player.duration = Math.max(1, (b - a) * 1000);
        player.start();
    }
    NumberAnimation { id: player; target: root; property: "clock"; from: 0; to: root.demoLength; duration: root.demoLength * 1000 }
    Component.onCompleted: if (live) player.start()

    // ------------------------------------------------------------ a demonstração, em função do tempo
    readonly property real landStage: Craft.back(t, 0.05, 0.6)       // A: cada grupo pousa na mesa
    readonly property real landNotebook: Craft.back(t, 0.15, 0.7)
    readonly property real landTools: Craft.back(t, 0.28, 0.82)
    readonly property real landBrush: Craft.back(t, 0.38, 0.92)
    readonly property real landLayers: Craft.back(t, 0.48, 1.02)
    readonly property real landTop: Craft.back(t, 0.58, 1.12)
    readonly property real popButtons: Craft.back(t, 0.95, 1.5)
    readonly property real pressNew: Craft.pulse(t, 1.9, 1.97, 2.08, 2.34)   // B: botões afundam
    readonly property real pressSave: Craft.pulse(t, 2.2, 2.27, 2.38, 2.64)
    readonly property int tool: live ? selectedTool : (t < 3.05 ? 0 : 1)  // C: outra ferramenta sobe do estojo
    readonly property real drawer: Craft.back(t, 3.7, 4.25) * (1 - Craft.ramp(t, 5.5, 6.0)) // D: a gaveta desliza
    readonly property real fold: Craft.ramp(t, 6.2, 6.75) * (1 - Craft.back(t, 7.5, 8.2))   // E: a janela dobra e volta
    readonly property real cardLift: Craft.pulse(t, 8.4, 8.7, 9.45, 9.85)                   // F: um cartão levanta
    readonly property real cardMove: Craft.ramp(t, 8.75, 9.4)
    readonly property real pageTurn: Craft.ramp(t, 10.1, 11.2)                              // G: a folha vira
    readonly property real frameMove: Craft.back(t, 11.5, 12.1)                             // H: o quadro anda
    readonly property real collapse: Craft.ramp(t, 12.6, 13.3) * (1 - Craft.back(t, 14.2, 15.0)) // I: o caderno fecha

    // ------------------------------------------------------------ composição (computador e celular em pé)
    readonly property real m: phone ? 6 : 10
    readonly property real topH: phone ? 48 : 56
    readonly property real notebookFull: phone ? Math.max(150, height * 0.25) : Math.max(230, height * 0.385)
    readonly property real notebookSpace: notebookFull * (1 - collapse) + 40 * collapse
    readonly property real midTop: m + topH + (phone ? 22 : 30)
    readonly property real rowH: 56
    readonly property real phoneRows: phone ? 3 * (rowH + 12) : 0
    readonly property real midBottom: height - m - notebookSpace - (phone ? phoneRows + 22 : 30)
    readonly property real toolsW: 100
    readonly property real brushW: 184
    readonly property real layersW: Math.min(300, width * 0.22)
    readonly property real stageX: phone ? m + 4 : m + toolsW + 16 + brushW + 18
    readonly property real stageW: phone ? width - 2 * m - 12 : width - stageX - layersW - m - 22
    readonly property real stageY: midTop
    readonly property real stageH: midBottom - midTop

    // a mesa: uma folha grande de papel artesanal bege, com fibras e a luz caindo para as bordas (foto de perto)
    TextureItem {
        anchors.fill: parent
        kind: "papel"
        color: "#E9D5B1"
        strength: 1.3
    }
    Shape { // a luz da luminária: um círculo quente no meio, as bordas da mesa mais escuras
        anchors.fill: parent
        ShapePath {
            strokeColor: "transparent"
            fillGradient: RadialGradient {
                centerX: root.width * 0.42; centerY: root.height * 0.3
                centerRadius: Math.max(root.width, root.height) * 0.85
                focalX: centerX; focalY: centerY
                GradientStop { position: 0.0; color: "#1CFFF4DC" }
                GradientStop { position: 0.5; color: "#00000000" }
                GradientStop { position: 1.0; color: "#3A3C2008" }
            }
            PathSvg { path: "M 0 0 L " + root.width + " 0 L " + root.width + " " + root.height + " L 0 " + root.height + " Z" }
        }
    }

    // ------------------------------------------------------------ o caderno de animação (timeline)
    Item {
        id: notebookArea
        objectName: "protoNotebook"
        x: root.m
        width: root.width - 2 * root.m
        height: root.notebookFull
        y: root.height - root.m - root.notebookFull + (root.notebookFull - 40) * root.collapse
        z: 2
        // o caderno deita para longe (a borda de cima se afasta da câmera) e desce, como uma tampa que fecha
        transform: Rotation {
            origin.x: notebookArea.width / 2
            origin.y: notebookArea.height
            axis { x: 1; y: 0; z: 0 }
            angle: 58 * root.collapse
        }
        opacity: 1 - 0.85 * Craft.ramp(root.collapse, 0.55, 1.0)

        CraftLift {
            anchors.fill: parent
            height3d: 46 * (1 - root.landNotebook)
            opacity: Craft.ramp(root.t, 0.15, 0.27)
            radius: 16

            // a capa de papelão por baixo (mais larga, com as ondas na parede)
            CraftBox {
                id: cover
                objectName: "capaDoCaderno"
                anchors.fill: parent
                anchors.topMargin: 12
                anchors.bottomMargin: root.phone ? 10 : 16
                material: "papelao"
                thickness: root.phone ? 12 : 18
                roughness: 1.6
                radius: 16
            }
            // divisórias de cartolina saindo pela direita, entre as folhas e a capa
            Repeater {
                model: root.phone ? [] : [["#F3C35B", "Quadros"], ["#8DBF7A", "Som"], ["#E99A7C", "Notas"]]
                CraftBox {
                    required property int index
                    required property var modelData
                    objectName: "divisoria" + index
                    x: pages.x + pages.width - 30
                    y: pages.y + 36 + index * 52
                    width: 64
                    height: 40
                    material: "cartolina"
                    color: modelData[0]
                    thickness: 3
                    radius: 8
                    Text {
                        x: 34
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData[1]
                        rotation: 90
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        color: "#4A3B28"
                        transformOrigin: Item.Center
                    }
                }
            }
            // as folhas empilhadas (cada uma um pouco fora do lugar: a pilha aparece embaixo e à direita)
            Repeater {
                model: 3
                CraftBox {
                    required property int index
                    objectName: "folhaDeBaixo" + index
                    x: pages.x + (3 - index) * 2.6 - 1
                    y: pages.y + (3 - index) * 3.2
                    width: pages.width
                    height: pages.height
                    material: "folha"
                    thickness: 2.2
                    sheets: 2
                    radius: 10
                    rotation: [0.35, -0.25, 0.2][index]
                    shadowStrength: 0.75
                }
            }
            CraftBox {
                id: pages
                objectName: "folhaDeCima"
                x: root.phone ? 10 : 14
                y: 4
                width: parent.width - (root.phone ? 26 : 70)
                height: parent.height - (root.phone ? 44 : 58)
                material: "folha"
                thickness: 3
                sheets: 3
                radius: 10
                shadowStrength: 0.8

                // a folha de cima: o conteúdo da timeline (fica na folha e vira com ela)
                Item {
                    id: pageContent
                    anchors.fill: parent

                    // pauta suave (folha de caderno)
                    Repeater {
                        model: Math.max(0, Math.floor((pageContent.height - 40) / 24))
                        Rectangle {
                            required property int index
                            x: 10
                            width: pageContent.width - 20
                            y: 44 + index * 24
                            height: 1
                            color: "#2E8FB3D9"
                        }
                    }

                    // a barra de reprodução: um suporte de papelão apoiado na folha, com botões de cartolina
                    CraftBox {
                        id: playbackHolder
                        objectName: "suporteDaReproducao"
                        visible: !root.phone
                        x: 20
                        y: 28
                        width: Math.min(560, pageContent.width * 0.5)
                        height: 52
                        material: "papelao"
                        thickness: 11
                        roughness: 1.2
                        radius: 12
                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            x: 8
                            spacing: 8
                            CraftButton { width: 44; height: 40; icon: "rewind"; scale: root.popButtons }
                            CraftButton { width: 58; height: 40; icon: "play"; primary: true; scale: root.popButtons }
                            CraftButton { width: 44; height: 40; icon: "replay"; scale: root.popButtons }
                            CraftButton { width: 40; height: 40; text: "‹"; fontSize: 22; scale: root.popButtons }
                            CraftBox { // o número do quadro numa etiqueta de papel
                                width: 92
                                height: 40
                                material: "folha"
                                thickness: 2
                                radius: 8
                                sheets: 2
                                Text {
                                    anchors.centerIn: parent
                                    text: (2 + Math.round(root.frameMove)) + " / 4"
                                    font.pixelSize: 17
                                    font.weight: Font.Bold
                                    color: "#3A3128"
                                }
                            }
                            CraftButton { width: 40; height: 40; text: "›"; fontSize: 22; scale: root.popButtons }
                        }
                    }
                    CraftBox {
                        objectName: "suporteDoRitmo"
                        visible: !root.phone
                        x: pageContent.width - width - 20
                        y: 28
                        width: 300
                        height: 52
                        material: "papelao"
                        thickness: 11
                        roughness: 1.2
                        radius: 12
                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            x: 8
                            spacing: 6
                            CraftButton { width: 40; height: 38; icon: "oneshot"; scale: root.popButtons }
                            CraftButton { width: 40; height: 38; icon: "loop"; active: true; scale: root.popButtons }
                            CraftButton { width: 40; height: 38; icon: "pingpong"; scale: root.popButtons }
                            CraftButton { width: 36; height: 38; icon: "minus"; scale: root.popButtons }
                            Text {
                                width: 58
                                anchors.verticalCenter: parent.verticalCenter
                                horizontalAlignment: Text.AlignHCenter
                                text: "12 fps"
                                font.pixelSize: 15
                                font.weight: Font.Bold
                                color: "#3A3128"
                            }
                            CraftButton { width: 36; height: 38; icon: "plus"; scale: root.popButtons }
                        }
                    }

                    // a grade: abas de camada (cartolina com espessura) e as células como folhinhas
                    Item {
                        id: grid
                        x: root.phone ? 8 : 20
                        y: root.phone ? 12 : 98
                        width: pageContent.width - x - (root.phone ? 8 : 20)
                        height: pageContent.height - y - 12
                        readonly property var layers: [["Efeitos", "#F4D27C"], ["Personagem", "#9CC1EA"], ["Cenário", "#A7D296"], ["Fundo", "#F1E4CB"]]
                        readonly property real tabW: root.phone ? 92 : 132
                        readonly property real cellW: root.phone ? 40 : 58
                        readonly property real rowH: Math.max(22, Math.min(root.phone ? 30 : 34, (height - 26) / 4))
                        readonly property real col: 1 + root.frameMove // o quadro selecionado (0 = primeiro)

                        // números dos quadros (a lápis)
                        Repeater {
                            model: Math.max(1, Math.floor((grid.width - grid.tabW - 10) / grid.cellW))
                            Text {
                                required property int index
                                x: grid.tabW + 10 + index * grid.cellW + 6
                                y: 0
                                text: index + 1
                                font.pixelSize: 13
                                font.italic: true
                                color: "#6B5A44"
                            }
                        }
                        // o quadro atual: uma peça de cartolina azul LEVANTADA atrás da coluna, com a bandeirinha
                        CraftBox {
                            id: currentColumn
                            objectName: "colunaAtual"
                            x: grid.tabW + 10 + grid.col * grid.cellW - 3
                            y: 18
                            width: grid.cellW + 2
                            height: 4 * grid.rowH + 8
                            material: "cartolina"
                            color: "#CFE1F4"
                            sideColor: "#8EB3DA"
                            thickness: 4
                            elevation: 6 + 8 * Craft.bump(root.t, 11.5, 12.1)
                            radius: 8
                        }
                        CraftBox {
                            objectName: "bandeirinha"
                            x: currentColumn.x + currentColumn.width / 2 - 9
                            y: 2
                            width: 18
                            height: 16
                            material: "cartolina"
                            color: "#F29B38"
                            sideColor: "#C26F16"
                            thickness: 3
                            elevation: 6
                            radius: 3
                        }
                        Repeater {
                            model: grid.layers
                            Item {
                                id: layerRow
                                required property int index
                                required property var modelData
                                y: 22 + index * grid.rowH
                                width: grid.width
                                height: grid.rowH - 4
                                CraftBox { // a aba da camada
                                    width: grid.tabW
                                    height: parent.height
                                    material: "cartolina"
                                    color: layerRow.index === 1 ? "#D3E4F5" : layerRow.modelData[1]
                                    sideColor: Qt.darker(layerRow.index === 1 ? "#D3E4F5" : layerRow.modelData[1], 1.3)
                                    thickness: 5
                                    radius: 6
                                    elevation: layerRow.index === 1 ? 3 : 0
                                    CraftIcon {
                                        x: 4
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 20
                                        height: 20
                                        size: 15
                                        name: "eye"
                                        depth: 1
                                        color: "#2E5283"
                                    }
                                    Text {
                                        x: 24
                                        width: parent.width - 28
                                        anchors.verticalCenter: parent.verticalCenter
                                        elide: Text.ElideRight
                                        text: layerRow.modelData[0]
                                        font.pixelSize: root.phone ? 11 : 13
                                        font.weight: layerRow.index === 1 ? Font.Bold : Font.Medium
                                        color: "#3A3128"
                                    }
                                }
                                Repeater { // as células: folhinhas com a miniatura (as vazias, só o risco a lápis)
                                    model: Math.max(1, Math.floor((grid.width - grid.tabW - 10) / grid.cellW))
                                    Item {
                                        id: cell
                                        required property int index
                                        readonly property bool drawn: cell.index < 4 && !(layerRow.index === 0 && cell.index !== 1)
                                        x: grid.tabW + 10 + cell.index * grid.cellW
                                        width: grid.cellW - 6
                                        height: layerRow.height
                                        Rectangle {
                                            anchors.fill: parent
                                            visible: !cell.drawn
                                            color: "transparent"
                                            border.color: "#5A9C8A70"
                                            border.width: 1
                                            radius: 3
                                        }
                                        CraftBox {
                                            visible: cell.drawn
                                            anchors.fill: parent
                                            material: "folha"
                                            thickness: 3
                                            sheets: 1
                                            radius: 4
                                            elevation: 0.5
                                            shadowStrength: 0.8
                                            Rectangle { // a miniatura: o desenho daquela camada, bem pequeno
                                                anchors.centerIn: parent
                                                width: parent.width * 0.62
                                                height: parent.height * 0.5
                                                radius: layerRow.index === 1 ? width / 2 : 2
                                                color: ["#F2C230", "#3C3A44", "#6DB55A", "#A9D4F2"][layerRow.index]
                                                opacity: layerRow.index === 1 ? 0.0 : 0.85
                                            }
                                            Shape { // o bonequinho (Personagem)
                                                visible: layerRow.index === 1
                                                anchors.centerIn: parent
                                                width: 12
                                                height: 16
                                                ShapePath {
                                                    strokeColor: "#2F2A2A"
                                                    strokeWidth: 1.4
                                                    fillColor: "transparent"
                                                    capStyle: ShapePath.RoundCap
                                                    PathSvg { path: "M6 1 a2.5 2.5 0 1 0 0.01 0 M6 6 L6 11 M2 8 L10 8 M6 11 L3 15 M6 11 L9 15" }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            // a folha que vira (por cima do conteúdo, girando em perspectiva pela espiral)
            Item {
                id: turning
                objectName: "folhaVirando"
                x: pages.x
                y: pages.y
                width: pages.width
                height: pages.height
                visible: root.pageTurn > 0.001 && root.pageTurn < 0.999
                transform: Rotation {
                    origin.x: turning.width / 2
                    origin.y: 0
                    axis { x: 1; y: 0; z: 0 }
                    angle: -175 * root.pageTurn
                }
                CraftBox { // frente: a folha com o desenho de antes (some depois dos 90°)
                    anchors.fill: parent
                    visible: root.pageTurn < 0.5
                    material: "folha"
                    thickness: 2
                    radius: 10
                    elevation: 10 * Craft.bump(root.pageTurn, 0, 0.6)
                    ShaderEffectSource {
                        anchors.fill: parent
                        sourceItem: pageContent
                        live: false
                        recursive: false
                        opacity: 0.9
                    }
                }
                CraftBox { // verso: papel liso
                    anchors.fill: parent
                    visible: root.pageTurn >= 0.5
                    material: "folha"
                    color: "#F4EEDF"
                    thickness: 2
                    radius: 10
                }
            }
            // a espiral de arame com volume, por cima de tudo
            CraftSpiral {
                objectName: "espiral"
                x: pages.x - 4
                y: -10
                width: pages.width + 8
                height: 48
                edgeY: 14
                holeY: 26
                wire: root.phone ? 3.6 : 5.0
                pitch: root.phone ? 24 : 32
                metal: root.phone ? "cobre" : "aco"
                holeColor: "#6B4E2C"
            }
        }
    }
    // a aba que sobra quando o caderno fecha
    CraftButton {
        objectName: "abaDaTimeline"
        visible: root.collapse > 0.5
        opacity: Craft.ramp(root.collapse, 0.5, 0.9)
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.height - root.m - 36
        width: 168
        height: 32
        icon: "frames"
        text: "Timeline"
        fontSize: 13
        z: 3
    }

    // ------------------------------------------------------------ o Stage: base de papelão, folha e moldura de madeira
    CraftLift {
        id: stageGroup
        objectName: "protoStage"
        x: root.stageX
        y: root.stageY
        width: root.stageW
        height: root.stageH
        height3d: 50 * (1 - root.landStage)
        opacity: Craft.ramp(root.t, 0.05, 0.17)
        radius: 14
        z: 1

        CraftBox { // a base: papelão grosso (as ondas na parede da frente)
            objectName: "baseDoStage"
            anchors.fill: parent
            material: "papelao"
            thickness: root.phone ? 14 : 22
            roughness: 1.8
            radius: 14
            CraftBox { // a folha de desenho, apoiada na base
                id: sheet
                objectName: "folhaDeDesenho"
                anchors.fill: parent
                anchors.margins: root.phone ? 14 : 22
                material: "folha"
                thickness: 1.5
                sheets: 1
                radius: 2
                roughness: 0.2
                Item { // o desenho (exemplo): céu, colina, sol, bonequinho e as marcas de movimento
                    id: drawing
                    anchors.fill: parent
                    anchors.margins: 3
                    clip: true
                    Rectangle {
                        anchors.fill: parent
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: "#B9DDF5" }
                            GradientStop { position: 0.62; color: "#D9EEF8" }
                            GradientStop { position: 0.63; color: "#7DC36A" }
                            GradientStop { position: 1.0; color: "#5FAE52" }
                        }
                    }
                    Shape {
                        anchors.fill: parent
                        ShapePath { // a colina
                            fillColor: "#86C773"
                            strokeColor: "transparent"
                            PathSvg {
                                path: "M 0 " + drawing.height * 0.62 + " Q " + drawing.width * 0.3 + " " + drawing.height * 0.5 + " "
                                      + drawing.width * 0.55 + " " + drawing.height * 0.6 + " T " + drawing.width + " " + drawing.height * 0.57
                                      + " L " + drawing.width + " " + drawing.height + " L 0 " + drawing.height + " Z"
                            }
                        }
                    }
                    Rectangle { // o sol
                        x: drawing.width * 0.78
                        y: drawing.height * 0.1
                        width: drawing.height * 0.17
                        height: width
                        radius: width / 2
                        color: "#FFC21A"
                    }
                    Shape { // o bonequinho e as marcas de movimento
                        id: figure
                        anchors.fill: parent
                        readonly property real u: Math.min(drawing.width, drawing.height * 1.6) / 160
                        readonly property real ox: drawing.width * 0.5 - 8 * u
                        readonly property real oy: drawing.height * 0.32
                        ShapePath {
                            strokeColor: "#262222"
                            strokeWidth: Math.max(2, 2.2 * figure.u)
                            fillColor: "transparent"
                            capStyle: ShapePath.RoundCap
                            joinStyle: ShapePath.RoundJoin
                            PathSvg {
                                path: "M " + (figure.ox + 8 * figure.u) + " " + figure.oy + " a " + 6 * figure.u + " " + 6 * figure.u + " 0 1 0 0.01 0"
                                      + " M " + (figure.ox + 8 * figure.u) + " " + (figure.oy + 12 * figure.u) + " L " + (figure.ox + 8 * figure.u) + " " + (figure.oy + 30 * figure.u)
                                      + " M " + (figure.ox - 3 * figure.u) + " " + (figure.oy + 18 * figure.u) + " L " + (figure.ox + 20 * figure.u) + " " + (figure.oy + 17 * figure.u)
                                      + " M " + (figure.ox + 8 * figure.u) + " " + (figure.oy + 30 * figure.u) + " L " + (figure.ox + 2 * figure.u) + " " + (figure.oy + 42 * figure.u)
                                      + " M " + (figure.ox + 8 * figure.u) + " " + (figure.oy + 30 * figure.u) + " L " + (figure.ox + 14 * figure.u) + " " + (figure.oy + 42 * figure.u)
                            }
                        }
                        ShapePath {
                            strokeColor: "#3B78C9"
                            strokeWidth: Math.max(2, 2.4 * figure.u)
                            fillColor: "transparent"
                            capStyle: ShapePath.RoundCap
                            PathSvg {
                                path: "M " + (figure.ox - 30 * figure.u) + " " + (figure.oy - 2 * figure.u) + " L " + (figure.ox - 22 * figure.u) + " " + (figure.oy - 12 * figure.u)
                                      + " M " + (figure.ox - 22 * figure.u) + " " + (figure.oy + 2 * figure.u) + " L " + (figure.ox - 14 * figure.u) + " " + (figure.oy - 8 * figure.u)
                                      + " M " + (figure.ox - 14 * figure.u) + " " + (figure.oy + 6 * figure.u) + " L " + (figure.ox - 6 * figure.u) + " " + (figure.oy - 4 * figure.u)
                            }
                        }
                    }
                }
            }
            CraftBox { // a moldura de madeira por cima da folha (cantos em meia-esquadria, o vão faz sombra no desenho)
                objectName: "molduraDoStage"
                anchors.fill: parent
                anchors.margins: root.phone ? 6 : 10
                material: "madeira"
                thickness: root.phone ? 8 : 12
                radius: 6
                recess: root.phone ? 7 : 11
                rim: root.phone ? 12 : 16
                elevation: 1
            }
        }
        // a régua flutuante (zoom, desfazer, refazer): uma tira de cartolina SUSPENSA sobre o Stage
        CraftBox {
            objectName: "reguaDoStage"
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.horizontalCenterOffset: root.phone ? 0 : parent.width * 0.18
            y: root.phone ? 8 : 12
            width: root.phone ? 230 : 300
            height: root.phone ? 42 : 50
            material: "cartolina"
            color: "#F7EEDB"
            thickness: 6
            elevation: 14
            radius: 14
            Row {
                anchors.centerIn: parent
                spacing: root.phone ? 4 : 7
                CraftButton { width: root.phone ? 32 : 38; height: root.phone ? 30 : 36; icon: "undo"; scale: root.popButtons }
                CraftButton { width: root.phone ? 32 : 38; height: root.phone ? 30 : 36; icon: "redo"; scale: root.popButtons; iconColor: "#9A8F80" }
                CraftButton { width: root.phone ? 32 : 38; height: root.phone ? 30 : 36; icon: "minus"; scale: root.popButtons }
                CraftButton { width: root.phone ? 50 : 60; height: root.phone ? 30 : 36; text: "64%"; active: true; fontSize: 14; scale: root.popButtons }
                CraftButton { width: root.phone ? 32 : 38; height: root.phone ? 30 : 36; icon: "plus"; scale: root.popButtons }
                CraftButton { visible: !root.phone; width: 38; height: 36; icon: "expand"; scale: root.popButtons }
            }
        }
        CraftBox { // o código de tempo: uma etiqueta escura colada com fita
            objectName: "etiquetaDeTempo"
            x: root.phone ? 12 : 18
            y: root.phone ? stageGroup.height - 44 : 18
            width: root.phone ? 104 : 124
            height: 28
            material: "cartolina"
            color: "#5B5148"
            sideColor: "#3C342D"
            thickness: 4
            elevation: 3
            radius: 6
            rotation: -2.2
            Text {
                anchors.centerIn: parent
                text: "00:00:00:0" + (2 + Math.round(root.frameMove))
                font.pixelSize: root.phone ? 12 : 13
                font.weight: Font.DemiBold
                font.family: "monospace"
                color: "#FFF8EA"
            }
            Rectangle { // o pedaço de fita crepe
                x: -8
                y: -6
                width: 26
                height: 11
                rotation: -28
                color: "#C8F2E3B8"
                border.color: "#30A58B5A"
            }
        }
        CraftBox { // o número do quadro, no canto: uma plaquinha de papel
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: root.phone ? 12 : 20
            width: 52
            height: 28
            material: "folha"
            thickness: 3
            sheets: 3
            radius: 6
            elevation: 2
            rotation: 1.8
            Text {
                anchors.centerIn: parent
                text: (2 + Math.round(root.frameMove)) + "/4"
                font.pixelSize: 13
                font.weight: Font.Bold
                color: "#3A3128"
            }
        }
    }

    // ------------------------------------------------------------ o estojo de ferramentas (bandeja de papelão)
    CraftLift {
        id: toolsGroup
        objectName: "protoEstojo"
        x: root.phone ? root.m + 4 : root.m
        y: root.phone ? root.midBottom + 16 : root.midTop
        width: root.phone ? root.width - 2 * root.m - 8 : root.toolsW
        height: root.phone ? root.rowH : root.midBottom - root.midTop
        height3d: 44 * (1 - root.landTools)
        opacity: Craft.ramp(root.t, 0.28, 0.4)
        z: 4
        CraftBox {
            anchors.fill: parent
            material: "papelao"
            thickness: 18
            roughness: 1.6
            radius: 14
            recess: 12
            rim: 10
            floorColor: "#9F7546"
            Grid {
                id: toolGrid
                x: 16
                y: root.phone ? 17 : 25
                columns: root.phone ? 12 : 2
                spacing: root.phone ? 6 : 8
                readonly property real tile: root.phone ? Math.min(30, (toolsGroup.width - 28 - 11 * 6) / 12) : 34
                Repeater {
                    model: ["pencil", "eraser", "smudge", "bucket", "eyedropper", "select", "transform", "move", "hand", "text", "filter", "trash"]
                    CraftButton {
                        required property int index
                        required property string modelData
                        objectName: "ferramenta" + index
                        width: toolGrid.tile
                        height: toolGrid.tile
                        icon: modelData
                        active: root.tool === index
                        iconColor: ["#2E5283", "#C4574A", "#4E965A", "#D6942C", "#5D7895", "#2E5283", "#2E5283", "#2E5283", "#8A6A40", "#3A3128", "#D6942C", "#C4574A"][index]
                        // a escolhida SOBE do estojo (as outras ficam deitadas no fundo)
                        elevation: root.live ? (root.tool === index ? 7 : 0)
                                             : (index === 0 ? 7 * (1 - Craft.ramp(root.t, 2.95, 3.2)) : (index === 1 ? 7 * Craft.ramp(root.t, 3.05, 3.35) : 0))
                        scale: root.popButtons
                        z: active ? 2 : 1
                        onClicked: root.selectedTool = index
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------ o pincel: um cartão com réguas de madeira e a pasta de cores
    Item {
        id: brushArea
        x: root.phone ? root.m + 4 : root.m + root.toolsW + 12
        y: root.phone ? root.midBottom + 16 + root.rowH + 12 : root.midTop
        width: root.phone ? root.width - 2 * root.m - 8 : root.brushW
        height: root.phone ? root.rowH : root.midBottom - root.midTop
        z: 5

        // a gaveta da biblioteca de pincéis: desliza de baixo do cartão (papelão, com as divisórias e os cartões)
        CraftBox {
            id: drawerBox
            objectName: "gavetaDePinceis"
            visible: root.drawer > 0.01 && !root.phone
            x: (brushArea.width - 40) * root.drawer
            y: 24
            width: 330
            height: brushArea.height - 48
            material: "papelao"
            thickness: 16
            roughness: 1.4
            radius: 10
            recess: 10
            rim: 8
            floorColor: "#B48A5A"
            elevation: 2
            Column {
                x: 16
                y: 14
                spacing: 8
                Repeater {
                    model: [["Caneta", "#2E3444"], ["Lápis", "#6B6B6B"], ["Pincel", "#3E7BC0"], ["Giz", "#E07A5F"], ["Marcador", "#4E965A"]]
                    CraftBox {
                        required property int index
                        required property var modelData
                        width: 296
                        height: 42
                        material: "cartolina"
                        color: "#FBF5E8"
                        thickness: 3
                        radius: 8
                        elevation: index === 2 ? 4 : 0
                        Text {
                            x: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData[0]
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            color: "#3A3128"
                        }
                        Shape { // a amostra do traço
                            x: 110
                            width: 170
                            height: 42
                            ShapePath {
                                strokeColor: modelData[1]
                                strokeWidth: 3 + index
                                fillColor: "transparent"
                                capStyle: ShapePath.RoundCap
                                PathSvg { path: "M 6 24 C 40 6, 70 36, 100 20 S 150 12, 164 22" }
                            }
                        }
                    }
                }
            }
            // o puxador: uma aba de cartolina com um furo
            CraftBox {
                x: parent.width - 6
                anchors.verticalCenter: parent.verticalCenter
                width: 22
                height: 54
                material: "cartolina"
                color: "#F3C35B"
                thickness: 3
                radius: 8
                Rectangle { anchors.centerIn: parent; width: 8; height: 18; radius: 4; color: "#8C6A3E" }
            }
        }

        CraftLift {
            anchors.fill: parent
            height3d: 44 * (1 - root.landBrush)
            opacity: Craft.ramp(root.t, 0.38, 0.5)
            CraftBox {
                objectName: "baseDoPincel"
                anchors.fill: parent
                material: "papelao"
                thickness: 16
                roughness: 1.6
                radius: 14
            }
            CraftBox {
                objectName: "cartaoDoPincel"
                anchors.fill: parent
                anchors.margins: 7
                material: "cartolina"
                color: "#F7EEDB"
                thickness: 3
                radius: 10
                // o pincel escolhido: etiqueta de papel + o botão da biblioteca
                CraftButton {
                    objectName: "botaoBiblioteca"
                    x: 10
                    y: 10
                    width: root.phone ? 118 : 120
                    height: root.phone ? 36 : 42
                    icon: "brushes"
                    text: "Caneta"
                    fontSize: 13
                    active: root.drawer > 0.3
                    demoPress: root.live ? -1 : Craft.pulse(root.t, 3.5, 3.57, 3.66, 3.9)
                    scale: root.popButtons
                    onClicked: root.play(3.55, 6.1)
                }
                CraftBox { // celular: a régua de tamanho deitada (trilho de madeira e o botão)
                    visible: root.phone
                    x: 140
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 140 - 60
                    height: 14
                    material: "madeira"
                    thickness: 3
                    radius: 7
                    recess: 3
                    rim: 3
                    floorColor: "#9C7648"
                    CraftBox {
                        x: parent.width * 0.35
                        anchors.verticalCenter: parent.verticalCenter
                        width: 24
                        height: 24
                        material: "madeira"
                        thickness: 6
                        radius: 8
                        elevation: 3
                        Rectangle { anchors.centerIn: parent; width: 4; height: 12; radius: 2; color: "#3E7BC0" }
                    }
                }
                CraftBox { // a cor atual: um disco de cartolina
                    x: parent.width - width - 12
                    y: 12
                    width: root.phone ? 32 : 38
                    height: width
                    material: "cartolina"
                    color: "#3E7BC0"
                    sideColor: "#2A5A92"
                    thickness: 4
                    radius: width / 2
                    elevation: 2
                }
                // as réguas: trilhos de madeira com um botão redondo (tamanho e opacidade)
                Repeater {
                    model: root.phone ? 0 : 2
                    Item {
                        required property int index
                        x: 22 + index * 74
                        y: 62
                        width: 50
                        height: Math.max(60, Math.min(170, folder.y - 74))
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: -2
                            text: ["Tamanho", "Opacidade"][parent.index]
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            color: "#5A4A36"
                        }
                        CraftBox { // o trilho (madeira rebaixada)
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: 18
                            width: 16
                            height: parent.height - 18
                            material: "madeira"
                            thickness: 3
                            radius: 8
                            recess: 3
                            rim: 4
                            floorColor: "#9C7648"
                        }
                        CraftBox { // o botão de madeira com a tampa de cartolina azul
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: 18 + (parent.height - 46) * [0.55, 0.12][parent.index]
                            width: 30
                            height: 26
                            material: "madeira"
                            thickness: 7
                            radius: 9
                            elevation: 3
                            Rectangle { anchors.centerIn: parent; width: 16; height: 4; radius: 2; color: "#3E7BC0" }
                        }
                    }
                }
                // a pasta de cores (papelão fino, com a aba do nome) e os discos de cartolina
                CraftBox {
                    id: folder
                    objectName: "pastaDeCores"
                    visible: !root.phone
                    x: 8
                    y: parent.height - height - 14
                    width: parent.width - 16
                    height: 4 * (folderGrid.disc + 6) + 18
                    material: "papelao"
                    color: "#D2AE7A"
                    thickness: 5
                    radius: 10
                    Grid {
                        id: folderGrid
                        readonly property real disc: Math.min(24, (folder.width - 24 - 4 * 6) / 5)
                        x: 12
                        y: 10
                        columns: 5
                        spacing: 6
                        Repeater {
                            model: ["#1E1E24", "#6E6E72", "#B8B8B8", "#FFFFFF", "#E24A3B", "#F6B81A", "#7CC254", "#3DBB8E", "#9B6BD8", "#4A8FE2",
                                    "#53C2E6", "#2F56C8", "#F27DB6", "#E8A0D0", "#C49BE8", "#B07B4E", "#8B5A2B", "#6B4A2A", "#3C3A44", "#9AA0A8"]
                            CraftBox {
                                required property int index
                                required property string modelData
                                width: folderGrid.disc
                                height: folderGrid.disc
                                material: "cartolina"
                                color: modelData
                                thickness: 3
                                radius: folderGrid.disc / 2
                                roughness: 0.25
                            }
                        }
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------ celular: a reprodução num suporte de papelão
    CraftLift {
        objectName: "protoReproducaoCelular"
        visible: root.phone
        x: root.m + 4
        y: root.midBottom + 16 + 2 * (root.rowH + 12)
        width: root.width - 2 * root.m - 12
        height: root.rowH
        height3d: 44 * (1 - root.landBrush)
        opacity: Craft.ramp(root.t, 0.38, 0.5)
        z: 4
        CraftBox {
            anchors.fill: parent
            material: "papelao"
            thickness: 12
            roughness: 1.4
            radius: 12
            Row {
                anchors.verticalCenter: parent.verticalCenter
                x: 8
                spacing: 6
                CraftButton { width: 38; height: 38; icon: "rewind"; scale: root.popButtons }
                CraftButton { width: 52; height: 38; icon: "play"; primary: true; scale: root.popButtons }
                CraftButton { width: 38; height: 38; icon: "replay"; scale: root.popButtons }
                CraftButton { width: 30; height: 38; text: "‹"; fontSize: 20; scale: root.popButtons }
                CraftBox {
                    width: 62
                    height: 38
                    material: "folha"
                    thickness: 3
                    sheets: 3
                    radius: 7
                    Text {
                        anchors.centerIn: parent
                        text: (2 + Math.round(root.frameMove)) + " / 4"
                        font.pixelSize: 15
                        font.weight: Font.Bold
                        color: "#3A3128"
                    }
                }
                CraftButton { width: 30; height: 38; text: "›"; fontSize: 20; scale: root.popButtons }
                CraftButton { width: 38; height: 38; icon: "loop"; active: true; scale: root.popButtons }
            }
        }
    }

    // ------------------------------------------------------------ as camadas: uma bandeja com cartões (dobra como janela)
    CraftLift {
        id: layersGroup
        objectName: "protoCamadas"
        visible: !root.phone
        x: root.width - root.m - root.layersW
        y: root.midTop
        width: root.layersW
        height: root.midBottom - root.midTop
        height3d: 44 * (1 - root.landLayers) + 18 * Craft.bump(root.fold, 0, 1)
        opacity: Craft.ramp(root.t, 0.48, 0.6) * (1 - Craft.ramp(root.fold, 0.85, 1.0))
        z: 3
        // a janela dobra pela borda da direita, em perspectiva (e volta desdobrando, com uma mola)
        transform: Rotation {
            origin.x: layersGroup.width
            origin.y: layersGroup.height / 2
            axis { x: 0; y: 1; z: 0 }
            angle: 86 * root.fold
        }
        CraftBox {
            anchors.fill: parent
            material: "papelao"
            thickness: 18
            roughness: 1.6
            radius: 14
            recess: 12
            rim: 10
            floorColor: "#9F7546"
            Row {
                x: 18
                y: 24
                spacing: 8
                CraftIcon { width: 24; height: 24; size: 20; name: "layers"; color: "#2E5283"; depth: 1.4 }
                Text { text: "Camadas"; font.pixelSize: 17; font.weight: Font.Bold; color: "#3A3128"; anchors.verticalCenter: parent.verticalCenter }
            }
            CraftButton {
                objectName: "fecharCamadas"
                x: parent.width - 50
                y: 21
                width: 32
                height: 30
                icon: "close"
                scale: root.popButtons
                demoPress: root.live ? -1 : Craft.pulse(root.t, 6.0, 6.07, 6.15, 6.4)
                onClicked: root.play(5.95, 8.3)
            }
            Repeater {
                model: [["Efeitos", "#F4D27C"], ["Personagem", "#9CC1EA"], ["Cenário", "#A7D296"], ["Fundo", "#CFE6F4"]]
                CraftBox {
                    id: card
                    required property int index
                    required property var modelData
                    readonly property real slot: index === 1 ? 1 + root.cardMove : (index === 2 ? 2 - root.cardMove : index)
                    readonly property real step: Math.min(62, (layersGroup.height - 62 - 70) / 4)
                    objectName: "cartaoCamada" + index
                    x: 20
                    y: 62 + slot * step
                    width: parent.width - 40
                    height: step - 12
                    material: "cartolina"
                    color: index === 1 ? "#E4EEF9" : "#FBF5E8"
                    sideColor: index === 1 ? "#9DBDE0" : "#D7C6A4"
                    thickness: 6
                    radius: 10
                    elevation: index === 1 ? 2 + 16 * root.cardLift : 0
                    scale: index === 1 ? 1 + 0.04 * root.cardLift : 1
                    z: index === 1 ? 5 : 1
                    CraftButton { x: 8; anchors.verticalCenter: parent.verticalCenter; width: 32; height: 30; icon: "eye"; scale: root.popButtons }
                    CraftBox { // a miniatura: uma folhinha colada no cartão
                        x: 48
                        anchors.verticalCenter: parent.verticalCenter
                        width: 46
                        height: 32
                        material: "folha"
                        thickness: 1.5
                        sheets: 1
                        radius: 3
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 4
                            radius: 2
                            color: card.modelData[1]
                        }
                    }
                    Column {
                        x: 104
                        anchors.verticalCenter: parent.verticalCenter
                        Text { text: card.modelData[0]; font.pixelSize: 14; font.weight: card.index === 1 ? Font.Bold : Font.DemiBold; color: "#3A3128" }
                        Text { text: "100%"; font.pixelSize: 11; color: "#7A6A54" }
                    }
                    CraftButton { // o cadeado: botão cor de couro
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        width: 30
                        height: 30
                        icon: "lock"
                        color: "#E9CDA5"
                        sideColor: "#B88C55"
                        iconColor: "#8A5A26"
                        scale: root.popButtons
                    }
                }
            }
            Row { // embaixo: adicionar, duplicar, juntar, apagar
                x: 20
                y: parent.height - 56
                spacing: 8
                CraftButton { width: 40; height: 36; icon: "plus"; primary: true; scale: root.popButtons }
                CraftButton { width: 40; height: 36; icon: "duplicate"; iconColor: "#3E73B2"; scale: root.popButtons }
                CraftButton { width: 40; height: 36; icon: "merge"; iconColor: "#4E965A"; scale: root.popButtons }
                CraftButton { width: 40; height: 36; icon: "trash"; iconColor: "#C4574A"; scale: root.popButtons }
            }
        }
    }

    // ------------------------------------------------------------ em cima: uma régua de papelão com a logo e os botões
    CraftLift {
        id: topGroup
        objectName: "protoTopo"
        x: root.m
        y: root.m
        width: root.width - 2 * root.m
        height: root.topH
        height3d: 40 * (1 - root.landTop)
        opacity: Craft.ramp(root.t, 0.58, 0.7)
        z: 6
        CraftBox {
            anchors.fill: parent
            material: "papelao"
            thickness: 16
            roughness: 1.6
            radius: 14
            ArtItem { // a logo oficial, como está
                x: 12
                anchors.verticalCenter: parent.verticalCenter
                source: root.phone ? "logo-simbolo.svg" : "logo-horizontal.svg"
                height: root.topH - 14
                width: height * aspectRatio
            }
            CraftBox { // o nome do projeto numa etiqueta de papel
                visible: !root.phone
                x: 190
                anchors.verticalCenter: parent.verticalCenter
                width: 150
                height: 32
                material: "folha"
                thickness: 3
                sheets: 3
                radius: 6
                elevation: 1
                rotation: -1.2
                Text {
                    anchors.centerIn: parent
                    text: "Projeto 3D •"
                    font.pixelSize: 15
                    font.weight: Font.Medium
                    color: "#3A3128"
                }
            }
            Row {
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                spacing: root.phone ? 5 : 9
                readonly property real b: root.phone ? 34 : 42
                CraftButton { width: parent.b + 4; height: parent.b - 4; icon: "plus"; primary: true; scale: root.popButtons; demoPress: root.live ? -1 : root.pressNew }
                CraftButton { visible: !root.phone; width: parent.b; height: parent.b - 4; icon: "folder"; iconColor: "#D6942C"; scale: root.popButtons }
                CraftButton { width: parent.b; height: parent.b - 4; icon: "save"; iconColor: "#3E73B2"; scale: root.popButtons; demoPress: root.live ? -1 : root.pressSave }
                CraftButton { visible: !root.phone; width: parent.b; height: parent.b - 4; icon: "grid"; iconColor: "#4E965A"; scale: root.popButtons }
                CraftButton { visible: !root.phone; width: parent.b; height: parent.b - 4; icon: "onion"; iconColor: "#C4574A"; scale: root.popButtons }
                CraftButton { width: parent.b; height: parent.b - 4; icon: "export"; iconColor: "#4E965A"; scale: root.popButtons }
                CraftButton {
                    objectName: "botaoDemonstracao"
                    width: parent.b
                    height: parent.b - 4
                    icon: "play"
                    iconColor: "#2F66A6"
                    scale: root.popButtons
                    onClicked: root.play(0, root.demoLength)
                }
                CraftButton {
                    objectName: "fecharPrototipo"
                    width: parent.b
                    height: parent.b - 4
                    icon: "close"
                    iconColor: "#5D7895"
                    scale: root.popButtons
                    onClicked: root.closeRequested()
                }
            }
        }
    }
}
