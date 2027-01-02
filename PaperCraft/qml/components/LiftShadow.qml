import QtQuick
import PaperCraft 1.0

// A sombra de uma peça ERGUIDA: pintada uma vez por tamanho; conforme a peça sobe (`lift` 0..1), ela se afasta e aparece.
// Só posição e opacidade mudam (na GPU): levantar uma janela inteira não repinta nada.
CraftSurface {
    id: root
    property real lift: 0
    property real strength: 0.85
    shadowOnly: true
    elevation: 26
    radius: 16
    z: -3
    opacity: root.lift * root.strength
    visible: opacity > 0.01
    x: -5 * (1 - root.lift)
    y: -8 * (1 - root.lift)
}
