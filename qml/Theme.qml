import QtQuick

// Identidade visual do FlipPad no ATELIÊ (V.3 redesign): mesa de madeira clara, folhas de papel com borda a lápis,
// tinta azul-marinho, azul e laranja da marca. As cores da logo e dos ícones ficam em branding/ (a fonte da marca).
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
    readonly property int radius: 14
}
