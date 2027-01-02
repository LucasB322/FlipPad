import QtQuick
import FlipPad 1.0
import PaperCraft 1.0

// ACESSIBILIDADE, em cinco seções: visão, leitores de tela e teclado, mobilidade, movimentos e o geral. Cada escolha vale na hora,
// em todas as telas: dá para ver o efeito aqui mesmo.
Column {
    id: root
    property string section: "visao"
    readonly property Theme theme: Theme {}
    signal inputRequested(string tab)
    function show(what) { root.section = what }
    spacing: Math.round(12 * Access.gap)

    SectionTabs {
        model: [
            { id: "visao", title: qsTr("Visão") }, { id: "leitores", title: qsTr("Leitores de tela") }, { id: "mobilidade", title: qsTr("Mobilidade") },
            { id: "movimento", title: qsTr("Movimento") }, { id: "apoio", title: qsTr("Geral") }
        ]
        current: root.section
        onChosen: (id) => root.section = id
    }

    // ---------------------------------------------------------------- visão
    SectionCard {
        visible: root.section === "visao"
        title: qsTr("Tamanho")
        gap: 6
        OptionChoice {
            title: qsTr("Tamanho da interface")
            detail: Access.scale < Access.uiScale - 0.01 ? qsTr("Nesta janela cabe até %1%. Numa janela maior, vale o tamanho escolhido.").arg(Math.round(Access.scale * 100))
                                                          : qsTr("Botões, painéis e textos crescem juntos, em todas as telas.")
            model: [{ value: 1, label: "100%", name: "uiScale100" }, { value: 1.15, label: "115%", name: "uiScale115" },
                    { value: 1.3, label: "130%", name: "uiScale130" }, { value: 1.5, label: "150%", name: "uiScale150" }]
            current: Access.uiScale
            onChosen: (v) => Access.uiScale = v
        }
        OptionChoice {
            title: qsTr("Tamanho dos textos")
            detail: qsTr("Só as letras, sem mudar o tamanho dos botões.")
            model: [{ value: 1, label: "100%", name: "textScale100" }, { value: 1.2, label: "120%", name: "textScale120" },
                    { value: 1.4, label: "140%", name: "textScale140" }, { value: 1.6, label: "160%", name: "textScale160" }]
            current: Access.textScale
            onChosen: (v) => Access.textScale = v
        }
        OptionRow {
            objectName: "bigTargetsVision"
            title: qsTr("Controles maiores")
            detail: qsTr("Botões e ícones 20% maiores, com uma área de toque mais larga em volta.")
            checked: Access.bigTargets
            onToggled: (on) => Access.bigTargets = on
        }
    }
    SectionCard {
        visible: root.section === "visao"
        title: qsTr("Cores")
        Grid { // cada tema é uma amostra: o papel, a tinta e o botão dele
            id: looks
            x: 6
            width: parent.width - 12
            columns: width >= 340 ? 2 : 1
            spacing: Math.round(9 * Access.gap)
            topPadding: 2
            bottomPadding: 6
            Repeater {
                model: [
                    { id: "papel", title: qsTr("Papel"), detail: qsTr("O ateliê de sempre") },
                    { id: "claro", title: qsTr("Papel claro"), detail: qsTr("Folhas claras e tinta mais escura") },
                    { id: "contraste", title: qsTr("Alto contraste"), detail: qsTr("Preto no branco, contornos firmes") },
                    { id: "noite", title: qsTr("Alto contraste escuro"), detail: qsTr("Letras claras em papel escuro") }
                ]
                Item {
                    id: look
                    required property var modelData
                    readonly property bool current: Access.theme === modelData.id
                    readonly property color ink: Access.sample(modelData.id, "tinta")
                    objectName: "theme_" + modelData.id
                    width: (looks.width - (looks.columns - 1) * looks.spacing) / looks.columns
                    height: Math.round(Math.max(62, lookWords.implicitHeight + 20))
                    activeFocusOnTab: true
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: modelData.title
                    Accessible.description: modelData.detail
                    Accessible.checkable: true
                    Accessible.checked: current
                    Accessible.focusable: true
                    Accessible.onPressAction: look.choose()
                    function choose() { Sounds.play("rascunho"); Access.theme = look.modelData.id }
                    Rectangle { // a amostra é chapada de propósito: mostra as cores, não a textura
                        anchors.fill: parent
                        radius: 10
                        color: Access.sample(look.modelData.id, "papel")
                        border.width: look.current ? 3 : 1.5
                        border.color: look.current ? Access.sample(look.modelData.id, "destaque") : look.ink
                        Rectangle { x: 10; width: 26; height: 26; anchors.verticalCenter: parent.verticalCenter; radius: 7; color: Access.sample(look.modelData.id, "destaque")
                            FlipIcon { anchors.centerIn: parent; name: look.current ? "check" : "pencil"; size: 15; depth: 0; color: Access.sample(look.modelData.id, "papel") } }
                        Column {
                            id: lookWords
                            x: 46
                            width: parent.width - 54
                            anchors.verticalCenter: parent.verticalCenter
                            Text { Accessible.ignored: true; width: parent.width; text: look.modelData.title; wrapMode: Text.Wrap; font.pixelSize: root.theme.textBody; font.bold: true; font.underline: look.current; color: look.ink }
                            Text { Accessible.ignored: true; width: parent.width; text: look.modelData.detail; wrapMode: Text.Wrap; font.pixelSize: root.theme.textCaption; color: look.ink }
                        }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: look.choose() }
                }
            }
        }
        OptionRow {
            objectName: "outlinesSwitch"
            title: qsTr("Contornos mais visíveis")
            detail: Access.contrast ? qsTr("Os temas de alto contraste já trazem os contornos.") : qsTr("Um traço firme em volta de botões e painéis, e mais forte no que está escolhido.")
            enabled: !Access.contrast
            checked: Access.strongOutlines
            onToggled: (on) => Access.outlines = on
        }
        OptionRow {
            objectName: "plainSwitch"
            title: qsTr("Papel liso")
            detail: Access.contrast ? qsTr("Os temas de alto contraste já usam papel liso.") : qsTr("Tira as fibras e as texturas do fundo: menos coisas entre você e o texto.")
            enabled: !Access.contrast
            checked: Access.flat
            onToggled: (on) => Access.plain = on
        }
        OptionRow {
            objectName: "iconLabelsSwitch"
            title: qsTr("Nomes nos ícones")
            detail: qsTr("Escreve embaixo de cada ícone o que ele faz.")
            checked: Access.iconLabels
            onToggled: (on) => Access.iconLabels = on
        }
    }

    // ---------------------------------------------------------------- leitores de tela e teclado
    SectionCard {
        visible: root.section === "leitores"
        title: qsTr("Avisos falados")
        Text {
            x: 6
            width: parent.width - 12
            wrapMode: Text.Wrap
            text: Access.readerActive ? qsTr("Um leitor de tela está usando o FlipPad agora.") : qsTr("Nenhum leitor de tela em uso agora. Se você ligar um (TalkBack, VoiceOver, Narrador, NVDA ou Orca), o FlipPad conversa com ele.")
            font.pixelSize: root.theme.textTool
            color: root.theme.inkSoft
        }
        OptionRow {
            objectName: "announceSwitch"
            title: qsTr("Avisar o que acontece no editor")
            detail: qsTr("Diz o quadro, a camada, a ferramenta e os painéis quando mudam.")
            checked: Access.announce
            onToggled: (on) => Access.announce = on
        }
        OptionRow {
            objectName: "speakSwitch"
            enabled: Speech.available
            title: qsTr("Falar com a voz do aparelho")
            detail: Speech.available ? qsTr("O próprio FlipPad lê os avisos em voz alta. Para quem não usa um leitor de tela.")
                                      : qsTr("Este aparelho não oferece uma voz para o idioma escolhido.")
            checked: Access.speak
            onToggled: (on) => Access.speak = on
        }
    }
    SectionCard {
        visible: root.section === "leitores"
        title: qsTr("Pelo teclado")
        gap: 5
        Repeater {
            model: [
                { keys: ["Tab", "Shift + Tab"], text: qsTr("O próximo controle e o anterior") },
                { keys: ["F6", "Shift + F6"], text: qsTr("A próxima área da tela e a anterior") },
                { keys: [qsTr("Espaço"), "Enter"], text: qsTr("Aperta o que está em foco") },
                { keys: ["←", "→"], text: qsTr("Muda de quadro; num controle deslizante, muda o valor") },
                { keys: ["Alt + ↑", "Alt + ↓"], text: qsTr("A camada de cima e a de baixo") },
                { keys: ["F1"], text: qsTr("Ajuda da área em que você está") },
                { keys: ["F2"], text: qsTr("Descreve o desenho deste quadro") },
                { keys: ["F3"], text: qsTr("Descreve a timeline") },
                { keys: ["F4"], text: qsTr("Diz a ferramenta, o pincel e a cor") },
                { keys: ["Ctrl + ↑", "Ctrl + ↓"], text: qsTr("Timeline mais alta e mais baixa") }
            ]
            Item {
                id: keyRow
                required property var modelData
                width: parent ? parent.width : 300
                height: Math.max(caps.height, keyText.implicitHeight) + 4
                Accessible.role: Accessible.StaticText
                Accessible.name: modelData.keys.join(", ") + ": " + modelData.text
                Row {
                    id: caps
                    x: 6
                    spacing: 5
                    anchors.verticalCenter: parent.verticalCenter
                    Repeater {
                        model: keyRow.modelData.keys
                        Rectangle { // a tecla
                            required property string modelData
                            width: capText.implicitWidth + 14
                            height: capText.implicitHeight + 8
                            radius: 5
                            color: root.theme.creamDark
                            border.width: 1.2
                            border.color: root.theme.pencil
                            Text { id: capText; Accessible.ignored: true; anchors.centerIn: parent; text: parent.modelData; font.pixelSize: root.theme.textCaption; font.bold: true; color: root.theme.ink }
                        }
                    }
                }
                Text {
                    id: keyText
                    Accessible.ignored: true
                    anchors.left: caps.right
                    anchors.leftMargin: 10
                    anchors.right: parent.right
                    anchors.rightMargin: 4
                    anchors.verticalCenter: parent.verticalCenter
                    text: keyRow.modelData.text
                    wrapMode: Text.Wrap
                    font.pixelSize: root.theme.textTool
                    color: root.theme.ink
                }
            }
        }
        Text {
            x: 6
            width: parent.width - 12
            wrapMode: Text.Wrap
            text: qsTr("Um anel mostra sempre onde está o foco. Teclados adaptados, acionadores e controles que o sistema apresenta como teclado seguem o mesmo caminho.")
            font.pixelSize: root.theme.textTool
            color: root.theme.inkSoft
        }
    }

    // ---------------------------------------------------------------- mobilidade
    SectionCard {
        visible: root.section === "mobilidade"
        title: qsTr("Toques")
        gap: 4
        OptionRow {
            objectName: "bigTargetsSwitch"
            title: qsTr("Controles maiores")
            detail: qsTr("Botões e ícones 20% maiores, com uma área de toque mais larga em volta.")
            checked: Access.bigTargets
            onToggled: (on) => Access.bigTargets = on
        }
        OptionRow {
            objectName: "spaciousSwitch"
            title: qsTr("Mais espaço entre os controles")
            detail: qsTr("Afasta um botão do outro, para um toque não pegar o vizinho.")
            checked: Access.spacious
            onToggled: (on) => Access.spacious = on
        }
        OptionChoice {
            title: qsTr("Ignorar toques repetidos")
            detail: qsTr("Um segundo toque no mesmo botão só conta depois deste tempo.")
            model: [{ value: 0, label: qsTr("Não"), name: "repeatGuard0" }, { value: 300, label: qsTr("%1 s").arg(Atelier.number(0.3, 1)), name: "repeatGuard300" },
                    { value: 600, label: qsTr("%1 s").arg(Atelier.number(0.6, 1)), name: "repeatGuard600" }, { value: 1000, label: qsTr("%1 s").arg(1), name: "repeatGuard1000" }]
            current: Access.repeatGuard
            onChosen: (v) => Access.repeatGuard = v
        }
    }
    SectionCard {
        visible: root.section === "mobilidade"
        title: qsTr("Em vez de arrastar")
        gap: 4
        OptionRow {
            objectName: "stepButtonsSwitch"
            title: qsTr("Botões no lugar de arrastar")
            detail: qsTr("Põe botões para mudar a altura da timeline, mover e redimensionar janelas e rolar as listas.")
            checked: Access.stepButtons
            onToggled: (on) => Access.stepButtons = on
        }
        OptionRow {
            objectName: "assistBarSwitch"
            title: qsTr("Barra de apoio")
            detail: qsTr("Uma fileira com o que mais se usa no editor (desfazer, quadros, tocar, zoom), ao alcance de uma mão só. Também substitui os gestos de dois dedos.")
            checked: Access.assistBar
            onToggled: (on) => Access.assistBar = on
        }
        OptionChoice {
            visible: Access.assistBar
            title: qsTr("Lado da barra")
            detail: qsTr("Num celular em pé ela fica sempre embaixo.")
            model: [{ value: "esquerda", label: qsTr("Esquerda"), name: "assistLeft" }, { value: "direita", label: qsTr("Direita"), name: "assistRight" },
                    { value: "embaixo", label: qsTr("Embaixo"), name: "assistBottom" }]
            current: Access.assistSide
            onChosen: (v) => Access.assistSide = v
        }
        OptionChoice {
            title: qsTr("Mão que desenha")
            detail: qsTr("As ferramentas ficam do lado oposto, para a mão não cobri-las.")
            model: [{ value: false, label: qsTr("Direita"), name: "accessRightHand" }, { value: true, label: qsTr("Esquerda"), name: "accessLeftHand" }]
            current: shell.leftHanded
            onChosen: (v) => shell.leftHanded = v
        }
        Flow {
            x: 6
            width: parent.width - 12
            spacing: Math.round(8 * Access.gap)
            topPadding: 4
            bottomPadding: 4
            FlipButton { objectName: "accessShortcuts"; implicitHeight: Math.round(42 * Access.targetScale); icon: "keyboard"; iconSize: 20; text: qsTr("Atalhos do teclado"); onClicked: root.inputRequested("shortcuts") }
            FlipButton { objectName: "accessGestures"; implicitHeight: Math.round(42 * Access.targetScale); icon: "hand"; iconSize: 20; text: qsTr("Gestos e toque"); onClicked: root.inputRequested("gestures") }
        }
    }

    // ---------------------------------------------------------------- movimento
    SectionCard {
        visible: root.section === "movimento"
        title: qsTr("Animações da interface")
        gap: 4
        OptionRow {
            objectName: "settingsReduceMotion"
            title: qsTr("Reduzir animações")
            detail: qsTr("Janelas e menus aparecem na hora, sem deslizar, e as demonstrações do Tutorial ficam paradas.")
            checked: gestures.reduceMotion
            onToggled: (on) => gestures.reduceMotion = on
        }
        OptionRow {
            objectName: "accessSplash"
            title: qsTr("Animação de abertura")
            detail: qsTr("A maquete que se monta quando o FlipPad abre.")
            checked: shell.splashEnabled
            onToggled: (on) => shell.splashEnabled = on
        }
        OptionRow {
            objectName: "accessAssembly"
            title: qsTr("Montagem do ateliê")
            detail: qsTr("As peças do editor chegando à mesa, na primeira vez que ele abre.")
            enabled: !gestures.reduceMotion
            checked: CraftPrefs.assembly && !gestures.reduceMotion
            onToggled: (on) => CraftPrefs.assembly = on
        }
    }
    Text {
        visible: root.section === "movimento"
        width: parent.width
        wrapMode: Text.Wrap
        text: qsTr("A interface não usa flashes. As suas animações podem ter clarões: os efeitos Piscar e Pulsar e os quadros muito contrastantes, trocados depressa, podem incomodar ou fazer mal a quem é sensível à luz.")
        font.pixelSize: root.theme.textTool
        color: root.theme.inkSoft
    }

    // ---------------------------------------------------------------- geral
    SectionCard {
        visible: root.section === "apoio"
        title: qsTr("Ajuda e segurança")
        gap: 4
        OptionRow {
            objectName: "helpButtonsSwitch"
            title: qsTr("Botões de ajuda")
            detail: qsTr("O ? no Stage, na timeline, nos pincéis e nas camadas, com uma explicação curta de cada área.")
            checked: Access.helpButtons
            onToggled: (on) => Access.helpButtons = on
        }
        OptionRow {
            objectName: "confirmDeletesSwitch"
            title: qsTr("Confirmar antes de excluir")
            detail: qsTr("Pergunta antes de excluir quadros, camadas e desenhos. Sem isto, Desfazer traz tudo de volta.")
            checked: Access.confirmDeletes
            onToggled: (on) => Access.confirmDeletes = on
        }
    }
    FlipButton {
        visible: root.section === "apoio"
        objectName: "accessDefaults"
        implicitHeight: Math.round(44 * Access.targetScale)
        icon: "restore"
        iconSize: 20
        enabled: Access.customized
        text: qsTr("Voltar tudo ao padrão")
        hint: qsTr("Desfaz as escolhas de todas as seções de Acessibilidade.")
        onClicked: Access.restoreDefaults()
    }
}
