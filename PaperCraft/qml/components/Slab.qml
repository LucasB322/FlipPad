import QtQuick
import PaperCraft 1.0

// UMA PEÇA que ocupa exatamente o próprio item: a face mais a parede da frente (embaixo) e a da direita. A sombra cai
// para fora. O conteúdo fica sobre a face e desce junto quando a peça é apertada. Bandeja: `recess` > 0 (o conteúdo
// continua medido pela face; quem usa desconta a borda, `rim`).
Item {
    id: slab
    default property alias content: inner.data
    property alias surface: surface
    property alias face: inner
    property alias material: surface.material
    property alias color: surface.color
    property alias sideColor: surface.sideColor
    property alias floorColor: surface.floorColor
    property alias accent: surface.accent
    property alias accentWidth: surface.accentWidth
    property alias thickness: surface.thickness
    property alias elevation: surface.elevation
    property alias radius: surface.radius
    property alias roughness: surface.roughness
    property alias recess: surface.recess
    property alias rim: surface.rim
    property alias shadow: surface.shadow
    property alias sheets: surface.sheets
    property alias variant: surface.variant
    property alias press: surface.press
    readonly property real wallX: Math.round(surface.thickness * 0.30)
    readonly property real wallY: Math.round(surface.thickness * 0.85)

    CraftSurface {
        id: surface
        width: Math.max(0, slab.width - slab.wallX)
        height: Math.max(0, slab.height - slab.wallY)
    }
    Item {
        id: inner
        x: surface.sinkX
        y: surface.sinkY
        width: surface.width
        height: surface.height
    }
}
