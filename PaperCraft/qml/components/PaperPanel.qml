import QtQuick
import PaperCraft 1.0

// O corpo dos painéis e janelas: uma placa de cartolina grossa, um pouco acima da mesa (sombra curta e macia). Fica atrás
// do conteúdo (z: -1) e ocupa o painel inteiro, com as paredes.
Slab {
    id: root
    property string seedKey: ""
    readonly property Theme theme: Theme {}
    anchors.fill: parent
    z: -1
    material: "cartolina"
    color: root.theme.panel
    sideColor: root.theme.cardWall
    radius: 15
    thickness: 7
    elevation: 9
}
