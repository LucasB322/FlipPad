import QtQuick
import PaperCraft 1.0

// Na tela Criar Novo: liga e desliga a música ali mesmo (a mesma escolha de Configurações > Áudio).
FlipButton {
    objectName: "musicButton"
    implicitWidth: Math.round(44 * Access.targetScale)
    implicitHeight: Math.round(44 * Access.targetScale)
    iconSize: 20
    icon: active ? "audio" : "mute"
    label: qsTr("Música ambiente")
    active: Sounds.musicOn && !Sounds.muted
    onClicked: {
        const on = !active
        if (on)
            Sounds.muted = false
        Sounds.musicOn = on
    }
}
