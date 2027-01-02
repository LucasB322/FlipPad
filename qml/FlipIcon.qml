import QtQuick
import QtQuick.Shapes
import FlipPad 1.0

// Ícones de linha numa grade de 24x24 (tabela única em IconTable, C++). Interface de papel (dez/2026, as imagens de
// referência): o traço é LIMPO, como um recorte — sem o tremor de lápis nem a segunda passada de antes.
Item {
    id: root
    property string name: ""
    property color color: "#2E5283"
    property real size: 24

    width: size
    height: size
    implicitWidth: size   // para os layouts reservarem o espaço do ícone
    implicitHeight: size
    readonly property string stroke: Atelier.icon(root.name, -1)
    readonly property string fill: Atelier.iconFill(root.name)

    
    

    Shape {
        width: 24
        height: 24
        scale: root.size / 24
        transformOrigin: Item.TopLeft
        ShapePath {
            strokeColor: root.stroke !== "" ? root.color : "transparent"
            strokeWidth: 2.0
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: root.stroke !== "" ? root.stroke : "M0 0" }
        }
        ShapePath {
            strokeColor: "transparent"
            fillColor: root.fill !== "" ? root.color : "transparent"
            PathSvg { path: root.fill !== "" ? root.fill : "M0 0" }
        }
    }
}
