import QtQuick
import FlipPad 1.0

// Um projeto no Teatro (Mega Update, Parte 3): um caderninho de espiral recortado em papel, como o da logo, com a
// página mostrando o desenho (a miniatura do conteúdo real), o nome, a data da última edição, a resolução, os quadros e
// o FPS. Tocar abre; tocar e segurar, clicar com o botão direito ou o "..." abre o menu. A estrela marca como favorito
// (e vira um adesivo no canto do caderno).
Item {
    id: card
    required property int index
    required property string name
    required property string path
    required property string modifiedText
    required property string infoText
    required property string thumbnail
    required property string status
    required property bool favorite
    required property real aspect
    required property bool legacy
    readonly property Theme theme: Theme {}
    signal openRequested()
    signal menuRequested()

    scale: press.pressed ? 0.96 : 1.0
    Behavior on scale { enabled: !gestures.reduceMotion; NumberAnimation { duration: 160; easing.type: Easing.OutBack } }
    // dez/2026: apontar o caderninho (computador) o inclina um pouco, como quem vai pegá-lo da mesa
    rotation: hover.hovered && !press.pressed ? -1.2 : 0
    Behavior on rotation { enabled: !gestures.reduceMotion; NumberAnimation { duration: 180; easing.type: Easing.OutBack } }
    HoverHandler { id: hover }
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Projeto %1").arg(card.name) + (card.favorite ? ", " + qsTr("favorito") : "") + ". " + card.modifiedText + ". " + card.infoText
    Accessible.description: qsTr("Abre o projeto. O botão ao lado tem mais opções.")
    Accessible.focusable: true
    Accessible.onPressAction: card.openRequested()

    PaperCard { // o caderninho: papel recortado com contorno de tinta e sombra de recorte
        anchors.fill: parent
        anchors.margins: 6
        anchors.topMargin: 12
        color: card.theme.paper
        edgeColor: card.theme.cutInk
        edgeWidth: 2.4
        radius: 16
        shadow: 4
        wobble: 0.7
        textured: true
        seedKey: card.name
    }
    Row { // a espiral (furos e argolas por cima da borda, como na logo)
        x: 22
        y: 4
        spacing: Math.max(10, (card.width - 44 - ringCount * 9) / Math.max(1, ringCount - 1))
        readonly property int ringCount: Math.max(3, Math.min(9, Math.floor((card.width - 44) / 24)))
        Repeater {
            model: parent.ringCount
            Item {
                width: 9
                height: 20
                Rectangle { x: 1.5; y: 13; width: 6; height: 6; radius: 3; color: card.theme.cutInk; opacity: 0.8 } // o furo
                Rectangle { width: 9; height: 17; radius: 4.5; color: "transparent"; border.width: 2.6; border.color: card.theme.cutInk }
            }
        }
    }
    Item { // a página com o desenho
        id: frame
        x: 16
        y: 28
        width: card.width - 32
        height: Math.round(width * 0.58)
        Rectangle { // o papel do quadro, na proporção do projeto
            id: paper
            anchors.centerIn: parent
            width: Math.min(parent.width - 6, (parent.height - 6) * card.aspect)
            height: width / card.aspect
            color: "#F7FCFF"
            border.width: 1.5
            border.color: card.theme.pencil
            Image {
                objectName: "projectThumbnail"
                anchors.fill: parent
                source: card.thumbnail
                visible: card.thumbnail !== ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                cache: false
                smooth: true
                opacity: status === Image.Ready ? 1 : 0 // a miniatura aparece como tinta secando
                Behavior on opacity { enabled: !gestures.reduceMotion; NumberAnimation { duration: 220 } }
            }
            Rectangle { // alto contraste (PaperCraft): o contorno inteiro, por cima da miniatura
                anchors.fill: parent
                visible: card.theme.contrast === true
                color: "transparent"
                border.width: 2
                border.color: card.theme.ink
            }
            ArtItem { // ainda lendo: o lápis rabisca enquanto espera
                id: sketching
                visible: card.thumbnail === "" && card.status === "lendo"
                anchors.centerIn: parent
                width: Math.min(parent.width, parent.height) * 0.5
                height: width
                source: "ferramentas/lapis.svg"
                opacity: 0.6
                SequentialAnimation on rotation {
                    running: sketching.visible && !gestures.reduceMotion
                    loops: Animation.Infinite
                    NumberAnimation { to: -9; duration: 260; easing.type: Easing.InOutQuad }
                    NumberAnimation { to: 7; duration: 260; easing.type: Easing.InOutQuad }
                }
            }
            Column { // danificado: a folha rasgada e o motivo
                visible: card.status === "danificado"
                anchors.centerIn: parent
                spacing: 4
                FlipIcon { anchors.horizontalCenter: parent.horizontalCenter; name: "file"; size: 30; color: card.theme.danger }
                Text { text: qsTr("danificado"); font.pixelSize: 12; font.bold: true; color: card.theme.danger; anchors.horizontalCenter: parent.horizontalCenter }
            }
        }
    }
    Text {
        id: title
        objectName: "projectName"
        anchors.top: frame.bottom
        anchors.topMargin: 10
        anchors.left: parent.left
        anchors.leftMargin: 16
        anchors.right: favButton.left
        anchors.rightMargin: 4
        text: card.name
        elide: Text.ElideRight
        fontSizeMode: Text.HorizontalFit // no celular o cartão é estreito: encolhe um pouco antes de cortar
        minimumPixelSize: 12
        font.pixelSize: 16
        font.bold: true
        color: card.theme.ink
    }
    Text {
        id: date
        anchors.top: title.bottom
        anchors.topMargin: 2
        anchors.left: title.left
        anchors.right: parent.right
        anchors.rightMargin: 14
        text: card.modifiedText + (card.legacy ? " · " + qsTr("formato antigo") : "")
        elide: Text.ElideRight
        font.pixelSize: 12
        color: card.theme.inkSoft
    }
    Text {
        anchors.top: date.bottom
        anchors.topMargin: 1
        anchors.left: title.left
        anchors.right: parent.right
        anchors.rightMargin: 14
        text: card.infoText
        elide: Text.ElideRight
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: 9
        font.pixelSize: 12
        color: card.status === "danificado" ? card.theme.danger : card.theme.inkSoft
    }
    TapHandler {
        id: press
        onTapped: card.openRequested()
        onLongPressed: card.menuRequested()
    }
    TapHandler { acceptedButtons: Qt.RightButton; onTapped: card.menuRequested() }
    Item { // favorito: um adesivo de estrela no canto do caderno
        objectName: "favoriteSticker"
        visible: card.favorite
        x: card.width - width - 2
        y: 4
        width: 34
        height: 34
        rotation: 12
        Rectangle { anchors.fill: parent; radius: width / 2; color: "white"; border.width: 2; border.color: card.theme.cutInk }
        FlipIcon { anchors.centerIn: parent; name: "starFilled"; size: 22; color: card.theme.starYellow }
    }
    Item { // estrela de favorito (por cima do toque de abrir)
        id: favButton
        objectName: "favoriteButton"
        anchors.top: frame.bottom
        anchors.topMargin: 4
        anchors.right: parent.right
        anchors.rightMargin: 8
        width: 40
        height: 40
        FlipIcon {
            anchors.centerIn: parent
            name: card.favorite ? "starFilled" : "star"
            size: 24
            color: card.favorite ? card.theme.starInk : card.theme.inkSoft
        }
        MouseArea { anchors.fill: parent; onClicked: library.setFavorite(card.path, !card.favorite) } // não abre o projeto
        Accessible.role: Accessible.Button
        Accessible.name: card.favorite ? qsTr("Tirar %1 dos favoritos").arg(card.name) : qsTr("Favoritar %1").arg(card.name)
        Accessible.focusable: true
        Accessible.onPressAction: library.setFavorite(card.path, !card.favorite)
    }
    Item {
        id: moreButton
        objectName: "projectMenuButton"
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 8
        anchors.right: parent.right
        anchors.rightMargin: 8
        width: 40
        height: 34
        FlipIcon { anchors.centerIn: parent; name: "more"; size: 24; color: card.theme.ink }
        MouseArea { anchors.fill: parent; onClicked: card.menuRequested() }
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Mais opções de %1").arg(card.name)
        Accessible.focusable: true
        Accessible.onPressAction: card.menuRequested()
    }
}
