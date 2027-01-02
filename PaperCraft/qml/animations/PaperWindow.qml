import QtQuick
import PaperCraft 1.0

// JANELA DE CARTOLINA (PaperCraft, dez/2026). Transforma um painel do editor numa peça que se pega com a mão: uma ABA
// colada atrás do topo (puxe por ela para mover; dois toques recolhem), a ALÇA no canto de baixo (muda o tamanho), a
// sombra que cresce quando a peça é erguida, e a pilha: a janela tocada vem para a frente.
//
// ESTADOS bem definidos (PanelMotion, em C++): fechada, abrindo, aberta, movendo, fechando. Um número só, `progress`,
// anima a abertura; outro, `lift`, a sombra da peça segurada. Geometria, opacidade e deslize são contas em cima deles, e
// ninguém mais escreve nessas propriedades: abrir, fechar, recolher ou redimensionar no meio do movimento continua de onde
// está, sem salto e sem ficar preso.
//
// Abrir: sai do lugar de encaixe (`entrance`) com um deslize curto; fechar volta pelo mesmo caminho. Mover e
// redimensionar seguem o cursor ou o dedo na hora: sem atraso, sem giro, sem balanço.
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
    property Item area: null                   // a área de trabalho (com `frontWindow`): as janelas ficam dentro dela
    property string windowId: ""
    property string title: ""
    property string icon: ""
    property color tabColor: "#FFE9A8"         // a cor da aba é a identidade da janela (pincéis, cores, efeitos...)
    property bool open: false
    property rect home: Qt.rect(10, 40, 320, 420) // onde e de que tamanho abre da primeira vez (na área)
    property real minWidth: 220
    property real minHeight: 180
    property string entrance: "unfold"         // de onde sai: "unfold" (de cima), "left", "right" ou "bottom"
    property bool active: true                 // false: o alvo volta a ser um painel encaixado (sem janela)
    property bool resizable: true
    property bool minimizable: true
    property bool pinnable: false              // bibliotecas: fixada, continua aberta depois de escolher
    property string help: ""                   // o assunto do "?" na aba (TutorialBook.help)
    property real baseZ: 10
    property real offsetX: 0                   // deslocamento de fora (a montagem do ateliê), somado ao do encaixe
    property real offsetY: 0
    property point tuckPoint: Qt.point(0, areaH) // para onde a janela voa ao recolher (a bandeja de abas), na área
    readonly property real tabHeight: Math.round(32 * Access.targetScale)
    readonly property bool animated: !gestures.reduceMotion
    readonly property bool pinned: workspace.revision >= 0 && workspace.isPinned(windowId)
    readonly property bool minimized: workspace.revision >= 0 && workspace.isMinimized(windowId)
    readonly property int rank: workspace.revision >= 0 ? workspace.stackOf(windowId) : 0 // a pilha: maior = na frente
    readonly property bool visualOpen: active && open && !minimized
    readonly property bool showing: motion.shown
    readonly property alias state: motion.state     // PanelMotion.Closed, Opening, Open, Moving ou Closing
    readonly property alias progress: motion.progress

    // geometria do PAINEL na área (a aba fica no espaço `tabHeight` acima dele)
    property real wx: home.x
    property real wy: home.y
    property real ww: home.width
    property real wh: home.height
    property bool placed: false
    readonly property real lift: motion.lift   // 0..1: segurada (a sombra se afasta)
    property point way: Qt.point(0, -1)        // direção do lugar de encaixe (de onde sai e para onde volta)
    // a janela da frente (a última tocada) fica um pouco mais alta que as outras: um destaque de profundidade discreto
    readonly property bool front: area !== null && area.frontWindow === windowId && visualOpen
    property real frontLift: front ? 0.34 : 0
    Behavior on frontLift { enabled: win.animated; NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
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

    PanelMotion {
        id: motion
        open: win.visualOpen
        held: win.held
        animated: win.animated
    }
    onVisualOpenChanged: {
        // a direção só muda parada (aberta ou guardada): no meio do caminho, a peça volta por onde veio
        if (motion.progress === 0 || motion.progress === 1 || !win.animated) {
            if (win.minimized || win.fromTray) { // da bandeja de abas (ou para ela)
                const dx = win.tuckPoint.x - win.wx - win.ww / 2, dy = win.tuckPoint.y - win.wy - win.wh / 2
                const len = Math.max(1, Math.sqrt(dx * dx + dy * dy))
                win.way = Qt.point(dx / len, dy / len)
            } else {
                win.way = win.entrance === "left" ? Qt.point(-1, 0) : win.entrance === "right" ? Qt.point(1, 0)
                        : win.entrance === "bottom" ? Qt.point(0, 1) : Qt.point(0, -1)
            }
        }
        win.fromTray = win.minimized
        if (!win.visualOpen)
            return
        win.everShown = true
        if (!win.placed)
            win.placeToken++
        win.toFront()
    }
    // SEM ARRASTAR: o próximo canto da mesa (de cima à esquerda, em volta) e o tamanho, um degrau por vez
    property int corner: -1
    function nextCorner() {
        win.corner = (win.corner + 1) % 4
        const right = win.corner === 1 || win.corner === 2, low = win.corner >= 2
        const r = workspace.moved(Qt.rect(right ? win.areaW - win.ww : 0, low ? win.areaH - win.wh : win.tabHeight, win.ww, win.wh), 0, 0, win.areaW, win.areaH, win.tabHeight)
        win.keep(r)
    }
    function resizeBy(step) {
        const r = workspace.resized(Qt.rect(win.wx, win.wy, win.ww, win.wh), step * 70, step * 60, win.areaW, win.areaH, win.minWidth, win.minHeight, win.tabHeight)
        win.keep(r)
    }
    function keep(r) {
        win.wx = r.x
        win.wy = r.y
        win.ww = r.width
        win.wh = r.height
        workspace.store(win.windowId, r, win.areaW, win.areaH, win.tabHeight)
        win.toFront()
    }
    readonly property var toFront: () => { workspace.raise(win.windowId); if (win.area) win.area.frontWindow = win.windowId }
    property bool fromTray: false              // recolhida na aba: ao abrir, vem da direção dela
    onOpenChanged: {
        if (win.open)
            return
        win.fromTray = false
        if (workspace.isMinimized(win.windowId))
            workspace.setMinimized(win.windowId, false)
    }
    onTargetChanged: if (win.target) win.target.transform = [slide]
    onTitleChanged: workspace.retitle(win.windowId, win.title) // outro idioma: a fichinha recolhida também muda de nome

    Binding { target: win.target; property: "x"; value: (win.area ? win.area.x : 0) + win.wx; when: win.target !== null && win.active && win.placed }
    Binding { target: win.target; property: "y"; value: (win.area ? win.area.y : 0) + win.wy; when: win.target !== null && win.active && win.placed }
    Binding { target: win.target; property: "width"; value: win.ww; when: win.target !== null && win.active && win.placed }
    Binding { target: win.target; property: "height"; value: win.wh; when: win.target !== null && win.active && win.placed }
    Binding { target: win.target; property: "visible"; value: motion.shown; when: win.target !== null && win.active }
    Binding { target: win.target; property: "opacity"; value: Math.min(1, motion.progress * 2.4); when: win.target !== null && win.active }
    Binding { target: win.target; property: "z"; value: win.baseZ + win.rank / 1000; when: win.target !== null && win.active }

    Translate { // o deslize curto do encaixe (o lugar de verdade, x e y, não muda durante o movimento)
        id: slide
        readonly property real left: win.active ? 1 - motion.progress : 0
        // 22 px; encostada na beira, só o que cabe (a área tem 10 px de folga): a janela nunca passa da tela
        readonly property real reachX: Math.min(22, 8 + Math.max(0, win.way.x > 0 ? win.areaW - win.wx - win.ww : win.wx))
        readonly property real reachY: win.way.y > 0 ? Math.min(22, 8 + Math.max(0, win.areaH - win.wy - win.wh)) : 22
        x: win.way.x * reachX * left + win.offsetX
        y: win.way.y * reachY * left + win.offsetY
    }

    // ---------------------------------------------------------------- a peça: sombra, aba, canto dobrado
    // Feitas só quando a janela abre pela primeira vez (Loader): a interface monta mais rápido na abertura do app.
    property bool everShown: false
    readonly property bool held: (tabLoader.item !== null && tabLoader.item.held) || (cornerLoader.item !== null && cornerLoader.item.held)
    Loader { // a sombra da janela segurada (ou ainda chegando): se afasta da peça e some quando ela assenta
        parent: win.target
        z: -3
        active: win.active && win.everShown && win.target !== null
        sourceComponent: Component {
            LiftShadow {
                width: win.target ? win.target.width : 0
                height: win.target ? win.target.height : 0
                // uma conta só: segurada, na frente das outras, ou descendo os últimos milímetros ao abrir. Ao fechar ela
                // encolhe junto com a peça. Sempre com a peça ainda opaca, para a sombra não aparecer através dela.
                lift: Math.max(motion.lift, win.frontLift, motion.closing ? 0 : 0.6 * (1 - motion.progress))
                      * Math.max(0, Math.min(1, (motion.progress * 2.4 - 0.7) / 0.3))
            }
        }
    }
    // A janela é SÓLIDA: nem o toque num espaço vazio, nem o num botão, passa para o desenho ou a timeline embaixo dela.
    // Fechando, é o contrário: o toque já vale para o que está embaixo.
    SolidPiece { item: win.target; extra: tabLoader.item; active: win.active && motion.shown; leaving: win.active && motion.closing }
    Loader {
        parent: win.target
        z: -0.5 // na frente da cartolina e atrás de todos os botões do painel
        active: win.active && win.everShown && win.target !== null
        sourceComponent: Component { Backing { width: win.target ? win.target.width : 0; height: win.target ? win.target.height : 0 } }
    }
    Loader { // a aba fica ATRÁS do painel (sai de trás do topo)
        id: tabLoader
        parent: win.target
        z: -2
        active: win.active && win.everShown && win.target !== null
        sourceComponent: Component {
            Item { // a aba: pegue por ela
                id: tab
                readonly property bool held: mover.active
                objectName: win.windowId + "Tab"
                readonly property string spokenName: qsTr("Mover a janela %1").arg(win.title)
                Accessible.role: Accessible.Grip
                Accessible.name: spokenName
                Accessible.description: qsTr("Aperte para levar a janela ao próximo canto da tela")
                Accessible.focusable: true
                Accessible.onPressAction: win.nextCorner()
                visible: win.active && win.target !== null
                x: Math.min(16, win.areaW - win.wx - width - 4) // janela estreita encostada à direita: a aba recua (não sai da mesa)
                y: -win.tabHeight + 3
                z: -2
                // largura: o que não é o título (alça, ícone, botões) + o título, que encurta com reticências se faltar lugar
                readonly property real chromeW: 10 + 14 + 5 + (win.icon !== "" ? 22 : 0) + (win.pinnable ? tab.key : 0) + (win.minimizable ? tab.key : 0) + (win.help !== "" && Access.helpButtons ? tab.key : 0) + (Access.stepButtons ? 3 * tab.key : 0) + 12
                readonly property real key: Math.round(26 * Access.targetScale) + tabRow.spacing
                width: chromeW + tabTitle.width
                height: win.tabHeight + 5
                CraftSurface { // sai de trás do painel (a janela cobre a base da aba)
                    width: parent.width
                    height: parent.height + 8
                    material: "cartolina"
                    color: win.tabColor
                    accent: win.lift > 0.02 ? "#4A86C5" : "transparent" // segurada: um fio azul marca a peça
                    accentWidth: win.lift > 0.02 ? 1.6 : 0
                    thickness: 4
                    elevation: 2
                    radius: 10
                }
                Row {
                    id: tabRow
                    x: 10
                    y: 3
                    height: win.tabHeight - 5
                    spacing: Math.round(5 * Access.gap)
                    FlipIcon { anchors.verticalCenter: parent.verticalCenter; name: "grip"; size: 14; color: "#6B6157" }
                    FlipIcon { visible: win.icon !== ""; anchors.verticalCenter: parent.verticalCenter; name: win.icon; size: 17; color: "#2A2F45" }
                    Text {
                        id: tabTitle
                        anchors.verticalCenter: parent.verticalCenter
                        // a aba pode passar da largura da janela (janelas estreitas), até onde a mesa deixa
                        width: Math.min(implicitWidth, Math.max(30, Math.max(win.ww - 30, Math.min(200, win.areaW - win.wx - 20)) - tab.chromeW))
                        text: win.title
                        Accessible.ignored: true
                        elide: Text.ElideRight
                        font.pixelSize: Math.round(13 * Access.textScale)
                        font.bold: true
                        color: "#2A2F45"
                    }
                    HelpButton { topic: win.help; visible: win.help !== "" && Access.helpButtons; anchors.verticalCenter: parent.verticalCenter; implicitWidth: Math.round(26 * Access.targetScale); implicitHeight: implicitWidth }
                    FlipButton { // "Botões no lugar de arrastar"
                        objectName: win.windowId + "Corner"
                        visible: Access.stepButtons
                        anchors.verticalCenter: parent.verticalCenter
                        implicitWidth: Math.round(26 * Access.targetScale); implicitHeight: Math.round(26 * Access.targetScale); iconSize: 14
                        icon: "move"
                        label: qsTr("Mudar de canto")
                        onClicked: win.nextCorner()
                    }
                    FlipButton {
                        objectName: win.windowId + "Smaller"
                        visible: Access.stepButtons
                        enabled: win.resizable && (win.ww > win.minWidth + 1 || win.wh > win.minHeight + 1)
                        anchors.verticalCenter: parent.verticalCenter
                        implicitWidth: Math.round(26 * Access.targetScale); implicitHeight: Math.round(26 * Access.targetScale); iconSize: 14
                        icon: "minus"
                        label: qsTr("Janela menor")
                        onClicked: win.resizeBy(-1)
                    }
                    FlipButton {
                        objectName: win.windowId + "Bigger"
                        visible: Access.stepButtons
                        enabled: win.resizable
                        anchors.verticalCenter: parent.verticalCenter
                        implicitWidth: Math.round(26 * Access.targetScale); implicitHeight: Math.round(26 * Access.targetScale); iconSize: 14
                        icon: "plus"
                        label: qsTr("Janela maior")
                        onClicked: win.resizeBy(1)
                    }
                    FlipButton {
                        objectName: win.windowId + "Pin"
                        visible: win.pinnable
                        anchors.verticalCenter: parent.verticalCenter
                        implicitWidth: Math.round(26 * Access.targetScale); implicitHeight: Math.round(26 * Access.targetScale); iconSize: 14
                        icon: "pin"
                        active: win.pinned
                        label: win.pinned ? qsTr("Desafixar (fecha ao escolher)") : qsTr("Fixar aberta")
                        onClicked: workspace.setPinned(win.windowId, !win.pinned)
                    }
                    FlipButton {
                        objectName: win.windowId + "Minimize"
                        visible: win.minimizable
                        anchors.verticalCenter: parent.verticalCenter
                        implicitWidth: Math.round(26 * Access.targetScale); implicitHeight: Math.round(26 * Access.targetScale); iconSize: 14
                        icon: "fold"
                        label: qsTr("Recolher em aba")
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
                            win.toFront()
                        } else {
                            workspace.store(win.windowId, Qt.rect(win.wx, win.wy, win.ww, win.wh), win.areaW, win.areaH, win.tabHeight)
                        }
                    }
                    onTranslationChanged: {
                        if (!active)
                            return
                        const r = workspace.moved(start, translation.x / Access.scale, translation.y / Access.scale, win.areaW, win.areaH, win.tabHeight)
                        win.wx = r.x
                        win.wy = r.y
                    }
                }
                TapHandler { // dois toques na aba: recolhe
                    onDoubleTapped: if (win.minimizable) workspace.setMinimized(win.windowId, true, win.title, win.icon, win.tabColor)
                }
            }
        }
    }
    Loader { // a alça do canto e o "toque traz para a frente" ficam por cima do painel
        id: cornerLoader
        parent: win.target
        anchors.fill: parent
        z: 50
        active: win.active && win.everShown && win.target !== null
        sourceComponent: Component {
            Item {
                readonly property bool held: sizer.active
                Item { // o canto dobrado: puxe para mudar o tamanho
                    id: corner
                    objectName: win.windowId + "Resize"
                    visible: win.active && win.resizable && win.target !== null
                    readonly property string spokenName: qsTr("Mudar o tamanho de %1").arg(win.title)
                    Accessible.role: Accessible.Grip
                    Accessible.name: spokenName
                    Accessible.description: qsTr("Aperte para aumentar um pouco")
                    Accessible.focusable: true
                    Accessible.onPressAction: win.resizeBy(1)
                    width: 34
                    height: 34
                    x: (win.target ? win.target.width : 0) - width + 1
                    y: (win.target ? win.target.height : 0) - height - 8
                    z: 60
                    CraftSurface { // uma cantoneira de cartolina com três sulcos
                        x: 9
                        y: 9
                        width: 20
                        height: 20
                        material: "cartolina"
                        color: sizer.active || cornerHover.hovered ? "#F2D27A" : "#EADCC0"
                        thickness: 2.5
                        press: sizer.active ? 1 : 0
                        radius: 6
                    }
                    FlipIcon { x: 11; y: 11; size: 15; name: "grip"; color: "#8A7252"; rotation: 45; depth: 0 }
                    HoverHandler { id: cornerHover; cursorShape: Qt.SizeFDiagCursor }
                    DragHandler {
                        id: sizer
                        target: null
                        property rect start
                        onActiveChanged: {
                            if (active) {
                                start = Qt.rect(win.wx, win.wy, win.ww, win.wh)
                                win.toFront()
                            } else {
                                workspace.store(win.windowId, Qt.rect(win.wx, win.wy, win.ww, win.wh), win.areaW, win.areaH, win.tabHeight)
                            }
                        }
                        onTranslationChanged: {
                            if (!active)
                                return
                            const r = workspace.resized(start, translation.x / Access.scale, translation.y / Access.scale, win.areaW, win.areaH, win.minWidth, win.minHeight, win.tabHeight)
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
                        onActiveChanged: if (active) win.toFront()
                    }
                }
            }
        }
    }
}
