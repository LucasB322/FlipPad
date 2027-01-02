import QtQuick
import PaperCraft 1.0

// ABRIR E FECHAR painéis, menus, diálogos e bilhetes (PaperCraft, dez/2026): um deslize curto a partir do lugar de onde a
// peça sai, como uma ficha tirada de uma bandeja, e o mesmo caminho de volta. Sem giro, sem escala, sem quique.
//
// A interface é a do ajudante atual (target, open, from, tilt, foldOnClose), então as telas reaproveitadas o usam sem
// mudança; `tilt` é aceito e ignorado (nada gira nesta versão).
//
// Um número só manda em tudo (PanelMotion, em C++): `progress`. Posição e opacidade são contas em cima dele; abrir e
// fechar rápido, no meio do caminho, continua de onde está. Enquanto fecha, os toques já passam para o que está embaixo.
Item {
    id: motion
    property Item target: null
    property bool open: false
    property string from: "top"     // de onde a peça sai: "top", "bottom", "left", "right" ou "center"
    property real tilt: 0
    property bool foldOnClose: true // diálogos cujo conteúdo muda ao fechar: só a abertura é animada
    property real distance: 18      // px do deslize
    property bool backed: true      // com fundo sólido (falso: o alvo é uma grade de botões soltos)
    readonly property bool animated: !gestures.reduceMotion
    readonly property alias state: panel.state
    readonly property alias progress: panel.progress
    readonly property bool shown: panel.shown
    visible: false

    PanelMotion {
        id: panel
        open: motion.open
        animated: motion.animated
        closeMs: motion.foldOnClose ? 180 : 0
    }
    Translate {
        id: slide
        readonly property real left: motion.distance * (1 - panel.progress)
        x: motion.from === "left" ? -left : motion.from === "right" ? left : 0
        y: motion.from === "top" ? -left : motion.from === "bottom" ? left : motion.from === "center" ? left * 0.6 : 0
    }
    // o que está por cima é sólido: os toques não passam para o que está embaixo (fechando, passam)
    SolidPiece { item: motion.target; active: panel.shown; leaving: panel.closing }
    Loader {
        parent: motion.target
        z: -0.5
        active: motion.backed && motion.target !== null && (panel.shown || item !== null)
        sourceComponent: Component { Backing { width: motion.target ? motion.target.width : 0; height: motion.target ? motion.target.height : 0 } }
    }
    onTargetChanged: if (motion.target) motion.target.transform = [slide]
    Component.onCompleted: if (motion.target) motion.target.transform = [slide]

    Binding { target: motion.target; property: "visible"; value: panel.shown; when: motion.target !== null }
    Binding { target: motion.target; property: "opacity"; value: Math.min(1, panel.progress * 2.4); when: motion.target !== null }
}
