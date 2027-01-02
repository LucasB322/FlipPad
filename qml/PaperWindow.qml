import QtQuick
import QtQuick.Shapes
import FlipPad 1.0

// JANELA DE PAPEL (ateliê papercraft 3D, dez/2026). Transforma um painel do editor numa peça de papel que se pega com a
// mão: uma ABA de papel colada em cima (puxe por ela para mover; dois toques recolhem), o CANTO DOBRADO embaixo à direita
// (puxe para redimensionar), uma sombra macia que cresce quando a peça é erguida, e a pilha: a janela tocada vem para a
// frente. "Recolher" dobra a janela numa aba pequena (a bandeja, PaperTray); tocar na aba a desdobra de volta.
//
// Abrir: a folha DESDOBRA do alto (entrance "unfold") ou sai como uma GAVETA de papel ("left", "right", "bottom");
// fechar dobra de volta, rápido. Tudo é transformação e opacidade na GPU (nada é repintado enquanto se move).
//
//   SettingsPanel { id: settings }
//   PaperWindow { target: settings; area: windowArea; windowId: "ajustes"; title: "Ajustes"; icon: "settings"
//                 open: root.settingsOpen; home: Qt.rect(...) }
//
// O PaperWindow decide geometria, visibilidade e empilhamento do alvo (o painel não pode ter âncoras). A organização
// (lugar, tamanho, abas, fixadas) fica no WorkspaceLayout (`workspace`), que guarda e devolve tudo dentro da área.
// "Reduzir animações": abre, fecha e recolhe na hora.
Item {
    id: win
    property Item target: null
    property Item area: null                   // a área de trabalho: as janelas ficam dentro dela
    property string windowId: ""
    property string title: ""
    property string icon: ""
    property color tabColor: "#FFE9A8"         // a cor da aba é a identidade da janela (pincéis, cores, efeitos...)
    property bool open: false
    property rect home: Qt.rect(10, 40, 320, 420) // onde e de que tamanho abre da primeira vez (na área)
    property real minWidth: 220
    property real minHeight: 180
    property string entrance: "unfold"         // "unfold", "left", "right" ou "bottom"
    property bool active: true                 // false: o alvo volta a ser um painel encaixado (sem janela)
    property bool resizable: true
    property bool minimizable: true
    property bool pinnable: false              // bibliotecas: fixada, continua aberta depois de escolher
    property real baseZ: 10
    property point tuckPoint: Qt.point(0, areaH) // para onde a janela voa ao recolher (a bandeja de abas), na área
    readonly property real tabHeight: 32
    readonly property bool animated: !gestures.reduceMotion
    readonly property bool pinned: workspace.revision >= 0 && workspace.isPinned(windowId)
    readonly property bool minimized: workspace.revision >= 0 && workspace.isMinimized(windowId)
    readonly property int rank: workspace.revision >= 0 ? workspace.stackOf(windowId) : 0 // a pilha: maior = na frente
    readonly property bool visualOpen: active && open && !minimized
    readonly property bool showing: visualOpen || fold.running || tuck.running

    // geometria do PAINEL na área (a aba fica no espaço `tabHeight` acima dele)
    property real wx: home.x
    property real wy: home.y
    property real ww: home.width
    property real wh: home.height
    property bool placed: false
    property real drop: 0                      // a peça chegando ainda no ar (a sombra assenta junto)
    property bool fromTray: false              // recolhida na aba: ao abrir, volta voando de lá (e não desdobra)
    readonly property real lift: Math.max(held ? 1 : 0, drop)
    property real tilt: held ? -1.2 : 0        // segurada pela aba, a folha pende um pouco
    Behavior on tilt { enabled: win.animated; NumberAnimation { duration: 220; easing.type: Easing.OutBack; easing.overshoot: 2.6 } }
    readonly property real areaW: area ? area.width : 0
    readonly property real areaH: area ? area.height : 0
    visible: false

    // ---------------------------------------------------------------- lugar na mesa
    property int placeToken: 0
    onPlaceTokenChanged: {
        if (!win.area || win.areaW <= 0 || win.areaH <= 0)
            return
        const r = workspace.place(win.windowId, win.home, win.areaW, win.areaH, win.minWidth, win.minHeight, win.tabHeight)
        win.wx = r.x
        win.wy = r.y
        win.ww = r.width
        win.wh = r.height
        win.placed = true
    }
    onAreaWChanged: if (win.active) win.placeToken++
    onAreaHChanged: if (win.active) win.placeToken++
    onActiveChanged: if (win.active) win.placeToken++
    onHomeChanged: if (win.active && !win.held) win.placeToken++ // ainda no lugar de fábrica: acompanha a tela
    readonly property int resetSerial: workspace.resetSerial
    onResetSerialChanged: win.placeToken++

    onVisualOpenChanged: {
        if (win.visualOpen)
            win.everShown = true
        if (!win.target)
            return
        if (win.visualOpen) {
            if (!win.placed)
                win.placeToken++
            workspace.raise(win.windowId)
            fold.stop()
            tuck.stop()
            if (win.animated && win.fromTray) {
                untuck.restart()
            } else if (win.animated) {
                unfold.restart()
            } else {
                hinge.angle = 0; swing.angle = 0; slide.x = 0; slide.y = 0; shrink.xScale = 1; shrink.yScale = 1; win.target.opacity = 1
            }
        } else if (win.animated && win.active) {
            unfold.stop()
            untuck.stop()
            if (win.minimized)
                tuck.restart()
            else
                fold.restart()
        }
        win.fromTray = !win.visualOpen && win.minimized
    }
    onOpenChanged: if (!win.open && workspace.isMinimized(win.windowId)) workspace.setMinimized(win.windowId, false)
    onTargetChanged: if (win.target) win.target.transform = [shrink, hinge, swing, slide]

    Binding { target: win.target; property: "x"; value: (win.area ? win.area.x : 0) + win.wx; when: win.target !== null && win.active && win.placed }
    Binding { target: win.target; property: "y"; value: (win.area ? win.area.y : 0) + win.wy; when: win.target !== null && win.active && win.placed }
    Binding { target: win.target; property: "width"; value: win.ww; when: win.target !== null && win.active && win.placed }
    Binding { target: win.target; property: "height"; value: win.wh; when: win.target !== null && win.active && win.placed }
    Binding { target: win.target; property: "visible"; value: win.showing; when: win.target !== null && win.active }
    Binding { target: win.target; property: "enabled"; value: false; when: win.target !== null && (fold.running || tuck.running) }
    Binding { target: win.target; property: "rotation"; value: win.tilt; when: win.target !== null && win.active }
    Binding { target: win.target; property: "z"; value: win.baseZ + win.rank / 1000; when: win.target !== null && win.active }
    Binding { target: win.target; property: "transformOrigin"; value: Item.Top; when: win.target !== null && win.active }

    // Em perspectiva (o Qt projeta o giro em 3D): a folha gira na DOBRA de cima e a gaveta na dobra do lado, sempre para
    // DENTRO da tela (a parte solta se afasta e fica menor): nada sai da janela durante o movimento.
    readonly property bool sideways: entrance === "left" || entrance === "right"
    readonly property real swingIn: entrance === "right" ? -74 : 74 // o ângulo da gaveta fechada (para dentro)
    Scale { id: shrink; origin.x: 0; origin.y: 0 }
    Rotation { id: hinge; origin.x: win.ww / 2; origin.y: 0; axis { x: 1; y: 0; z: 0 } } // dobra na borda de cima
    Rotation { id: swing; origin.x: win.entrance === "right" ? win.ww : 0; origin.y: win.wh / 2; axis { x: 0; y: 1; z: 0 } } // dobra do lado
    Translate { id: slide }

    // ---------------------------------------------------------------- movimentos de papel
    ParallelAnimation { // abrir: a folha desdobra do alto, ou a gaveta gira para fora da parede; a sombra assenta por último
        id: unfold
        NumberAnimation { target: hinge; property: "angle"; from: win.sideways ? 0 : -80; to: 0; duration: 340; easing.type: Easing.OutCubic }
        NumberAnimation { target: swing; property: "angle"; from: win.sideways ? win.swingIn : 0; to: 0; duration: 340; easing.type: Easing.OutCubic }
        NumberAnimation { target: slide; property: "x"; to: 0; duration: 200 }
        NumberAnimation { target: slide; property: "y"; to: 0; duration: 200 }
        SequentialAnimation { // o quique de papel no fim (bem pequeno: não sai da mesa)
            NumberAnimation { target: shrink; property: "xScale"; from: 0.96; to: 1.012; duration: 260; easing.type: Easing.OutCubic }
            NumberAnimation { target: shrink; property: "xScale"; to: 1; duration: 90; easing.type: Easing.InOutQuad }
        }
        SequentialAnimation {
            NumberAnimation { target: shrink; property: "yScale"; from: 0.96; to: 1.012; duration: 260; easing.type: Easing.OutCubic }
            NumberAnimation { target: shrink; property: "yScale"; to: 1; duration: 90; easing.type: Easing.InOutQuad }
        }
        NumberAnimation { target: win.target; property: "opacity"; from: 0; to: 1; duration: 120 }
        NumberAnimation { target: win; property: "drop"; from: 1; to: 0; duration: 360; easing.type: Easing.OutCubic }
    }
    ParallelAnimation { // fechar: a folha dobra para cima (ou a gaveta gira de volta para a parede) e some, rápido
        id: fold
        NumberAnimation { target: hinge; property: "angle"; to: win.sideways ? 0 : -76; duration: 190; easing.type: Easing.InCubic }
        NumberAnimation { target: swing; property: "angle"; to: win.sideways ? win.swingIn : 0; duration: 190; easing.type: Easing.InCubic }
        NumberAnimation { target: slide; property: "x"; to: 0; duration: 120 }
        NumberAnimation { target: slide; property: "y"; to: 0; duration: 120 }
        NumberAnimation { target: shrink; property: "xScale"; to: 0.97; duration: 190 }
        NumberAnimation { target: shrink; property: "yScale"; to: 0.97; duration: 190 }
        NumberAnimation { target: win.target; property: "opacity"; to: 0; duration: 190; easing.type: Easing.InQuad }
        NumberAnimation { target: win; property: "drop"; to: 0; duration: 60 } // fechada no meio do pouso: nada fica "no ar"
        onFinished: { hinge.angle = 0; swing.angle = 0; slide.x = 0; slide.y = 0; shrink.xScale = 1; shrink.yScale = 1; if (win.target) win.target.opacity = 1 }
    }
    ParallelAnimation { // desdobrar da aba: o caminho de volta do recolher, com o quique do papel no fim
        id: untuck
        NumberAnimation { target: shrink; property: "xScale"; from: 0.12; to: 1; duration: 300; easing.type: Easing.OutBack; easing.overshoot: 1.2 }
        NumberAnimation { target: shrink; property: "yScale"; from: 0.12; to: 1; duration: 300; easing.type: Easing.OutBack; easing.overshoot: 1.2 }
        NumberAnimation { target: slide; property: "x"; from: win.tuckPoint.x - win.wx; to: 0; duration: 300; easing.type: Easing.OutCubic }
        NumberAnimation { target: slide; property: "y"; from: win.tuckPoint.y - win.wy; to: 0; duration: 300; easing.type: Easing.OutCubic }
        NumberAnimation { target: hinge; property: "angle"; from: -40; to: 0; duration: 300; easing.type: Easing.OutCubic }
        NumberAnimation { target: win.target; property: "opacity"; from: 0; to: 1; duration: 160 }
        NumberAnimation { target: win; property: "drop"; from: 1; to: 0; duration: 360; easing.type: Easing.OutCubic }
    }
    ParallelAnimation { // recolher: a folha se dobra pequena e voa até a aba (a bandeja)
        id: tuck
        NumberAnimation { target: shrink; property: "xScale"; to: 0.12; duration: 280; easing.type: Easing.InCubic }
        NumberAnimation { target: shrink; property: "yScale"; to: 0.12; duration: 280; easing.type: Easing.InCubic }
        NumberAnimation { target: slide; property: "x"; to: win.tuckPoint.x - win.wx; duration: 280; easing.type: Easing.InCubic }
        NumberAnimation { target: slide; property: "y"; to: win.tuckPoint.y - win.wy; duration: 280; easing.type: Easing.InCubic }
        NumberAnimation { target: hinge; property: "angle"; to: -40; duration: 280 }
        NumberAnimation { target: win.target; property: "opacity"; to: 0; duration: 280; easing.type: Easing.InQuad }
        NumberAnimation { target: win; property: "drop"; to: 0; duration: 60 }
        onFinished: { hinge.angle = 0; swing.angle = 0; slide.x = 0; slide.y = 0; shrink.xScale = 1; shrink.yScale = 1; if (win.target) win.target.opacity = 1 }
    }

    // ---------------------------------------------------------------- a peça: sombra, aba, canto dobrado
    // Feitas só quando a janela abre pela primeira vez (Loader): a interface monta mais rápido na abertura do app.
    property bool everShown: false
    readonly property bool held: chromeLoader.item !== null && chromeLoader.item.held
    Loader { // a sombra macia da folha erguida (segurada pela aba, ou ainda pousando): se afasta e some ao assentar
        readonly property real spread: 20
        parent: win.target
        z: -3
        x: -spread + 4 + 10 * win.lift
        y: -spread + 6 + 16 * win.lift
        width: (win.target ? win.target.width : 0) + 2 * spread
        height: (win.target ? win.target.height : 0) + 2 * spread
        opacity: 0.8 * win.lift
        // fechando (dobrar ou recolher), a sombra da folha erguida some na hora: a folha já está indo embora
        visible: win.active && opacity > 0.01 && !fold.running && !tuck.running
        Behavior on opacity { enabled: win.animated && !win.held; NumberAnimation { duration: 160 } }
        active: win.active && win.everShown && win.target !== null
        sourceComponent: Component { PaperShadow { spread: 20; radius: 18; color: "#6A3A12" } } // pintada uma vez por tamanho
    }
    Loader { // a aba, o canto dobrado e o "toque traz para a frente" ficam por cima do painel
        id: chromeLoader
        parent: win.target
        anchors.fill: parent
        z: 50
        active: win.active && win.everShown && win.target !== null
        sourceComponent: Component {
            Item {
                readonly property bool held: mover.active || sizer.active
                Item { // a aba de papel colada em cima da janela: pegue por ela
                    id: tab
                    objectName: win.windowId + "Tab"
                    readonly property string spokenName: "Mover a janela " + win.title
                    Accessible.role: Accessible.Grip
                    Accessible.name: spokenName
                    visible: win.active && win.target !== null
                    x: Math.min(16, win.areaW - win.wx - width - 4) // janela estreita encostada à direita: a aba recua (não sai da mesa)
                    y: -win.tabHeight + 3
                    z: 50
                    // largura: o que não é o título (alça, ícone, botões) + o título, que encurta com reticências se faltar lugar
                    readonly property real chromeW: 10 + 14 + 5 + (win.icon !== "" ? 22 : 0) + (win.pinnable ? 31 : 0) + (win.minimizable ? 31 : 0) + 12
                    width: chromeW + tabTitle.width
                    height: win.tabHeight + 5
                    PaperCard {
                        anchors.fill: parent
                        radius: 9
                        color: win.tabColor
                        edgeColor: "#231F20"
                        edgeWidth: 1.6
                        wobble: 0.6
                        shadow: 0
                        highlight: true
                        seedKey: "aba" + win.windowId
                    }
                    Row {
                        id: tabRow
                        x: 10
                        y: 3
                        height: win.tabHeight - 5
                        spacing: 5
                        FlipIcon { anchors.verticalCenter: parent.verticalCenter; name: "grip"; size: 14; color: "#6B6157" }
                        FlipIcon { visible: win.icon !== ""; anchors.verticalCenter: parent.verticalCenter; name: win.icon; size: 17; color: "#2A2F45" }
                        Text {
                            id: tabTitle
                            anchors.verticalCenter: parent.verticalCenter
                            // a aba pode passar da largura da janela (janelas estreitas), até onde a mesa deixa
                            width: Math.min(implicitWidth, Math.max(30, Math.max(win.ww - 30, Math.min(200, win.areaW - win.wx - 20)) - tab.chromeW))
                            text: win.title
                            elide: Text.ElideRight
                            font.pixelSize: 13
                            font.bold: true
                            color: "#2A2F45"
                        }
                        FlipButton {
                            objectName: win.windowId + "Pin"
                            visible: win.pinnable
                            anchors.verticalCenter: parent.verticalCenter
                            implicitWidth: 26; implicitHeight: 26; iconSize: 14
                            icon: "pin"
                            active: win.pinned
                            label: win.pinned ? "Desafixar (fecha ao escolher)" : "Fixar aberta"
                            onClicked: workspace.setPinned(win.windowId, !win.pinned)
                        }
                        FlipButton {
                            objectName: win.windowId + "Minimize"
                            visible: win.minimizable
                            anchors.verticalCenter: parent.verticalCenter
                            implicitWidth: 26; implicitHeight: 26; iconSize: 14
                            icon: "fold"
                            label: "Recolher em aba"
                            onClicked: workspace.setMinimized(win.windowId, true, win.title, win.icon, win.tabColor)
                        }
                    }
                    HoverHandler { cursorShape: mover.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor }
                    DragHandler { // mover pela aba (mouse, caneta ou dedo)
                        id: mover
                        target: null
                        property rect start
                        onActiveChanged: {
                            if (active) {
                                start = Qt.rect(win.wx, win.wy, win.ww, win.wh)
                                workspace.raise(win.windowId)
                            } else {
                                workspace.store(win.windowId, Qt.rect(win.wx, win.wy, win.ww, win.wh), win.areaW, win.areaH, win.tabHeight)
                            }
                        }
                        onTranslationChanged: {
                            if (!active)
                                return
                            const r = workspace.moved(start, translation.x, translation.y, win.areaW, win.areaH, win.tabHeight)
                            win.wx = r.x
                            win.wy = r.y
                        }
                    }
                    TapHandler { // dois toques na aba: recolhe
                        onDoubleTapped: if (win.minimizable) workspace.setMinimized(win.windowId, true, win.title, win.icon, win.tabColor)
                    }
                }
                Item { // o canto dobrado: puxe para mudar o tamanho
                    id: corner
                    objectName: win.windowId + "Resize"
                    visible: win.active && win.resizable && win.target !== null
                    readonly property string spokenName: "Mudar o tamanho de " + win.title
                    Accessible.role: Accessible.Grip
                    Accessible.name: spokenName
                    width: 34
                    height: 34
                    x: (win.target ? win.target.width : 0) - width + 1
                    y: (win.target ? win.target.height : 0) - height - 8
                    z: 60
                    Shape {
                        anchors.fill: parent
                        ShapePath { // o verso do papel dobrado (orelha)
                            strokeColor: "#B09068"
                            strokeWidth: 1.6
                            fillColor: sizer.active || cornerHover.hovered ? "#F2D27A" : "#EDE2C6"
                            joinStyle: ShapePath.RoundJoin
                            startX: corner.width - 3; startY: 8
                            PathLine { x: corner.width - 3; y: corner.height - 3 }
                            PathLine { x: 8; y: corner.height - 3 }
                            PathLine { x: corner.width - 3; y: 8 }
                        }
                        ShapePath { // a dobra
                            strokeColor: "#8A7E70"
                            strokeWidth: 1.2
                            fillColor: "transparent"
                            startX: corner.width - 9; startY: corner.height - 8
                            PathLine { x: corner.width - 9; y: corner.height - 16 }
                        }
                    }
                    HoverHandler { id: cornerHover; cursorShape: Qt.SizeFDiagCursor }
                    DragHandler {
                        id: sizer
                        target: null
                        property rect start
                        onActiveChanged: {
                            if (active) {
                                start = Qt.rect(win.wx, win.wy, win.ww, win.wh)
                                workspace.raise(win.windowId)
                            } else {
                                workspace.store(win.windowId, Qt.rect(win.wx, win.wy, win.ww, win.wh), win.areaW, win.areaH, win.tabHeight)
                            }
                        }
                        onTranslationChanged: {
                            if (!active)
                                return
                            const r = workspace.resized(start, translation.x, translation.y, win.areaW, win.areaH, win.minWidth, win.minHeight, win.tabHeight)
                            win.ww = r.width
                            win.wh = r.height
                        }
                    }
                }
                Item { // tocar em qualquer lugar da janela a traz para a frente (só escuta: o toque continua para o painel)
                    visible: win.active && win.target !== null
                    anchors.fill: parent
                    z: 1000
                    PointHandler {
                        onActiveChanged: if (active) workspace.raise(win.windowId)
                    }
                }
            }
        }
    }
}
