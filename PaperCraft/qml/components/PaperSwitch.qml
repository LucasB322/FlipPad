import QtQuick
import PaperCraft 1.0

// Uma chave de liga e desliga: um rasgo comprido na cartolina e um botão que corre dentro dele. Ligada, o rasgo fica azul e
// ganha um risquinho; desligada, um círculo: não é só a cor que diz. Só desenha; quem trata o toque é a linha (OptionRow).
Item {
    id: root
    property bool on: false
    property bool held: false
    readonly property Theme theme: Theme {}
    implicitWidth: 58
    implicitHeight: 32
    Rectangle { // o fundo do rasgo, arredondado como ele (o fundo das bandejas é reto e sobraria nas pontas)
        anchors.fill: parent
        anchors.margins: 1.5
        radius: height / 2
        color: root.on ? root.theme.action : root.theme.tanDark
    }
    CraftSurface {
        anchors.fill: parent
        material: "cartolina"
        color: root.theme.tan
        floorColor: "transparent"
        thickness: 0
        shadow: 0
        radius: height / 2
        recess: 3
        rim: 3
    }
    Item { // o risquinho (ligada) ou o círculo (desligada), no lado vazio
        x: root.on ? 9 : root.width - 25
        width: 16
        height: parent.height
        FlipIcon { anchors.centerIn: parent; visible: root.on; name: "check"; size: 14; depth: 0; color: "#FFFDF6" }
        Rectangle { anchors.centerIn: parent; visible: !root.on; width: 11; height: 11; radius: 5.5; color: "transparent"; border.width: 2; border.color: root.theme.ink; opacity: 0.55 }
    }
    Slab {
        width: 30
        height: 30
        anchors.verticalCenter: parent.verticalCenter
        x: root.on ? root.width - width + 1 : -1
        Behavior on x { enabled: !gestures.reduceMotion; NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
        color: root.theme.paper
        sideColor: root.theme.cardWall
        accent: root.on ? root.theme.actionWall : root.theme.pencil
        accentWidth: 1.6
        thickness: 4
        radius: 11
        press: root.held ? 0.8 : 0
    }
}
