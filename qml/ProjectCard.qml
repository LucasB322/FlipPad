import QtQuick
import FlipPad 1.0

// Um projeto no Teatro: uma folha de papel com o desenho emoldurado (a miniatura do conteúdo real), o nome, a data da
// última edição, a resolução, os quadros e o FPS. Tocar abre; tocar e segurar, clicar com o botão direito ou o "..."
// abre o menu. A estrela marca como favorito.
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

    PaperCard {
        anchors.fill: parent
        anchors.margins: 4
        color: card.theme.paper
        edgeColor: card.theme.panelEdge
        edgeWidth: 1.6
        radius: 14
        shadow: 2.5
        textured: true
        seedKey: card.name
    }
    Item { // a moldurinha com o desenho
        id: frame
        x: 14
        y: 14
        width: card.width - 28
        height: Math.round(width * 0.62)
        PaperCard {
            anchors.fill: parent
            texture: "madeira"
            color: "#ECD2A6"
            color2: "#C89E66"
            edgeColor: "#7A552E"
            edgeWidth: 1.2
            radius: 4
            wobble: 0.4
            shadow: 2
            seedKey: card.name + "moldura"
        }
        Rectangle { // o papel do quadro, na proporção do projeto
            id: paper
            anchors.centerIn: parent
            width: Math.min(parent.width - 14, (parent.height - 14) * card.aspect)
            height: width / card.aspect
            color: "#F7FCFF"
            Image {
                objectName: "projectThumbnail"
                anchors.fill: parent
                source: card.thumbnail
                visible: card.thumbnail !== ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                cache: false
                smooth: true
            }
            ArtItem { // ainda lendo: um lápis esperando
                visible: card.thumbnail === "" && card.status === "lendo"
                anchors.centerIn: parent
                width: Math.min(parent.width, parent.height) * 0.5
                height: width
                source: "ferramentas/lapis.svg"
                opacity: 0.6
            }
            Column { // danificado: a folha rasgada e o motivo
                visible: card.status === "danificado"
                anchors.centerIn: parent
                spacing: 4
                FlipIcon { anchors.horizontalCenter: parent.horizontalCenter; name: "file"; size: 30; color: card.theme.danger }
                Text { text: "danificado"; font.pixelSize: 12; font.bold: true; color: card.theme.danger; anchors.horizontalCenter: parent.horizontalCenter }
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
        text: card.modifiedText + (card.legacy ? " · formato antigo" : "")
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
        font.pixelSize: 12
        color: card.status === "danificado" ? card.theme.danger : card.theme.inkSoft
    }
    TapHandler {
        id: press
        onTapped: card.openRequested()
        onLongPressed: card.menuRequested()
    }
    TapHandler { acceptedButtons: Qt.RightButton; onTapped: card.menuRequested() }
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
            color: card.favorite ? card.theme.orange : card.theme.inkSoft
        }
        MouseArea { anchors.fill: parent; onClicked: library.setFavorite(card.path, !card.favorite) } // não abre o projeto
        Accessible.role: Accessible.Button
        Accessible.name: card.favorite ? "Tirar dos favoritos" : "Favoritar"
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
        Accessible.name: "Mais opções de " + card.name
    }
}
