import QtQuick
import FlipPad 1.0

// Botão do FlipPad: um cartãozinho de papel recortado à mão (ateliê, V.3 redesign). Ao pressionar, "quica" (animação
// elástica), no espírito lúdico do Flipnote. `art` troca o ícone por uma ilustração da marca (lápis, borracha...).
// Acessibilidade (V.3 fase 6): papel "botão", nome falado (`label`, o texto ou o nome do ícone em português) e ação de
// pressionar para leitores de tela; "reduzir animações" (preferências) desliga o quique.
Item {
    id: root
    property string icon: ""
    property string art: ""        // ilustração de branding/ (ex.: "ferramentas/lapis.svg") no lugar do ícone
    property string text: ""
    property bool primary: false   // azul cheio: ação principal
    property bool active: false    // ligado (ferramenta/opção selecionada)
    property bool danger: false
    property real iconSize: 26
    property real cornerRadius: theme.radius
    property string label: "" // nome para leitores de tela (botões só com ícone)
    // nomes falados dos ícones (quando o botão não tem `label` nem texto)
    readonly property var iconNames: ({
        "pencil": "Pincel", "eraser": "Borracha", "smudge": "Misturar", "eyedropper": "Conta-gotas", "select": "Seleção",
        "transform": "Transformar", "filter": "Filtros e efeitos", "move": "Mover desenho", "hand": "Mão", "trash": "Limpar",
        "undo": "Desfazer", "redo": "Refazer", "zoomIn": "Aproximar", "zoomOut": "Afastar", "play": "Tocar", "pause": "Pausar",
        "rewind": "Voltar ao início", "replay": "Tocar do início", "chevronLeft": "Anterior", "chevronRight": "Próximo",
        "chevronUp": "Subir", "chevronDown": "Descer", "plus": "Adicionar", "minus": "Diminuir", "close": "Fechar",
        "expand": "Tela cheia", "shrink": "Sair da tela cheia", "onion": "Onion skin", "grid": "Grade", "layers": "Camadas",
        "folder": "Projetos", "save": "Salvar", "export": "Exportar", "settings": "Ajustes", "duplicate": "Duplicar",
        "copy": "Copiar", "cut": "Recortar", "paste": "Colar", "flipH": "Espelhar na horizontal", "flipV": "Espelhar na vertical",
        "eraseAll": "Limpar quadros", "fit": "Ajustar", "target": "Centralizar", "oneshot": "Uma vez", "loop": "Repetir",
        "pingpong": "Ida e volta", "rotateLeft": "Girar à esquerda", "rotateRight": "Girar à direita", "check": "Confirmar",
        "wand": "Seleção automática", "lasso": "Laço", "ellipse": "Elipse", "invert": "Inverter", "magnet": "Encaixe",
        "ratio": "Escala uniforme", "frames": "Quadros selecionados", "eye": "Visível", "eyeOff": "Oculta", "lock": "Bloqueada",
        "unlock": "Desbloqueada", "merge": "Combinar", "rowsMore": "Linhas maiores", "rowsLess": "Linhas menores",
        "keyboard": "Atalhos", "book": "Modo Flipbook", "brushes": "Pincéis", "star": "Favorito",
        "text": "Texto", "audio": "Áudio", "mic": "Gravar", "image": "Imagem", "file": "Arquivo", "bold": "Negrito",
        "italic": "Itálico", "gif": "GIF animado", "record": "Gravar", "stop": "Parar", "alignLeft": "Alinhar à esquerda",
        "alignHCenter": "Centralizar", "alignRight": "Alinhar à direita",
        "theater": "Teatro", "search": "Buscar", "more": "Mais opções", "folderPlus": "Nova pasta", "rename": "Renomear",
        "arrowLeft": "Voltar", "sort": "Ordenar", "sparkle": "Novo"
    })
    readonly property Theme theme: Theme {}
    signal clicked()

    implicitWidth: root.text !== "" ? row.implicitWidth + 28 : 52
    implicitHeight: 52
    opacity: enabled ? 1.0 : 0.4
    scale: area.pressed ? 0.88 : 1.0
    Behavior on scale { enabled: !gestures.reduceMotion; NumberAnimation { duration: 200; easing.type: Easing.OutBack; easing.overshoot: 3.0 } }

    Accessible.role: Accessible.Button
    readonly property string spokenName: root.label !== "" ? root.label : (root.text !== "" ? root.text : (root.iconNames[root.icon] || ""))
    Accessible.name: root.spokenName
    Accessible.checkable: false
    Accessible.onPressAction: if (root.enabled) root.clicked()

    PaperCard {
        anchors.fill: parent
        radius: root.cornerRadius
        seedKey: root.objectName !== "" ? root.objectName : root.icon + root.text
        color: root.primary ? root.theme.blue : (root.active ? root.theme.blueSoft : root.theme.paper)
        edgeColor: root.primary ? root.theme.blueDark : (root.active ? root.theme.blue : root.theme.panelEdge)
        edgeWidth: root.primary || root.active ? 2.2 : 1.6
        wobble: 0.7
        shadow: area.pressed ? 0 : 1.6
    }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6
        ArtItem {
            visible: root.art !== ""
            anchors.verticalCenter: parent.verticalCenter
            width: root.iconSize * 1.25
            height: root.iconSize * 1.25
            source: root.art
        }
        FlipIcon {
            visible: root.icon !== "" && root.art === ""
            anchors.verticalCenter: parent.verticalCenter
            name: root.icon
            size: root.iconSize
            color: root.primary ? "white" : (root.danger ? root.theme.danger : (root.active ? root.theme.blueDark : root.theme.ink))
        }
        Text {
            visible: root.text !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            font.pixelSize: 15
            font.bold: true
            color: root.primary ? "white" : root.theme.ink
        }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        onClicked: root.clicked()
    }
}
