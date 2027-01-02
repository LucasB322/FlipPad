import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// AS DEMONSTRAÇÕES do Tutorial: pequenas cenas de papel que se repetem, montadas com as mesmas peças da interface. Um relógio só
// (`t`, de 0 a 1) move tudo, em passos (12 por segundo), como a animação de um caderno. Com "Reduzir animações", a cena fica
// parada na pose que melhor explica (`still`). `alt` diz em palavras o que se vê, para o leitor de tela.
Item {
    id: root
    property string scene: ""
    readonly property Theme theme: Theme {}
    readonly property var info: root.table[root.scene] || root.table.flipbook
    readonly property var table: ({
        flipbook: { ms: 2400, still: 0.3, alt: qsTr("Um caderno em que uma bolinha quica de folha em folha.") },
        novo: { ms: 5200, still: 0.7, alt: qsTr("A folha de Criar Novo: o formato, o nome e o botão Criar.") },
        formatos: { ms: 6400, still: 0.1, alt: qsTr("Quatro telas: deitada, em pé, quadrada e ultralarga.") },
        teatro: { ms: 5200, still: 0.45, alt: qsTr("Três caderninhos de projeto; um deles vai para uma pasta.") },
        stage: { ms: 5200, still: 0.05, alt: qsTr("O Stage aproximando e afastando de um desenho.") },
        backstage: { ms: 5200, still: 0.28, alt: qsTr("Um personagem sai da margem e entra no quadro.") },
        traco: { ms: 4200, still: 0.99, alt: qsTr("Um lápis risca uma onda, mais grossa onde a pressão é maior.") },
        paineis: { ms: 6000, still: 0.2, alt: qsTr("Uma janela puxada pela aba e aumentada pelo canto.") },
        recolher: { ms: 5200, still: 0.1, alt: qsTr("Uma janela vira uma fichinha na borda da mesa e se abre de novo.") },
        brushes: { ms: 6000, still: 0.1, alt: qsTr("Amostras de traço de quatro pincéis.") },
        tamanho: { ms: 5200, still: 0.35, alt: qsTr("Dois controles: um aumenta a ponta do pincel, o outro a deixa transparente.") },
        cores: { ms: 6000, still: 0.1, alt: qsTr("Uma forma muda de cor conforme a tinta escolhida na paleta.") },
        camadas: { ms: 5600, still: 0.5, alt: qsTr("Três folhas transparentes se separam: cenário, personagem e efeito.") },
        papercraft: { ms: 9000, still: 0.1, alt: qsTr("Traços de papel, papel rasgado, papelão e cartolina.") },
        materiais: { ms: 9000, still: 0.1, alt: qsTr("Traços de papel amassado, papelão ondulado, cartolina e recorte.") },
        quadros: { ms: 5200, still: 0.6, alt: qsTr("O botão + acrescenta quadros à timeline.") },
        duplicar: { ms: 5600, still: 0.4, alt: qsTr("Um quadro é copiado e outro é retirado da fila.") },
        fps: { ms: 3000, still: 0.4, alt: qsTr("Três bolinhas fazem o mesmo caminho a 6, 12 e 24 quadros por segundo.") },
        timeline: { ms: 4000, still: 0.45, alt: qsTr("O marcador anda pela timeline, quadro por quadro.") },
        onion: { ms: 4000, still: 0.4, alt: qsTr("Uma bolinha com a posição anterior em azul e a seguinte em laranja.") },
        movimentos: { ms: 3000, still: 0.25, alt: qsTr("Um boneco acena: o corpo fica parado e só o braço muda.") },
        som: { ms: 5200, still: 0.7, alt: qsTr("Um clipe de som desce numa faixa e a agulha passa por ele.") },
        albums: { ms: 5200, still: 0.4, alt: qsTr("Uma lista de sons; o + põe um deles na faixa.") },
        midia: { ms: 5200, still: 0.8, alt: qsTr("Uma foto clareia e um desenho aparece por cima dela.") },
        faixas: { ms: 5200, still: 0.5, alt: qsTr("Linhas da timeline com a cor de cada tipo: desenho, imagem, vídeo e áudio.") },
        vfx: { ms: 6400, still: 0.35, alt: qsTr("A mesma estrela sem efeito, com contorno, com brilho e com retícula.") },
        transformar: { ms: 5600, still: 0.4, alt: qsTr("Uma peça com alças em volta gira e muda de tamanho.") },
        chaves: { ms: 4800, still: 0.5, alt: qsTr("Duas chaves na timeline; entre elas, o brilho cresce sozinho.") },
        exportar: { ms: 5200, still: 0.8, alt: qsTr("Uma pilha de quadros vira um arquivo de vídeo, GIF ou imagem.") },
        modos: { ms: 7200, still: 0.05, alt: qsTr("Quatro arrumações da mesa: Completo, Desenho, Animação e Tela limpa.") }
    })
    implicitHeight: 176
    Accessible.role: Accessible.Graphic
    Accessible.name: qsTr("Ilustração: %1").arg(root.info.alt)

    // o relógio, em passos de quadro: nada escorrega, tudo é "folheado"
    property real clock: root.info.still
    readonly property bool moving: root.visible && !gestures.reduceMotion && !root.paused
    property bool paused: false
    readonly property int steps: Math.round(root.info.ms / 1000 * 12)
    readonly property real t: root.moving ? Math.floor(root.clock * root.steps) / root.steps : (root.paused ? root.clock : root.info.still)
    NumberAnimation on clock { running: root.moving; loops: Animation.Infinite; from: 0; to: 1; duration: root.info.ms }
    // de a até b, com começo e fim macios
    function ramp(a, b) { const x = Math.max(0, Math.min(1, (root.t - a) / (b - a))); return x * x * (3 - 2 * x) }
    function bounce(x) { const p = (x * 2) % 1; return 1 - Math.abs(Math.cos(Math.PI * p)) } // 0 no alto, 1 no chão

    Slab { // o recorte da mesa onde a cena acontece
        anchors.fill: parent
        material: "cartolina"
        color: root.theme.night ? "#2B3142" : "#DCE9F5"
        floorColor: root.theme.night ? "#222736" : "#CFE0F0"
        recess: 5
        rim: 6
        radius: 12
    }
    Item { // 320 x 160, do tamanho que couber
        id: desk
        width: 320
        height: 160
        anchors.centerIn: parent
        scale: Math.min((root.width - 20) / 320, (root.height - 16) / 160, 1.5)
        Loader { anchors.fill: parent; sourceComponent: root.pieceOf(root.scene) }
    }
    function pieceOf(name) {
        return { flipbook: flipbook, novo: novo, formatos: formatos, teatro: teatro, stage: stageScene, backstage: backstage, traco: traco,
                 paineis: paineis, recolher: recolher, brushes: brushList, tamanho: tamanho, cores: cores, camadas: camadas, papercraft: papercraft,
                 materiais: materiais, quadros: quadros, duplicar: duplicar, fps: fps, timeline: timelineScene, onion: onion, movimentos: movimentos,
                 som: som, albums: albums, midia: midia, faixas: faixas, vfx: vfx, transformar: transformar, chaves: chaves, exportar: exportar, modos: modos }[name] || flipbook
    }

    // ---------------------------------------------------------------- as peças
    component Sheet: Slab { color: "#FFFDF6"; sideColor: "#CDBB98"; thickness: 4; radius: 6 }
    component Ball: Rectangle { // uma bolinha de papel, com contorno de lápis
        property real size: 26
        property real squash: 0
        width: size * (1 + 0.28 * squash); height: size * (1 - 0.3 * squash); radius: width / 2
        color: "#EE8A45"; border.width: 2; border.color: "#8A3E14"
    }
    component Key: Slab { // um botão da interface
        property string icon: ""
        property bool hot: false // apertado agora
        property bool lit: false // ligado
        property color ink: "#2E5283"
        width: 34; height: 32
        color: lit ? "#D6E6F7" : "#FFF8E8"; sideColor: lit ? "#93B2D2" : "#CDBB98"
        thickness: 5; radius: 8; press: hot ? 1 : 0
        FlipIcon { anchors.centerIn: parent; name: parent.parent.icon; size: 18; color: parent.parent.ink }
    }
    component Frame: Rectangle { color: "#F9FCFF"; border.width: 2; border.color: "#A98A5E"; radius: 2; clip: true }
    component Finger: Item { // onde a mão toca
        property bool down: false
        width: 0; height: 0; z: 20
        Rectangle { anchors.centerIn: parent; width: parent.down ? 26 : 18; height: width; radius: width / 2; color: "#332E5283"; border.width: 2; border.color: "#2E5283" }
    }
    component Label: Text { font.pixelSize: 11; font.bold: true; color: "#4A4032" }
    component Bar: Rectangle { height: 7; radius: 3.5; color: "#C9BBA0" }
    component Cell: Rectangle { property bool full: true; property bool now: false; width: 22; height: 26; radius: 3; color: now ? "#FFD27A" : (full ? "#BFD8F0" : "#FFFDF6"); border.width: 1.4; border.color: now ? "#B5761A" : "#8FA6BE" }

    // ---------------------------------------------------------------- primeiros passos
    Component {
        id: flipbook
        Item {
            readonly property int page: Math.floor(root.t * 12) % 12
            Repeater { model: 4; Sheet { required property int index; x: 86 + index * 3; y: 14 + (3 - index) * 3; width: 150; height: 122; visible: index < 3 } }
            Sheet {
                x: 86; y: 26; width: 150; height: 114
                Rectangle { x: 10; y: 96; width: 130; height: 2; color: "#8A7C6B" }
                Ball { readonly property real f: root.bounce(root.t); x: 14 + root.t * 104; y: 18 + f * 52; squash: f > 0.93 ? 1 : 0 }
            }
            Repeater { model: 9; Rectangle { required property int index; x: 95 + index * 16; y: 14; width: 5; height: 18; radius: 2.5; color: "#5B5148" } }
            Label { x: 246; y: 118; text: (parent.page + 1) + " / 12" }
        }
    }
    Component {
        id: novo
        Item {
            Sheet {
                x: 50; y: 6; width: 220; height: 144
                Repeater {
                    model: [[52, 30], [22, 38], [34, 34]]
                    Rectangle { required property int index; required property var modelData; x: 16 + index * 68; y: 14; width: 60; height: 48; radius: 7
                        readonly property bool on: index === 0 && root.t > 0.15
                        color: on ? "#D6E6F7" : "#F4EBD8"; border.width: on ? 2.4 : 1; border.color: on ? "#2E5283" : "#C9BBA0"
                        Rectangle { anchors.centerIn: parent; width: parent.modelData[0] * 0.8; height: parent.modelData[1] * 0.8; color: "#FFFFFF"; border.width: 1.6; border.color: "#6B7E93" } }
                }
                Rectangle { x: 16; y: 74; width: 188; height: 24; radius: 5; color: "#FFFFFF"; border.width: 1.4; border.color: "#A98A5E"
                    Row { x: 8; y: 8; spacing: 4; Repeater { model: 7; Rectangle { required property int index; width: [20, 10, 24, 14, 8, 22, 12][index]; height: 7; radius: 3; color: "#5E6C7C"; visible: root.t > 0.3 + index * 0.05 } } } }
                Slab { x: 112; y: 108; width: 92; height: 28; color: "#3F74B8"; sideColor: "#274C7E"; thickness: 5; radius: 8; press: root.t > 0.78 && root.t < 0.86 ? 1 : 0; Rectangle { anchors.centerIn: parent; width: 44; height: 7; radius: 3.5; color: "white" } }
            }
            Finger { x: root.t < 0.3 ? 96 : 208; y: root.t < 0.3 ? 44 : 128; down: (root.t > 0.12 && root.t < 0.2) || (root.t > 0.78 && root.t < 0.86); visible: root.t > 0.06 }
        }
    }
    Component {
        id: formatos
        Item {
            readonly property int at: Math.floor(root.t * 4) % 4
            Repeater {
                model: [[96, 54, "16:9"], [38, 68, "9:16"], [54, 54, "1:1"], [100, 43, "21:9"]]
                Item {
                    required property int index; required property var modelData
                    readonly property bool on: parent.at === index
                    x: [4, 110, 158, 218][index]; width: modelData[0]; height: 130
                    Sheet { width: parent.modelData[0]; height: parent.modelData[1]; y: 84 - height; color: parent.on ? "#FFE3B0" : "#FFFDF6"; elevation: parent.on ? 5 : 0
                        Ball { size: 18; anchors.centerIn: parent; visible: parent.parent.parent.on } }
                    Label { y: 94; width: parent.width; horizontalAlignment: Text.AlignHCenter; text: parent.modelData[2] }
                }
            }
        }
    }
    Component {
        id: teatro
        Item {
            readonly property real go: root.ramp(0.35, 0.65)
            Slab { x: 218; y: 74; width: 88; height: 66; color: "#F2C879"; sideColor: "#B98A3C"; radius: 6; thickness: 5; Rectangle { x: 6; y: -8; width: 34; height: 12; radius: 4; color: "#F2C879" } }
            Repeater {
                model: 3
                Sheet {
                    required property int index
                    x: index === 1 ? 88 + parent.go * 152 : (index === 0 ? 14 : 88 + (root.t > 0.66 ? 0 : 74)); y: index === 1 ? 18 + parent.go * 74 : 18
                    width: 62; height: 76; scale: index === 1 ? 1 - parent.go * 0.45 : 1; opacity: index === 1 && root.t > 0.66 ? 0 : 1; z: index === 1 ? 3 : 1
                    Rectangle { x: 6; y: 12; width: 50; height: 32; color: ["#BFD8F0", "#F6C9A0", "#C6E2B8"][parent.parent.index]; border.width: 1; border.color: "#8A7C6B" }
                    Bar { x: 6; y: 52; width: 40 } Bar { x: 6; y: 63; width: 26 }
                    Row { x: 8; y: -4; spacing: 6; Repeater { model: 5; Rectangle { width: 4; height: 11; radius: 2; color: "#5B5148" } } }
                    FlipIcon { visible: parent.parent.index === 0; x: 44; y: -5; name: "starFilled"; size: 18; color: "#F2B53B" }
                }
            }
            Finger { x: 120 + parent.go * 145; y: 60 + parent.go * 52; down: root.t > 0.3 && root.t < 0.66; visible: root.t > 0.2 && root.t < 0.72 }
        }
    }

    // ---------------------------------------------------------------- o editor
    Component {
        id: stageScene
        Item {
            readonly property real zoom: 1 + 0.9 * (root.ramp(0.12, 0.35) - root.ramp(0.62, 0.85))
            Slab { x: 52; y: 8; width: 216; height: 140; color: "#C8A378"; sideColor: "#96744A"; thickness: 7; radius: 9 }
            Frame {
                x: 62; y: 18; width: 196; height: 114
                Item { anchors.fill: parent; scale: parent.parent.zoom; transformOrigin: Item.Center
                    Rectangle { x: 0; y: 92; width: 196; height: 40; color: "#A9CE97" } Ball { x: 80; y: 58; size: 36 } Rectangle { x: 150; y: 14; width: 24; height: 24; radius: 12; color: "#F6CF5E" } }
            }
            Key { x: 278; y: 26; icon: "zoomIn"; hot: root.t > 0.12 && root.t < 0.3 }
            Key { x: 278; y: 66; icon: "zoomOut"; hot: root.t > 0.62 && root.t < 0.8 }
        }
    }
    Component {
        id: backstage
        Item {
            Rectangle { x: 8; y: 8; width: 304; height: 142; radius: 6; color: "#E9DDC4"; border.width: 1.4; border.color: "#C9B48C" }
            Label { x: 16; y: 12; text: qsTr("Backstage"); color: "#7A6844" }
            Frame { x: 84; y: 30; width: 170; height: 98; Rectangle { x: 0; y: 78; width: 170; height: 30; color: "#A9CE97" } Label { x: 118; y: 4; text: qsTr("Stage"); color: "#4A6E9A" } }
            Ball { x: 22 + root.ramp(0.3, 0.85) * 132; y: 74 - 14 * Math.abs(Math.sin(root.ramp(0.3, 0.85) * 9)); size: 34 }
        }
    }
    Component {
        id: traco
        Item {
            readonly property int last: Math.floor(root.ramp(0.05, 0.85) * 70)
            function py(i) { return 82 - 34 * Math.sin(i / 70 * Math.PI * 2.4) }
            Sheet { x: 22; y: 10; width: 276; height: 136 }
            Repeater { model: 71; Rectangle { required property int index; readonly property real w: 3 + 9 * Math.pow(Math.sin(index / 70 * Math.PI), 1.4); visible: index <= parent.last; x: 46 + index * 3.1 - w / 2; y: parent.py(index) - w / 2; width: w; height: w; radius: w / 2; color: "#3F74B8" } }
            ArtItem { x: 46 + parent.last * 3.1 - 8; y: parent.py(parent.last) - 47; width: 56; height: 56; source: "ferramentas/lapis.svg"; visible: root.t < 0.9 }
        }
    }
    Component {
        id: paineis
        Item {
            readonly property real m: root.ramp(0.1, 0.4) - root.ramp(0.88, 1)
            readonly property real r: root.ramp(0.5, 0.75) - root.ramp(0.88, 1)
            Frame { x: 92; y: 16; width: 200; height: 124 }
            Item {
                x: 20 + parent.m * 90; y: 42 - parent.m * 8; width: 96 + parent.r * 46; height: 78 + parent.r * 26
                Slab { x: 8; y: -17; width: 60; height: 26; color: "#FFE9A8"; sideColor: "#C9A83F"; thickness: 3; radius: 7; FlipIcon { x: 6; y: 3; name: "grip"; size: 12; color: "#6B6157" } }
                Sheet { anchors.fill: parent; elevation: root.t > 0.08 && root.t < 0.42 ? 10 : 2; Bar { x: 10; y: 14; width: 54 } Bar { x: 10; y: 28; width: 38 } Bar { x: 10; y: 42; width: 60 }
                    FlipIcon { anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 4; rotation: 45; name: "grip"; size: 13; color: "#8A7252" } }
                Finger { x: root.t < 0.46 ? 38 : parent.width - 9; y: root.t < 0.46 ? -5 : parent.height - 10; down: (root.t > 0.08 && root.t < 0.42) || (root.t > 0.48 && root.t < 0.77); visible: root.t < 0.84 }
            }
        }
    }
    Component {
        id: recolher
        Item {
            readonly property real k: root.ramp(0.28, 0.42) - root.ramp(0.72, 0.86)
            Slab { x: 14; y: 126; width: 292; height: 20; color: "#CFA063"; sideColor: "#8F6A38"; thickness: 5; radius: 6 }
            Slab { x: 34; y: 118; width: 66; height: 26; color: "#FFC98A"; sideColor: "#B98343"; thickness: 4; radius: 6; visible: parent.k > 0.9; FlipIcon { x: 7; y: 4; name: "brushes"; size: 13; color: "#2A2F45" } Bar { x: 25; y: 7; width: 30 } }
            Item {
                x: 112 - parent.k * 70; y: 34 + parent.k * 84; width: 120; height: 82; scale: 1 - parent.k * 0.6; opacity: parent.k > 0.9 ? 0 : 1; transformOrigin: Item.TopLeft
                Slab { x: 10; y: -18; width: 74; height: 28; color: "#FFC98A"; sideColor: "#B98343"; thickness: 3; radius: 7; FlipIcon { x: 7; y: 4; name: "brushes"; size: 13; color: "#2A2F45" } }
                Sheet { anchors.fill: parent; Bar { x: 12; y: 16; width: 70 } Bar { x: 12; y: 32; width: 48 } Bar { x: 12; y: 48; width: 80 } }
            }
            Finger { x: root.t < 0.5 ? 160 : 68; y: root.t < 0.5 ? 26 : 132; down: (root.t > 0.13 && root.t < 0.17) || (root.t > 0.21 && root.t < 0.27) || (root.t > 0.68 && root.t < 0.74) }
        }
    }

    // ---------------------------------------------------------------- desenho
    component Strokes: Item { // amostras de verdade, desenhadas pelo motor dos pincéis
        property var ids: []
        readonly property int at: Math.floor(root.t * ids.length) % Math.max(1, ids.length)
        Repeater {
            model: parent.ids
            Sheet {
                id: row
                required property int index; required property string modelData
                readonly property bool on: parent.at === index
                x: 8 + (index % 2) * 154; y: 6 + Math.floor(index / 2) * 76; width: 148; height: 68; elevation: on ? 5 : 0
                color: on ? "#EAF2FB" : "#FFFDF6"
                Image { anchors.fill: parent; anchors.margins: 6; source: "image://brushpreview/" + encodeURIComponent(row.modelData); sourceSize: Qt.size(272, 112); fillMode: Image.PreserveAspectFit; asynchronous: true }
            }
        }
    }
    Component { id: brushList; Strokes { ids: ["flippad.lapis", "flippad.nanquim", "flippad.t.aquarela", "flippad.giz"] } }
    Component { id: papercraft; Strokes { ids: ["flippad.papercraft.papel", "flippad.papercraft.papel-rasgado", "flippad.papercraft.papelao", "flippad.papercraft.cartolina"] } }
    Component { id: materiais; Strokes { ids: ["flippad.papercraft.papel-amassado", "flippad.papercraft.papelao-ondulado", "flippad.papercraft.cartolina-colorida", "flippad.papercraft.recorte"] } }
    Component {
        id: tamanho
        Item {
            readonly property real s: root.t < 0.5 ? root.ramp(0.05, 0.25) - root.ramp(0.3, 0.45) * 0.4 : 0.6
            readonly property real o: root.t < 0.5 ? 1 : 1 - 0.7 * (root.ramp(0.55, 0.72) - root.ramp(0.82, 0.96))
            Repeater {
                model: 2
                Item { required property int index; readonly property real v: index === 0 ? parent.s : parent.o; x: 24; y: 36 + index * 56; width: 150; height: 30
                    Rectangle { y: 11; width: 150; height: 8; radius: 4; color: "#D8C7A4" } Rectangle { y: 11; width: 150 * parent.v; height: 8; radius: 4; color: "#4A86C5" }
                    Slab { x: 150 * parent.v - 12; y: 3; width: 24; height: 24; color: "#FFFDF6"; sideColor: "#CDBB98"; thickness: 4; radius: 8 } }
            }
            Sheet { x: 200; y: 24; width: 104; height: 108
                Rectangle { x: 14; y: 46; width: 76; height: 12; color: "#7DB26B" }
                Rectangle { anchors.centerIn: parent; width: 14 + parent.parent.parent.s * 66; height: width; radius: width / 2; color: "#D9604A"; opacity: parent.parent.parent.o } }
        }
    }
    Component {
        id: cores
        Item {
            readonly property var tints: ["#D9604A", "#F2C64B", "#7DB26B", "#4A86C5", "#B9A3E3"]
            readonly property int at: Math.floor(root.t * 5) % 5
            Sheet { x: 18; y: 22; width: 96; height: 112; Grid { x: 14; y: 14; columns: 2; spacing: 9; Repeater { model: 5; Rectangle { required property int index; width: 30; height: 22; radius: 6; color: ["#D9604A", "#F2C64B", "#7DB26B", "#4A86C5", "#B9A3E3"][index]; border.width: index === Math.floor(root.t * 5) % 5 ? 3 : 1; border.color: "#3E342A" } } } }
            Sheet { x: 140; y: 12; width: 164; height: 132; Rectangle { x: 46; y: 30; width: 72; height: 72; radius: 36; color: parent.parent.parent.tints[parent.parent.parent.at]; border.width: 3; border.color: "#3E342A" } }
            ArtItem { x: 34 + (parent.at % 2) * 39; y: 4 + Math.floor(parent.at / 2) * 31; width: 38; height: 38; source: "ferramentas/conta-gotas.svg"; z: 5 }
        }
    }
    Component {
        id: camadas
        Item {
            readonly property real k: root.ramp(0.12, 0.4) - root.ramp(0.72, 0.95)
            Repeater {
                model: 3
                Item {
                    id: leaf
                    required property int index
                    x: 84 + index * parent.k * 32 - parent.k * 30; y: 32 - index * parent.k * 22 + parent.k * 20; width: 150; height: 96
                    Rectangle { anchors.fill: parent; radius: 4; color: leaf.index === 0 ? "#DCECF9" : "#22FFFFFF"; border.width: 1.8; border.color: "#6B7E93"; opacity: leaf.index === 0 ? 1 : 0.35 + parent.parent.k * 0.6 }
                    Rectangle { visible: leaf.index === 0; x: 2; y: 66; width: 146; height: 28; color: "#A9CE97" }
                    Ball { visible: leaf.index === 1; x: 54; y: 36; size: 38 }
                    FlipIcon { visible: leaf.index === 2; x: 104; y: 10; name: "starFilled"; size: 30; color: "#F2B53B" }
                }
            }
        }
    }

    // ---------------------------------------------------------------- animação
    component Strip: Item { // uma fita de quadros
        id: strip
        property int count: 8
        property int now: -1
        property var blank: []
        width: count * 25; height: 30
        Repeater { model: strip.count; Cell { required property int index; x: index * 25; y: 2; now: index === strip.now; full: strip.blank.indexOf(index) < 0
            Rectangle { visible: parent.full; anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: "#EE8A45" } } }
    }
    Component {
        id: quadros
        Item {
            readonly property int n: 2 + (root.t > 0.2 ? 1 : 0) + (root.t > 0.45 ? 1 : 0) + (root.t > 0.7 ? 1 : 0)
            Sheet { x: 74; y: 46; width: 232; height: 60; Strip { x: 14; y: 14; count: parent.parent.parent.n; now: count - 1; blank: [count - 1] } }
            Key { x: 22; y: 58; icon: "plus"; hot: (root.t > 0.15 && root.t < 0.22) || (root.t > 0.4 && root.t < 0.47) || (root.t > 0.65 && root.t < 0.72) }
            Finger { x: 39; y: 74; down: (root.t > 0.15 && root.t < 0.22) || (root.t > 0.4 && root.t < 0.47) || (root.t > 0.65 && root.t < 0.72) }
        }
    }
    Component {
        id: duplicar
        Item {
            readonly property bool two: root.t > 0.28
            readonly property real out: root.ramp(0.68, 0.84)
            Key { x: 100; y: 104; icon: "duplicate"; hot: root.t > 0.2 && root.t < 0.3 }
            Key { x: 184; y: 104; icon: "trash"; ink: "#C0392B"; hot: root.t > 0.6 && root.t < 0.7 }
            Repeater {
                model: 4
                Sheet { required property int index; readonly property bool copy: index === 2; readonly property bool gone: index === 3
                    x: [20, 90, 160, 230][index]; y: gone ? 24 + parent.out * 46 : 24; width: 62; height: 62; opacity: copy ? (parent.two ? 1 : 0) : (gone ? 1 - parent.out : 1); elevation: copy && root.t < 0.42 ? 8 : 0
                    Ball { x: [6, 18, 18, 34][parent.parent.index]; y: [8, 24, 24, 10][parent.parent.index]; size: 20 } }
            }
        }
    }
    Component {
        id: fps
        Item {
            Repeater {
                model: [6, 12, 24]
                Item { required property int index; required property int modelData; y: 10 + index * 48; width: 320; height: 42
                    // (o relógio da cena anda a 12 por segundo: o de 24 usa o relógio liso)
                    readonly property real at: root.moving ? Math.floor(root.clock * 3 * modelData) / (3 * modelData) : root.info.still
                    Rectangle { x: 54; y: 34; width: 250; height: 2; color: "#8A7C6B" }
                    Label { x: 6; y: 12; text: parent.modelData + " fps" }
                    Ball { size: 22; x: 58 + parent.at * 220; y: 10 } }
            }
        }
    }
    Component {
        id: timelineScene
        Item {
            readonly property int at: Math.floor(root.t * 8) % 8
            Frame { x: 104; y: 4; width: 112; height: 64; Ball { x: 8 + parent.parent.at * 11; y: 8 + root.bounce(parent.parent.at / 8) * 28; size: 20 } }
            Sheet { x: 40; y: 78; width: 240; height: 72; Strip { x: 20; y: 6; now: parent.parent.parent.at } Strip { x: 20; y: 34; now: parent.parent.parent.at; blank: [3, 4, 5] } }
            Rectangle { x: 69 + parent.at * 25; y: 72; width: 3; height: 76; radius: 1.5; color: "#C0392B"; Rectangle { x: -5; y: -4; width: 13; height: 11; radius: 4; color: "#C0392B" } }
        }
    }
    Component {
        id: onion
        Item {
            readonly property int at: 1 + Math.floor(root.t * 4) % 4
            function px(i) { return 22 + i * 38 }
            function py(i) { return 18 + root.bounce(i / 6 + 0.02) * 58 }
            Frame { x: 40; y: 6; width: 240; height: 144; Rectangle { x: 0; y: 112; width: 240; height: 3; color: "#8A7C6B" }
                Ball { x: parent.parent.px(parent.parent.at - 1); y: parent.parent.py(parent.parent.at - 1); size: 34; color: "#884E94FF"; border.color: "#4E94FF" }
                Ball { x: parent.parent.px(parent.parent.at + 1); y: parent.parent.py(parent.parent.at + 1); size: 34; color: "#88F2A03C"; border.color: "#E07A10" }
                Ball { x: parent.parent.px(parent.parent.at); y: parent.parent.py(parent.parent.at); size: 34; color: "#4A4138"; border.color: "#1B1712" } }
        }
    }
    Component {
        id: movimentos
        Item {
            Frame { x: 90; y: 6; width: 140; height: 144; Rectangle { x: 0; y: 124; width: 140; height: 20; color: "#A9CE97" }
                Rectangle { x: 48; y: 52; width: 44; height: 74; radius: 16; color: "#4A86C5"; border.width: 2; border.color: "#274C7E" }
                Rectangle { x: 50; y: 14; width: 40; height: 40; radius: 20; color: "#F3CBA2"; border.width: 2; border.color: "#8A5A30" }
                Rectangle { x: 88; y: 58; width: 44; height: 13; radius: 6.5; color: "#F3CBA2"; border.width: 2; border.color: "#8A5A30"; transformOrigin: Item.Left; rotation: -40 + 26 * Math.sin(root.t * Math.PI * 4) } }
        }
    }

    // ---------------------------------------------------------------- áudio e mídia
    component Wave: Slab { // um clipe de som
        id: wave
        property color tint: "#F3C35B"
        color: tint; sideColor: Qt.darker(tint, 1.4); thickness: 4; radius: 6; height: 34
        Row { anchors.centerIn: parent; spacing: 2; Repeater { model: Math.floor((wave.width - 12) / 5); Rectangle { required property int index; anchors.verticalCenter: parent.verticalCenter; width: 3; radius: 1.5; height: 5 + 18 * Math.abs(Math.sin(index * 1.7) * Math.cos(index * 0.6)); color: "#5B4410" } } }
    }
    Component {
        id: som
        Item {
            readonly property real drop: root.ramp(0.08, 0.3)
            Repeater { model: 2; Rectangle { required property int index; x: 14; y: 62 + index * 44; width: 292; height: 38; radius: 5; color: "#F4EBD8"; border.width: 1; border.color: "#C9BBA0" } }
            Wave { x: 90; y: 6 + parent.drop * 57; width: 150; opacity: root.t < 0.03 ? 0 : 1; elevation: parent.drop < 1 ? 8 : 0 }
            Wave { x: 176; y: 107; width: 74; tint: "#9CCB8A" }
            Rectangle { x: 60 + root.ramp(0.4, 1) * 230; y: 52; width: 3; height: 96; radius: 1.5; color: "#C0392B"; Rectangle { x: -5; y: -4; width: 13; height: 11; radius: 4; color: "#C0392B" } }
        }
    }
    Component {
        id: albums
        Item {
            Sheet { x: 12; y: 8; width: 132; height: 138; Repeater { model: 4; Item { required property int index; x: 8; y: 8 + index * 32; width: 112; height: 28
                Rectangle { anchors.fill: parent; radius: 6; color: index === 1 ? "#D6E6F7" : "#F4EBD8" } FlipIcon { x: 6; y: 6; name: "audio"; size: 15; color: "#2E5283" } Bar { x: 28; y: 11; width: [44, 34, 50, 28][index] } FlipIcon { x: 90; y: 6; name: "plus"; size: 15; color: "#2E5283" } } } }
            Rectangle { x: 164; y: 62; width: 146; height: 40; radius: 5; color: "#F4EBD8"; border.width: 1; border.color: "#C9BBA0" }
            Wave { visible: root.t > 0.34; x: 124 + root.ramp(0.34, 0.56) * 52; y: 44 + root.ramp(0.34, 0.56) * 20; width: 96 }
            Finger { x: 118; y: 62; down: root.t > 0.24 && root.t < 0.34; visible: root.t < 0.5 }
        }
    }
    Component {
        id: midia
        Item {
            readonly property real k: root.ramp(0.15, 0.35)
            Frame { x: 60; y: 6; width: 200; height: 144
                Item { anchors.fill: parent; opacity: 1 - parent.parent.k * 0.62; Rectangle { anchors.fill: parent; color: "#A9CDF0" } Rectangle { y: 96; width: 200; height: 50; color: "#7DA86B" } Rectangle { x: 62; y: 40; width: 76; height: 76; radius: 38; color: "#C98A5A" } Rectangle { x: 80; y: 62; width: 10; height: 14; radius: 5; color: "#4A3420" } Rectangle { x: 110; y: 62; width: 10; height: 14; radius: 5; color: "#4A3420" } }
                Repeater { model: 48; Rectangle { required property int index; readonly property real a: index / 48 * Math.PI * 2 - 1.4; visible: index / 48 < root.ramp(0.42, 0.8); x: 100 + 40 * Math.cos(a) - 3; y: 78 + 40 * Math.sin(a) - 3; width: 6; height: 6; radius: 3; color: "#1F3A5F" } } }
        }
    }
    Component {
        id: faixas
        Item {
            Sheet {
                x: 10; y: 8; width: 300; height: 140
                Repeater {
                    model: [["pencil", root.theme.kindDrawing, 0, 220], ["image", root.theme.kindImage, 60, 120], ["play", root.theme.kindVideo, 30, 170], ["audio", root.theme.kindAudio, 90, 130]]
                    Item { required property int index; required property var modelData; x: 10; y: 8 + index * 32; width: 280; height: 27
                        FlipIcon { x: 4; y: 5; name: parent.modelData[0]; size: 16; color: "#2E5283" }
                        Rectangle { x: 34; width: 240; height: 26; radius: 4; color: "#F4EBD8" }
                        Rectangle { x: 36 + parent.modelData[2]; y: 3; width: parent.modelData[3]; height: 20; radius: 4; color: parent.modelData[1]; border.width: 1; border.color: "#5B5148" } }
                }
            }
            Rectangle { x: 60 + root.t * 226; y: 8; width: 3; height: 138; radius: 1.5; color: "#C0392B" }
        }
    }

    // ---------------------------------------------------------------- recursos avançados
    Component {
        id: vfx
        Item {
            readonly property int at: Math.floor(root.t * 4) % 4
            Sheet { x: 86; y: 8; width: 148; height: 138
                Item { id: glow; anchors.centerIn: parent; width: 1; height: 1
                    Rectangle { visible: root.t >= 0.5 && root.t < 0.75; anchors.centerIn: parent; width: 122; height: 122; radius: 61; color: "#55F6CF5E" }
                    Rectangle { visible: root.t >= 0.5 && root.t < 0.75; anchors.centerIn: parent; width: 98; height: 98; radius: 49; color: "#66F6CF5E" }
                    FlipIcon { visible: root.t >= 0.25 && root.t < 0.5; anchors.centerIn: parent; name: "starFilled"; size: 112; depth: 0; color: "#2A2F45" }
                    FlipIcon { anchors.centerIn: parent; name: "starFilled"; size: 90; depth: 0; color: "#F2A03C" }
                    Grid { visible: root.t >= 0.75; anchors.centerIn: parent; columns: 7; spacing: 5; Repeater { model: 49; Rectangle { required property int index; readonly property real far: Math.hypot(index % 7 - 3, Math.floor(index / 7) - 3); width: 6; height: 6; radius: 3; color: "#7A3E10"; opacity: far < 2.2 ? 0.75 : 0 } } } } }
            Repeater { model: 4; Rectangle { required property int index; x: 270; y: 28 + index * 28; width: 22; height: 18; radius: 5; color: parent.at === index ? "#4A86C5" : "#FFFDF6"; border.width: 1.4; border.color: "#6B7E93" } }
        }
    }
    Component {
        id: transformar
        Item {
            readonly property real k: root.ramp(0.12, 0.45) - root.ramp(0.75, 0.96)
            Frame { x: 40; y: 4; width: 240; height: 148 }
            Item {
                x: 96 + parent.k * 44; y: 44; width: 74; height: 62; rotation: parent.k * 24; scale: 1 + parent.k * 0.4
                Slab { anchors.fill: parent; anchors.margins: 6; color: "#7DB26B"; sideColor: "#4B7A3C"; thickness: 5; radius: 12 }
                Rectangle { anchors.fill: parent; color: "transparent"; border.width: 1.6; border.color: "#2E5283" }
                Repeater { model: [[0, 0], [1, 0], [0, 1], [1, 1], [0.5, -0.35]]; Rectangle { required property var modelData; x: modelData[0] * parent.width - 6; y: modelData[1] * parent.height - 6; width: 12; height: 12; radius: modelData[1] < 0 ? 6 : 3; color: "#FFFDF6"; border.width: 2; border.color: "#2E5283" } }
            }
        }
    }
    Component {
        id: chaves
        Item {
            readonly property real k: Math.max(0, Math.min(1, (root.t - 0.2) / 0.6))
            Rectangle { x: 160 - width / 2; y: 50 - height / 2; width: 44 + parent.k * 60; height: width; radius: width / 2; color: "#F6CF5E"; opacity: 0.15 + parent.k * 0.4 }
            Ball { x: 142; y: 32; size: 36 }
            Sheet { x: 34; y: 106; width: 252; height: 40; Rectangle { x: 62; y: 17; width: 128; height: 3; color: "#8FA6BE" }
                Repeater { model: 2; Rectangle { required property int index; x: 56 + index * 128; y: 12; width: 13; height: 13; rotation: 45; color: "#E8604A"; border.width: 1.4; border.color: "#7A2A1C" } } }
            Rectangle { x: 60 + root.t * 208; y: 98; width: 3; height: 50; radius: 1.5; color: "#C0392B" }
        }
    }
    Component {
        id: exportar
        Item {
            readonly property real k: root.ramp(0.15, 0.55)
            Repeater { model: 4; Sheet { required property int index; x: 26 + index * 7 * (1 - parent.k); y: 34 + index * 7 * (1 - parent.k); width: 84; height: 62; opacity: 1 - parent.k * 0.4; Ball { x: 10 + parent.parent.index * 12; y: 20; size: 22 } } }
            FlipIcon { x: 142; y: 58; name: "chevronRight"; size: 34; color: "#2E5283"; opacity: 0.4 + 0.6 * parent.k }
            Repeater { model: [["MP4", "#A9CDF0"], ["GIF", "#F6C9A0"], ["PNG", "#C6E2B8"]]
                Sheet { required property int index; required property var modelData; x: 196 + index * 14; y: 18 + index * 36; width: 86; height: 34; color: modelData[1]; opacity: root.t > 0.5 + index * 0.1 || !root.moving ? 1 : 0; elevation: 3
                    Label { anchors.centerIn: parent; text: parent.parent.modelData[0]; font.pixelSize: 13 } } }
        }
    }
    Component {
        id: modos
        Item {
            readonly property int at: Math.floor(root.t * 4) % 4
            readonly property bool sides: at === 0
            Slab { x: 40; y: 6; width: 240; height: 144; color: "#D9B98A"; sideColor: "#9C7A48"; thickness: 6; radius: 9 }
            Sheet { x: 48; y: 16; width: 26; height: parent.at === 0 ? 76 : 116; visible: parent.at < 2; Repeater { model: 4; Rectangle { required property int index; x: 6; y: 6 + index * 16; width: 13; height: 11; radius: 3; color: "#BFD8F0" } } }
            Frame { x: [80, 80, 48, 48][parent.at]; y: 16; width: [130, 190, 222, 222][parent.at]; height: [76, 116, 54, 122][parent.at]; Ball { anchors.centerIn: parent; size: 26 } }
            Sheet { x: 216; y: 16; width: 56; height: 76; visible: parent.sides; Bar { x: 7; y: 12; width: 38 } Bar { x: 7; y: 28; width: 38 } Bar { x: 7; y: 44; width: 38 } }
            Sheet { x: 48; y: parent.at === 0 ? 98 : 76; width: 222; height: parent.at === 0 ? 36 : 58; visible: parent.at === 0 || parent.at === 2; Strip { x: 8; y: 2; count: 8 } }
        }
    }
}
