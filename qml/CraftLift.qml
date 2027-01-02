import QtQuick
import FlipPad 1.0

// Levanta da mesa (protótipo 3D, dez/2026) um conjunto de peças GRANDES sem repintá-las: o conteúdo sobe em direção à
// câmera (cresce um pouco e vai para cima na tela) e a sombra fica na mesa, mais longe, maior e mais macia — tudo na GPU.
// `height3d` = px acima da mesa (0 = apoiado).
Item {
    id: lift
    property real height3d: 0
    property real radius: 14
    property real shadowOpacity: 0.55
    default property alias content: holder.data

    CraftShadow {
        readonly property real h: lift.height3d
        visible: h > 0.5
        blur: 18
        radius: lift.radius
        x: -blur + h * 0.38
        y: -blur + h * 0.6
        width: lift.width + 2 * blur
        height: lift.height + 2 * blur
        scale: 1 + h * 0.004
        opacity: lift.shadowOpacity * Math.min(1, h / 8) * Math.max(0.25, 1 - h / 160)
    }
    Item {
        id: holder
        width: lift.width
        height: lift.height
        transform: [
            Scale { origin.x: lift.width / 2; origin.y: lift.height / 2; xScale: 1 + lift.height3d * 0.0016; yScale: xScale },
            Translate { y: -lift.height3d * 0.5 }
        ]
    }
}
