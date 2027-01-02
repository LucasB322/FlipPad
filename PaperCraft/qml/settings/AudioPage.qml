import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// ÁUDIO: música e efeitos, cada um com a sua chave e o seu volume, e o "silenciar tudo" por cima dos dois (sem mexer neles). O
// som dos projetos (o que a pessoa põe nas animações) não passa por aqui.
Column {
    id: root
    readonly property Theme theme: Theme {}
    spacing: Math.round(12 * Access.gap)
    Text {
        visible: !Sounds.available
        width: parent.width
        wrapMode: Text.Wrap
        text: qsTr("Este aparelho não tem saída de som disponível agora. As escolhas ficam guardadas.")
        font.pixelSize: root.theme.textBody
        color: root.theme.danger
    }
    SectionCard {
        OptionRow {
            objectName: "muteAll"
            icon: Sounds.muted ? "mute" : "speaker"
            title: qsTr("Silenciar tudo")
            detail: qsTr("Desliga a música e os efeitos do aplicativo de uma vez. As escolhas abaixo continuam como estão.")
            checked: Sounds.muted
            onToggled: (on) => Sounds.muted = on
        }
    }
    SectionCard {
        title: qsTr("Música ambiente")
        gap: 8
        OptionRow {
            objectName: "musicSwitch"
            icon: "audio"
            title: qsTr("Tocar a bossa nova")
            detail: qsTr("Um violão tranquilo, só na tela Criar Novo. No resto do aplicativo, silêncio para desenhar.")
            checked: Sounds.musicOn
            onToggled: (on) => Sounds.musicOn = on
        }
        OptionLevel {
            objectName: "musicVolume"
            title: qsTr("Volume da música")
            enabled: Sounds.musicOn && !Sounds.muted
            value: Sounds.musicVolume
            onMoved: (v) => Sounds.musicVolume = v
        }
    }
    SectionCard {
        title: qsTr("Efeitos sonoros")
        gap: 8
        OptionRow {
            objectName: "effectsSwitch"
            icon: "pencil"
            title: qsTr("Sons de papel e lápis")
            detail: qsTr("Um risco de lápis nos botões e um chocalho depois de excluir um projeto ou um arquivo.")
            checked: Sounds.effectsOn
            onToggled: (on) => { Sounds.effectsOn = on; if (on) Sounds.play("rascunho") }
        }
        OptionLevel {
            objectName: "effectsVolume"
            title: qsTr("Volume dos efeitos")
            enabled: Sounds.effectsOn && !Sounds.muted
            value: Sounds.effectsVolume
            onMoved: (v) => Sounds.effectsVolume = v
            onSettled: Sounds.play("rascunho") // o volume novo, ouvido na hora
        }
        Flow {
            x: 6
            width: parent.width - 12
            spacing: Math.round(8 * Access.gap)
            enabled: Sounds.effectsOn && !Sounds.muted
            FlipButton { objectName: "hearPencil"; implicitHeight: Math.round(40 * Access.targetScale); silent: true; icon: "play"; iconSize: 14; text: qsTr("Lápis"); label: qsTr("Ouvir o som do lápis"); onClicked: Sounds.play("rascunho") }
            FlipButton { objectName: "hearRattle"; implicitHeight: Math.round(40 * Access.targetScale); silent: true; icon: "play"; iconSize: 14; text: qsTr("Chocalho"); label: qsTr("Ouvir o som do chocalho"); onClicked: Sounds.play("chocalho") }
        }
    }
    Text {
        width: parent.width
        wrapMode: Text.Wrap
        text: qsTr("Tudo o que faz som também aparece na tela: dá para usar o FlipPad inteiro sem ouvir nada. O volume das suas animações fica na Área de Áudio de cada projeto.")
        font.pixelSize: root.theme.textTool
        color: root.theme.inkSoft
    }
}
