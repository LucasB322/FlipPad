import QtQuick

// MOVIMENTO DE PAPEL (dez/2026, a linguagem dos vídeos de referência): janelas, painéis, menus, diálogos e bilhetes
// entram como papel recortado posto na mesa do ateliê — desdobram com um quique curto e uma leve inclinação de quem
// colou à mão — e, ao fechar, dobram e saem rápido. Um ajudante só para a interface inteira: tudo abre do mesmo jeito.
//
// Uso:   SettingsPanel { id: settings; ... }
//        PaperMotion { target: settings; open: root.settingsOpen; from: "top" }
//
// O PaperMotion decide a visibilidade do alvo (aberto, ou dobrando) e, enquanto dobra, o desliga: os toques já passam
// para o que está embaixo. Só mexe em escala, giro e opacidade (nada de redesenhar: barato até no celular).
// "Reduzir animações" (Ajustes): abre e fecha na hora.
Item {
    id: motion
    property Item target: null
    property bool open: false
    // de onde o papel vem: "top" (cai da barra: painéis e menus), "bottom" (sobe: bilhetes e folhas), "center"
    // (janelas e diálogos), "left"/"right" (desliza do lado)
    property string from: "top"
    property real tilt: 2.2       // inclinação inicial, em graus (o sinal alterna o lado)
    property bool foldOnClose: true // diálogos cujo conteúdo muda ao fechar: só a abertura é animada
    readonly property bool animated: !gestures.reduceMotion
    readonly property bool shown: open || fold.running
    visible: false

    Binding { target: motion.target; property: "visible"; value: motion.shown; when: motion.target !== null }
    Binding { target: motion.target; property: "enabled"; value: false; when: motion.target !== null && fold.running }
    Binding {
        target: motion.target
        property: "transformOrigin"
        when: motion.target !== null
        value: motion.from === "top" ? Item.Top : motion.from === "bottom" ? Item.Bottom : motion.from === "left" ? Item.Left
             : motion.from === "right" ? Item.Right : Item.Center
    }

    onOpenChanged: {
        if (!motion.target)
            return
        if (!motion.animated || (!motion.open && !motion.foldOnClose)) {
            unfold.stop()
            fold.stop()
            motion.target.opacity = 1
            motion.target.scale = 1
            motion.target.rotation = 0
            return
        }
        if (motion.open) {
            fold.stop()
            unfold.restart()
        } else {
            unfold.stop()
            fold.restart()
        }
    }

    ParallelAnimation { // abrir: o papel desdobra e assenta
        id: unfold
        NumberAnimation { target: motion.target; property: "opacity"; from: 0; to: 1; duration: 110; easing.type: Easing.OutQuad }
        NumberAnimation {
            target: motion.target; property: "scale"; from: motion.from === "center" ? 0.84 : 0.9; to: 1
            duration: 260; easing.type: Easing.OutBack; easing.overshoot: 1.7
        }
        NumberAnimation {
            target: motion.target; property: "rotation"; from: motion.tilt; to: 0
            duration: 300; easing.type: Easing.OutBack; easing.overshoot: 2.4
        }
    }
    ParallelAnimation { // fechar: dobra e sai, rápido (não atrapalha quem trabalha)
        id: fold
        NumberAnimation { target: motion.target; property: "opacity"; to: 0; duration: 130; easing.type: Easing.InQuad }
        NumberAnimation { target: motion.target; property: "scale"; to: 0.93; duration: 130; easing.type: Easing.InQuad }
        NumberAnimation { target: motion.target; property: "rotation"; to: -motion.tilt * 0.6; duration: 130; easing.type: Easing.InQuad }
        onFinished: {
            motion.target.opacity = 1
            motion.target.scale = 1
            motion.target.rotation = 0
        }
    }
}
