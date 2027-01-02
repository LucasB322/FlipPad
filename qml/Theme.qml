import QtQuick

// Identidade visual do FlipPad (V.3 ateliê + Mega Update, Parte 3): mesa de madeira clara no editor, papel laranja
// recortado na abertura e no Teatro (o vídeo de referência), folhas de papel com borda a lápis, caderno de espiral,
// tinta azul-marinho e a estrela amarela. As cores da logo e dos ícones ficam em branding/ (a fonte da marca).
// São só constantes: cada componente cria a sua instância (nada precisa ser repassado).
QtObject {
    readonly property color cream: "#F4E6CF"      // folha de papel creme (painéis)
    readonly property color creamDark: "#EAD9BC"  // papel mais escuro (faixas, campos)
    readonly property color panel: "#F4E6CF"
    readonly property color panelEdge: "#D6C09C"  // o fio do papel (borda dos cartões)
    readonly property color pencil: "#B09775"     // fio mais marcado (divisões)
    readonly property color ink: "#3A3128"        // texto: marrom-grafite quente
    readonly property color inkSoft: "#85745E"    // texto secundário
    readonly property color blue: "#4A86C5"       // o azul das referências (papel tingido, não neon)
    readonly property color blueDark: "#2F66A6"
    readonly property color blueSoft: "#D4E4F3"
    readonly property color orange: "#FF9F1C"     // laranja da marca
    readonly property color orangeSoft: "#FFE3B0"
    readonly property color paper: "#FBF3E4"      // papel dos botões e cartões (creme claro)
    readonly property color gridLine: "#CFE3F2"
    readonly property color ruled: "#D7E6F2"      // pauta do caderno (timeline)
    readonly property color margin: "#F2A59C"     // margem vermelha do caderno
    readonly property color danger: "#CC4E3B"
    readonly property color desk: "#D8BC93"       // o papelão kraft da mesa...
    readonly property color deskDark: "#BD9A6D"   // ...e as fibras
    readonly property color pencilYellow: "#FFC83D"
    // tipos de item (Mega Update): a mesma cor na timeline, nas camadas e nos painéis
    readonly property color mediaImage: "#9BD6A8"  // verde-claro: imagem
    readonly property color mediaVideo: "#F4A9C6"  // rosa pastel: vídeo
    readonly property int radius: 12
    // --- a interface de papel das imagens de referência (dez/2026)
    readonly property color iconInk: "#2E5283"    // ícones de linha: azul-ardósia
    readonly property color tan: "#EAD4B1"        // faixas e encaixes (cabeçalho da timeline, zoom, frame atual)
    readonly property color tanDark: "#D3B88F"
    readonly property color khaki: "#A99781"      // etiquetas sobre o Stage (timecode, contador): papel pardo
    readonly property color page: "#F9F2E2"       // a folha do caderno da timeline
    readonly property color wood: "#C8A378"       // moldura do Stage: papelão grosso
    readonly property color woodDark: "#A4805A"
    readonly property color amber: "#E8A33A"      // quadro atual na timeline
    // cores dos ícones (como nas referências: cada ação com a sua)
    readonly property color iconFolder: "#D6942C"
    readonly property color iconSave: "#3E73B2"
    readonly property color iconGreen: "#4E965A"
    readonly property color iconRed: "#C4574A"
    readonly property color iconGear: "#5D7895"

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
    readonly property color action: "#3B76B8"        // ações principais: azul (texto branco com contraste AA)
    readonly property color actionEdge: "#2A5A92"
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
