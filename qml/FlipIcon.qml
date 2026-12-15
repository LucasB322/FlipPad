import QtQuick
import QtQuick.Shapes
import FlipPad 1.0

// Ícones desenhados "à mão" (ateliê, V.3 redesign): os caminhos SVG numa grade de 24x24 passam pelo Atelier.sketch,
// que dá a cada um um leve tremor de lápis (sempre o mesmo para o mesmo ícone), mais uma segunda passada fraca do lápis.
Item {
    id: root
    property string name: ""
    property color color: "#2B3040"
    property real size: 24

    width: size
    height: size
    implicitWidth: size   // para os layouts reservarem o espaço do ícone
    implicitHeight: size
    // os caminhos vêm de uma tabela única (IconTable, C++), já com o tremor de lápis e em cache
    readonly property string stroke: Atelier.icon(root.name, 0)
    readonly property string strokeBack: root.size >= 18 ? Atelier.icon(root.name, 1) : ""
    readonly property string fill: Atelier.iconFill(root.name)

    
    

    Shape {
        width: 24
        height: 24
        scale: root.size / 24
        transformOrigin: Item.TopLeft
        ShapePath { // segunda passada do lápis: mais fina, clara e um pouco fora do traço principal
            strokeColor: root.strokeBack !== "" ? Qt.rgba(root.color.r, root.color.g, root.color.b, 0.28) : "transparent"
            strokeWidth: 1.1
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: root.strokeBack !== "" ? root.strokeBack : "M0 0" }
        }
        ShapePath {
            strokeColor: root.stroke !== "" ? root.color : "transparent"
            strokeWidth: 2.2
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
