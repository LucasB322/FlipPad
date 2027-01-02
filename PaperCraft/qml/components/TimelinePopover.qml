import QtQuick
import PaperCraft 1.0

// FICHA PRESA À DIVISA (Onion skin, Vista da timeline): sai de trás da timeline e fica apoiada logo ACIMA da divisa.
//
// Ela mora na camada das janelas do editor, por cima da divisa e do caderno. Antes morava DENTRO do caderno e crescia para
// cima: como a divisa é vizinha do caderno e vem por cima dele, o trilho e o puxador passavam sobre os controles e ficavam
// com os toques. Aqui não há disputa: a ficha termina antes da divisa e a acompanha quando ela é arrastada, recolhida ou
// aberta. Faltando altura (celular deitado), o conteúdo usa a disposição deitada (`wide`); em último caso, rola.
Item {
    id: root
    property bool open: false
    property real dividerTop: 0      // onde a divisa começa (com o puxador), nas medidas de quem contém a ficha
    property real rightEdge: parent ? parent.width - 14 : 0
    readonly property bool snug: root.dividerTop < 158     // celular pequeno deitado, com o Stage no mínimo: menos folga
    readonly property real topLimit: root.snug ? 4 : 8     // a ficha pode cobrir a barra de cima, mas não sair da tela
    property real tallWidth: 272
    property real wideWidth: 0       // 0: não há disposição deitada
    property real wideMinWidth: root.wideWidth // a mais estreita em que ela ainda cabe
    property bool preferWide: false  // celular: deitada sempre que couber, para cobrir menos do Stage
    property real tallHeight: 0      // altura do conteúdo em pé (não pode depender da disposição atual)
    property real contentHeight: 0   // altura do conteúdo na disposição atual
    readonly property real padding: root.snug ? 8 : 12
    readonly property real room: root.dividerTop - root.topLimit // o que cabe entre o alto da tela e a divisa
    readonly property bool wide: root.wideWidth > 0 && parent !== null && parent.width >= root.wideMinWidth + 16
                                 && (root.preferWide || root.tallHeight + 2 * root.padding + 6 > root.room)
    readonly property real innerWidth: root.width - 2 * root.padding
    readonly property alias scrolling: flick.interactive
    default property alias content: holder.data

    visible: false // quem mostra e esconde é o PaperMotion
    width: Math.min(root.wide ? root.wideWidth : root.tallWidth, parent ? parent.width - 16 : 0)
    // com menos que isto não dá para usar: aí a ficha passa por cima da divisa (que não recebe os toques embaixo dela)
    height: Math.min(root.contentHeight + 2 * root.padding + 6, Math.max(root.room, 110))
    x: Math.max(8, Math.min(root.rightEdge, parent ? parent.width - 8 : 0) - root.width)
    y: Math.max(root.topLimit, root.dividerTop - root.height)

    PaperPanel { }
    Flickable {
        id: flick
        anchors.fill: parent
        anchors.topMargin: interactive ? 6 : 0
        anchors.bottomMargin: interactive ? 8 : 0
        contentWidth: width
        contentHeight: root.contentHeight + 2 * root.padding + 6 - (interactive ? 14 : 0)
        interactive: root.contentHeight + 2 * root.padding + 6 > root.height + 0.5
        clip: interactive // sem rolagem, as sombras dos botões podem passar da borda
        boundsBehavior: Flickable.StopAtBounds
        Item {
            id: holder
            x: root.padding
            y: root.padding - (flick.interactive ? 6 : 0)
            width: root.innerWidth
            height: root.contentHeight
        }
    }
    PaperMotion { target: root; open: root.open; from: "bottom" }
}
