import QtQuick
import PaperCraft 1.0

// ONION SKIN: ligar, quantos quadros antes e depois, opacidade e cor. As contas são do TimelineController (C++).
// Em pé, uma linha por ajuste; deitada (celulares), três linhas: cobre menos do Stage, onde se vê o resultado.
TimelinePopover {
    id: root
    signal closeRequested()
    readonly property Theme theme: Theme {}
    readonly property real half: Math.floor((root.innerWidth - flow.spacing) / 2)
    readonly property bool shortNames: root.wide && root.half < 186
    readonly property real k: Math.max(Access.targetScale, 0.5 + 0.5 * Access.textScale) // tudo cresce junto
    readonly property real line: Math.round(34 * k)
    readonly property real head: Math.round(36 * k)
    tallWidth: Math.round(272 * k)
    wideWidth: Math.round(452 * k)
    wideMinWidth: 340
    tallHeight: 2 * head + 2 * line + Math.round(50 + (Access.textScale - 1) * 22) + (Access.bigTargets ? 6 : 0) + 4 * flow.spacing // (50: a régua com o nome em cima)
    contentHeight: flow.implicitHeight

    component Stepper: Row { // "Anteriores  − 2 +"
        id: stepper
        property string title: ""
        property string name: ""
        property int value: 0
        signal step(int by)
        spacing: Math.round(6 * Access.gap)
        height: root.line
        Text { width: Math.max(40, stepper.width - 2 * Math.round(34 * Access.targetScale) - Math.round(22 * Access.textScale) - 3 * stepper.spacing); elide: Text.ElideRight; text: stepper.title; font.pixelSize: Math.round(13 * Access.textScale); color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
        FlipButton { objectName: stepper.name + "Minus"; implicitWidth: Math.round(34 * Access.targetScale); implicitHeight: Math.round(34 * Access.targetScale); iconSize: 16; icon: "minus"; label: qsTr("%1: um a menos").arg(stepper.title); onClicked: stepper.step(-1) }
        Text { objectName: stepper.name + "Text"; width: Math.round(22 * Access.textScale); horizontalAlignment: Text.AlignHCenter; text: stepper.value; font.pixelSize: Math.round(15 * Access.textScale); font.bold: true; color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
        FlipButton { objectName: stepper.name + "Plus"; implicitWidth: Math.round(34 * Access.targetScale); implicitHeight: Math.round(34 * Access.targetScale); iconSize: 16; icon: "plus"; label: qsTr("%1: um a mais").arg(stepper.title); onClicked: stepper.step(1) }
    }

    Flow {
        id: flow
        width: root.innerWidth
        spacing: root.snug ? 5 : 8
        Item { // o título, ligar, a cor (deitada) e fechar
            width: root.innerWidth
            height: root.head
            Row {
                spacing: Math.round(7 * Access.gap)
                height: parent.height
                FlipIcon { name: "onion"; size: 22; color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
                Text { visible: !root.wide || root.innerWidth > 330 * root.k; text: qsTr("Onion skin"); font.pixelSize: Math.round(16 * Access.textScale); font.bold: true; color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
                HelpButton { topic: "onion"; visible: Access.helpButtons && root.innerWidth > 230 * root.k; anchors.verticalCenter: parent.verticalCenter }
            }
            FlipButton {
                objectName: "onionEnableButton"
                anchors.right: root.wide ? wideTint.left : closeButton.left
                anchors.rightMargin: 6
                height: root.head
                text: editor.onionSkin ? qsTr("Ligado") : qsTr("Desligado")
                active: editor.onionSkin
                onClicked: editor.onionSkin = !editor.onionSkin
            }
            FlipButton {
                id: wideTint
                objectName: "onionTintWide"
                visible: root.wide
                anchors.right: closeButton.left
                anchors.rightMargin: 6
                height: root.head
                text: qsTr("Colorir")
                active: timeline.onionTint
                onClicked: timeline.onionTint = !timeline.onionTint
            }
            FlipButton {
                id: closeButton
                objectName: "onionCloseButton"
                anchors.right: parent.right
                width: Math.round(32 * Access.targetScale)
                height: root.head
                iconSize: 15
                icon: "close"
                label: qsTr("Fechar o Onion skin")
                onClicked: root.closeRequested()
            }
        }
        Stepper { title: root.shortNames ? qsTr("Antes") : qsTr("Anteriores"); name: "onionBefore"; width: root.wide ? root.half : root.innerWidth; value: timeline.onionBefore; onStep: (by) => timeline.onionBefore = timeline.onionBefore + by }
        Stepper { title: root.shortNames ? qsTr("Depois") : qsTr("Seguintes"); name: "onionAfter"; width: root.wide ? root.half : root.innerWidth; value: timeline.onionAfter; onStep: (by) => timeline.onionAfter = timeline.onionAfter + by }
        Item { // deitada, o nome fica na mesma linha da régua
            width: root.innerWidth
            height: opacity.implicitHeight
            Text { visible: root.wide; text: qsTr("Opacidade"); font.pixelSize: Math.round(13 * Access.textScale); color: root.theme.ink; anchors.verticalCenter: parent.verticalCenter }
            ValueSlider { id: opacity; objectName: "onionOpacitySlider"; inline: root.wide; x: root.wide ? Math.round(78 * Access.textScale) : 0; width: parent.width - x; control: timeline.onionOpacityControl }
        }
        FlipButton {
            objectName: "onionTintButton"
            visible: !root.wide
            height: root.head
            text: qsTr("Colorir (antes / depois)")
            active: timeline.onionTint
            onClicked: timeline.onionTint = !timeline.onionTint
        }
    }
}
