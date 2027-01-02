import QtQuick
import FlipPad 1.0

// Uma PEÇA FÍSICA de papercraft (protótipo 3D, dez/2026): a face fica exatamente no lugar do item — o layout não muda —
// e a parede da frente e a sombra projetada ficam para fora dele (CraftSlab, C++). O conteúdo vai na face e desce junto
// quando a peça é apertada (`press`); `elevation` levanta a peça da superfície (a sombra se afasta e fica macia).
Item {
    id: box
    property alias material: slab.material
    property alias color: slab.color
    property alias sideColor: slab.sideColor
    property alias thickness: slab.thickness
    property alias elevation: slab.elevation
    property alias press: slab.press
    property alias radius: slab.radius
    property alias roughness: slab.roughness
    property alias recess: slab.recess
    property alias rim: slab.rim
    property alias floorColor: slab.floorColor
    property alias sheets: slab.sheets
    property alias shadowStrength: slab.shadowStrength
    property alias seedKey: slab.seedKey
    readonly property alias face: face
    readonly property real sink: slab.sink
    readonly property real sinkX: slab.sinkX
    default property alias content: face.data

    CraftSlab {
        id: slab
        x: -padLeft
        y: -padTop
        width: box.width + padLeft + padRight
        height: box.height + padTop + padBottom
        seedKey: box.objectName
    }
    Item {
        id: face
        width: box.width
        height: box.height
        x: slab.sinkX
        y: slab.sink
    }
}
