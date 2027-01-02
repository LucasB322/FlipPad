import QtQuick
import FlipPad 1.0

// O ícone como RECORTE de papel colado (o mesmo desenho de sempre, da tabela única): tem espessura, luz em cima e sombra
// de contato. A interface é a do ícone atual (nome, cor e tamanho).
Item {
    id: root
    property string name: ""
    property color color: "#2E5283"
    property real size: 24
    property real depth: root.size >= 19 ? 1.3 : (root.size >= 13 ? 0.9 : 0.5) // espessura do recorte
    width: size
    height: size
    implicitWidth: size // para os layouts reservarem o espaço do ícone
    implicitHeight: size
    CraftIcon {
        anchors.centerIn: parent
        width: root.size + 6
        height: root.size + 6
        size: root.size
        name: root.name
        color: root.color
        depth: root.depth
        visible: root.name !== ""
    }
}
