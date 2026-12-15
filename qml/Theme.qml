import QtQuick

// Identidade visual do FlipPad (V.3 ateliê + Mega Update, Parte 3): mesa de madeira clara no editor, papel laranja
// recortado na abertura e no Teatro (o vídeo de referência), folhas de papel com borda a lápis, caderno de espiral,
// tinta azul-marinho e a estrela amarela. As cores da logo e dos ícones ficam em branding/ (a fonte da marca).
// São só constantes: cada componente cria a sua instância (nada precisa ser repassado).
QtObject {
    readonly property color cream: "#FBF5E6"      // folha de papel (painéis)
    readonly property color creamDark: "#EFE3C6"  // papel mais escuro (faixas, campos)
    readonly property color panel: "#FBF5E6"
    readonly property color panelEdge: "#C9B48D"  // contorno a lápis dos cartões
    readonly property color pencil: "#9C8763"     // traço de lápis mais marcado (divisões, contornos de seleção)
    readonly property color ink: "#2A2F45"        // tinta azul-marinho (texto e ícones)
    readonly property color inkSoft: "#7A6F5E"    // grafite claro (texto secundário)
    readonly property color blue: "#3C8DFF"
    readonly property color blueDark: "#1F6FE0"
    readonly property color blueSoft: "#DDECFF"
    readonly property color orange: "#FF9F1C"     // laranja da marca
    readonly property color orangeSoft: "#FFE3B0"
    readonly property color paper: "#FFFDF7"      // papel branco (botões, cartões)
    readonly property color gridLine: "#CFE3F2"
    readonly property color ruled: "#D7E6F2"      // pauta do caderno (timeline)
    readonly property color margin: "#F2A59C"     // margem vermelha do caderno
    readonly property color danger: "#E8553C"
    readonly property color desk: "#DEC59D"       // mesa: madeira clara...
    readonly property color deskDark: "#C29E6C"   // ...e os veios
    readonly property color pencilYellow: "#FFC83D"
    // tipos de item (Mega Update): a mesma cor na timeline, nas camadas e nos painéis
    readonly property color mediaImage: "#9BD6A8"  // verde-claro: imagem
    readonly property color mediaVideo: "#F4A9C6"  // rosa pastel: vídeo
    readonly property int radius: 14

    // --- Mega Update, Parte 3: a paleta do vídeo de referência (papel recortado, caderno de espiral, a estrela)
    readonly property color orangePaper: "#EBA753"   // papel laranja da abertura e do Teatro
    readonly property color orangePaperDark: "#D9913C"
    readonly property color cutInk: "#231F20"        // contorno grosso dos recortes (cadernos do Teatro, adesivos)
    readonly property color notebook: "#F3EEDC"      // papel do caderno da logo
    readonly property color starYellow: "#ECC24F"    // a estrela
    readonly property color starInk: "#B8860B"       // estrela sobre papel claro (contraste suficiente)
    readonly property color softGreen: "#9BD6A8"
    readonly property color pastelPink: "#F4A9C6"
    readonly property color skyBlue: "#8FC1F2"
    readonly property color action: "#1F66D1"        // ações principais: azul intenso (texto branco com contraste AA)
    readonly property color actionEdge: "#164FA6"
    readonly property color textOnOrange: "#4A2E12"      // texto sobre o papel laranja (contraste AA)
    // tipos de conteúdo (timeline, camadas, painéis): a mesma cor em todo lugar
    readonly property color kindDrawing: "#8FC1F2"   // desenho
    readonly property color kindImage: mediaImage    // imagem
    readonly property color kindVideo: mediaVideo    // vídeo
    readonly property color kindAudio: "#F6C177"     // áudio
    readonly property color kindEffects: "#C9B6F2"   // efeitos
    // tipografia: uma escala só (títulos, subtítulos, corpo, nome de ferramenta, legenda)
    readonly property int textTitle: 20
    readonly property int textSubtitle: 15
    readonly property int textBody: 13
    readonly property int textTool: 12
    readonly property int textCaption: 11
    // movimento: rápido e discreto; "Reduzir animações" (preferências) zera as durações
    readonly property bool reduceMotion: typeof gestures !== "undefined" && gestures !== null && gestures.reduceMotion
    readonly property int quick: reduceMotion ? 0 : 140
    readonly property int normal: reduceMotion ? 0 : 220
}
