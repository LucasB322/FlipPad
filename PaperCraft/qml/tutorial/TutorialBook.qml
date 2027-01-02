import QtQuick

// O TEXTO DO TUTORIAL: seis módulos com os seus capítulos, as lições no editor e a ajuda curta de cada área. Só ensina o que existe:
// ao mudar um recurso, mude aqui também. Cada capítulo tem 2 ou 3 partes curtas (uma por folha) e uma demonstração (`scene`, em
// TutorialScene.qml). Os ids são gravados no progresso: não mudam.
QtObject {
    id: book
    readonly property var modules: [
        { id: "passos", title: qsTr("Primeiros passos"), art: ":/arte/passos.svg", text: qsTr("O que é o FlipPad e como começar um projeto."), chapters: [
            { id: "conhecendo", title: qsTr("Conhecendo o FlipPad"), scene: "flipbook", parts: [
                qsTr("O FlipPad é um caderno de animação. Você desenha uma folha depois da outra e, quando elas passam depressa, o desenho se mexe."),
                qsTr("O Teatro é a estante dos seus projetos. O editor é a mesa de trabalho: o Stage para desenhar, as ferramentas, as camadas e a timeline.") ] },
            { id: "criar", title: qsTr("Criar um projeto"), scene: "novo", parts: [
                qsTr("No Teatro, toque em Criar Novo. Primeiro escolha o formato da tela; depois, o nome, a resolução, os quadros por segundo e o fundo."),
                qsTr("Toque em Criar e o projeto abre no editor, com quatro camadas prontas. O nome pode ser mudado mais tarde, no Teatro.") ] },
            { id: "formatos", title: qsTr("Formatos e proporções"), scene: "formatos", parts: [
                qsTr("Deitado (16:9) é o formato da TV e da maioria dos vídeos. Em pé (9:16) enche a tela do celular. O quadrado (1:1) serve para redes sociais, e o ultralargo tem jeito de cinema."),
                qsTr("Resoluções maiores mostram mais detalhe e pesam mais. HD é um bom começo."),
                qsTr("Escolha com calma: a proporção de um projeto não muda depois. O tamanho do arquivo final, sim, na hora de exportar.") ] },
            { id: "organizar", title: qsTr("Salvar, abrir e organizar"), scene: "teatro", parts: [
                qsTr("O FlipPad salva sozinho enquanto você trabalha e sempre que você volta ao Teatro. Para salvar na hora, use o botão Salvar ou Ctrl + S."),
                qsTr("No Teatro, toque num caderninho para abrir o projeto. Nos três pontos dele você renomeia, duplica, põe numa pasta ou exclui; a estrela marca os favoritos."),
                qsTr("O que você exclui vai para a Lixeira do Teatro e pode voltar. Só some de vez se você apagar lá.") ] }
        ] },
        { id: "editor", title: qsTr("Conhecendo o editor"), art: ":/arte/editor.svg", text: qsTr("O Stage, as margens e os painéis em volta."), chapters: [
            { id: "stage", title: qsTr("Como funciona o Stage"), scene: "stage", lesson: "primeira", parts: [
                qsTr("O Stage é o quadro no meio da tela. O que está dentro dele é o que aparece na sua animação."),
                qsTr("Para ver de perto, use a roda do mouse ou dois dedos. A ferramenta Mão arrasta a vista, e a tecla 0 mostra o quadro inteiro de novo.") ] },
            { id: "backstage", title: qsTr("Stage e Backstage"), scene: "backstage", parts: [
                qsTr("Em volta do quadro existe uma margem: o Backstage. Ali você guarda pedaços de desenho ou deixa um personagem esperando para entrar em cena."),
                qsTr("O que fica no Backstage é salvo no projeto, mas não sai no arquivo exportado. O tamanho dessa margem está em Configurações, Preferências gerais.") ] },
            { id: "desenhar", title: qsTr("Desenhar no quadro"), scene: "traco", lesson: "primeira", parts: [
                qsTr("Escolha Pintar e desenhe com o mouse, o dedo ou a caneta. Com uma caneta sensível, a pressão muda o traço."),
                qsTr("Desfazer (Ctrl + Z) volta um passo e Refazer avança. A borracha apaga só na camada atual."),
                qsTr("Se nada aparecer, olhe o aviso no Stage: a camada pode estar oculta ou bloqueada.") ] },
            { id: "paineis", title: qsTr("Organizar os painéis"), scene: "paineis", parts: [
                qsTr("As janelas têm uma aba em cima: puxe por ela para mover. A alça do canto muda o tamanho."),
                qsTr("Arraste a divisa entre o Stage e a timeline para dar mais lugar a um dos dois."),
                qsTr("No botão Ateliê há quatro arrumações prontas: Completo, Desenho, Animação e Tela limpa.") ] },
            { id: "ocultar", title: qsTr("Esconder e reabrir"), scene: "recolher", parts: [
                qsTr("Dois toques na aba de uma janela a recolhem numa fichinha. Um toque na fichinha abre a janela de novo."),
                qsTr("O botão Camadas mostra e esconde as camadas, e Ctrl + J guarda e abre a timeline."),
                qsTr("Perdeu alguma coisa? Ateliê, Restaurar organização: tudo volta ao lugar de fábrica.") ] }
        ] },
        { id: "desenho", title: qsTr("Desenho e Brushes"), art: ":/arte/desenho.svg", text: qsTr("Pincéis, cores, camadas e os materiais de papel."), chapters: [
            { id: "brush", title: qsTr("Escolher um brush"), scene: "brushes", lesson: "primeira", parts: [
                qsTr("Toque no pincel, ao lado das ferramentas, para abrir a biblioteca. Os brushes ficam em categorias, cada um com uma amostra do traço."),
                qsTr("A busca acha pelo nome ou pelo uso, e a estrela guarda o brush nos Favoritos.") ] },
            { id: "tamanho", title: qsTr("Tamanho e opacidade"), scene: "tamanho", parts: [
                qsTr("Os dois controles do pincel mudam o tamanho e a opacidade. No teclado, [ diminui e ] aumenta o tamanho."),
                qsTr("Com opacidade baixa, o que está embaixo aparece através da tinta. Passar outro traço por cima escurece; o mesmo traço, não.") ] },
            { id: "cores", title: qsTr("Usar as cores"), scene: "cores", parts: [
                qsTr("Toque na cor atual para abrir a roda de cores. As últimas cores usadas ficam guardadas ali, e as paletas reúnem as que você escolher."),
                qsTr("O conta-gotas pega uma cor do desenho. O balde preenche uma área fechada; arrastar uma cor até o desenho faz o mesmo.") ] },
            { id: "camadas", title: qsTr("Trabalhar com camadas"), scene: "camadas", lesson: "paisagem", parts: [
                qsTr("Camadas são folhas transparentes empilhadas. Desenhar numa não mexe nas outras: o cenário fica embaixo e o personagem, em cima."),
                qsTr("O olho mostra e esconde, o cadeado protege, e as setas mudam a ordem. Cada camada tem a sua opacidade."),
                qsTr("Um projeto novo já vem com quatro: Fundo, Cenário, Personagem e Efeitos.") ] },
            { id: "papercraft", title: qsTr("Os brushes Papercraft"), scene: "papercraft", lesson: "papel", parts: [
                qsTr("Na biblioteca, abra a categoria Papercraft. Cada brush é um material de verdade: tem fibras, borda, espessura e sombra."),
                qsTr("Nos controles do brush você muda a textura, as fibras, o relevo, a sombra e a borda. A cor escolhida tinge o papel."),
                qsTr("Com o brush Recorte, desenhe só o contorno: a forma fechada vira uma peça recortada.") ] },
            { id: "materiais", title: qsTr("Papel, papelão, cartolina e papel amassado"), scene: "materiais", lesson: "papel", parts: [
                qsTr("Cartolina tem corte limpo e espessura à vista. Papelão mostra a onda na lateral. Papel rasgado deixa o miolo claro na borda, e papel amassado traz as dobras."),
                qsTr("Para montar uma cena de recortes, ponha cada peça numa camada. As de cima parecem mais altas, porque cada peça tem a sua sombra."),
                qsTr("Materiais parecidos com cores vizinhas dão unidade; uma peça em papel liso no meio de papelão chama o olhar.") ] }
        ] },
        { id: "animacao", title: qsTr("Animação"), art: ":/arte/animacao.svg", text: qsTr("Quadros, velocidade, timeline e Onion Skin."), chapters: [
            { id: "quadros", title: qsTr("Criar quadros"), scene: "quadros", lesson: "primeira", parts: [
                qsTr("O botão + da timeline põe um quadro vazio depois do atual. No teclado, é a tecla N."),
                qsTr("Na timeline, cada coluna é um quadro e cada linha é uma camada. Uma célula com desenho aparece marcada.") ] },
            { id: "duplicar", title: qsTr("Duplicar e excluir quadros"), scene: "duplicar", parts: [
                qsTr("Duplicar (Ctrl + D) copia o quadro com tudo o que ele tem. É o melhor começo para mudar só um pouco e manter o cenário."),
                qsTr("Excluir (Delete) tira os quadros escolhidos, e Desfazer traz de volta."),
                qsTr("Para escolher vários, toque num quadro e, com Shift, em outro; ou arraste sobre a régua.") ] },
            { id: "velocidade", title: qsTr("Velocidade e FPS"), scene: "fps", parts: [
                qsTr("FPS é quantos quadros passam por segundo. Com 12, o movimento tem jeito de desenho feito à mão; com 24, fica liso como no cinema."),
                qsTr("Para um desenho durar mais, aumente a duração dele com + e -. Uma pausa bem colocada vale mais do que muitos quadros.") ] },
            { id: "timeline", title: qsTr("Usar a timeline"), scene: "timeline", parts: [
                qsTr("Leia da esquerda para a direita. O marcador mostra em que quadro você está, e um toque leva até outro."),
                qsTr("Com vários quadros escolhidos, dá para copiar, colar, mover e espelhar o trecho inteiro, só nesta camada ou em todas."),
                qsTr("A lupa da timeline muda o zoom e a altura das linhas.") ] },
            { id: "onion", title: qsTr("Usar o Onion Skin"), scene: "onion", lesson: "primeira", parts: [
                qsTr("O Onion Skin mostra os quadros vizinhos por baixo do atual, transparentes como papel vegetal: os de antes numa cor, os de depois em outra."),
                qsTr("No painel Onion você escolhe quantos quadros aparecem de cada lado, a opacidade e se eles ganham cor.") ] },
            { id: "movimentos", title: qsTr("Camadas e movimentos"), scene: "movimentos", parts: [
                qsTr("Anime uma coisa por camada: o corpo numa, o braço em outra. Assim você refaz um movimento sem redesenhar o resto."),
                qsTr("Desenhe o cenário primeiro e duplique o quadro: o cenário vai junto, e você muda só o personagem."),
                qsTr("Comece pelas poses principais e depois desenhe as que ficam no meio.") ] },
            { id: "tocar", title: qsTr("Ver a animação"), scene: "flipbook", lesson: "primeira", parts: [
                qsTr("Espaço toca e pausa. O botão ao lado escolhe entre tocar uma vez, repetir ou ir e voltar."),
                qsTr("O modo Flipbook (tecla F) mostra só o desenho, na tela toda.") ] }
        ] },
        { id: "midia", title: qsTr("Áudio e mídia"), art: ":/arte/midia.svg", text: qsTr("Sons, músicas, imagens e vídeos."), chapters: [
            { id: "importarsom", title: qsTr("Importar sons"), scene: "som", parts: [
                qsTr("Toque em Adicionar e escolha Áudio: a Área de Áudio abre. Importar áudio põe um arquivo a partir da agulha."),
                qsTr("Também dá para gravar a sua voz ali mesmo, com o microfone.") ] },
            { id: "biblioteca", title: qsTr("A biblioteca de sons"), scene: "albums", parts: [
                qsTr("Os Albums guardam sons para usar em qualquer projeto, e já vêm com alguns do FlipPad."),
                qsTr("Toque num som para escutar e no + para pô-lo na agulha. Os seus arquivos também podem ir para lá.") ] },
            { id: "musicas", title: qsTr("Músicas e efeitos sonoros"), scene: "som", parts: [
                qsTr("Cada som vira um clipe numa faixa. Deixe a música numa e os efeitos em outra: fica fácil acertar o volume de cada uma."),
                qsTr("Arraste a borda do clipe para aparar. O fade suaviza a entrada e a saída, e a linha de volume muda o som no meio do clipe.") ] },
            { id: "referencia", title: qsTr("Imagens e vídeos de referência"), scene: "midia", parts: [
                qsTr("Em Adicionar, uma imagem, um GIF ou um vídeo vira uma camada própria. Diminua a opacidade dela e desenhe por cima, em outra camada."),
                qsTr("Num vídeo, Preparar rotoscopia já deixa tudo pronto: o vídeo claro e bloqueado, com uma camada de desenho nova em cima."),
                qsTr("Mostrar vídeo depende do aparelho. Se ele não puder, o FlipPad avisa e guarda o arquivo no projeto.") ] },
            { id: "organizarmidia", title: qsTr("Organizar na timeline"), scene: "faixas", parts: [
                qsTr("Cada tipo tem uma cor na timeline: desenho, imagem, vídeo e áudio. As faixas de áudio ficam embaixo das camadas."),
                qsTr("Imagens e vídeos começam no quadro que você escolher. A ordem das camadas diz o que fica na frente.") ] }
        ] },
        { id: "avancado", title: qsTr("Recursos avançados"), art: ":/arte/avancado.svg", text: qsTr("Efeitos, transformação e exportação."), chapters: [
            { id: "vfx", title: qsTr("Usar os VFX"), scene: "vfx", lesson: "efeitos", parts: [
                qsTr("O botão Filtros e efeitos abre os VFX, em quatro grupos: Imagem, Artísticos, Animados e Linha viva."),
                qsTr("Na camada, um efeito não altera o desenho: você ajusta, desliga ou tira quando quiser. Na seleção, ele é aplicado ao desenho.") ] },
            { id: "transformar", title: qsTr("Transformar"), scene: "transformar", lesson: "efeitos", parts: [
                qsTr("Marque uma parte com o laço, o retângulo, a elipse ou a seleção automática. Sem marcar nada, vale o desenho inteiro da camada."),
                qsTr("Em Transformar, arraste para mover e use as alças para girar e mudar o tamanho. As setas do teclado movem um pixel por vez."),
                qsTr("Confirme com o visto ou Enter. Esc deixa tudo como estava.") ] },
            { id: "chaves", title: qsTr("Efeitos que mudam no tempo"), scene: "chaves", parts: [
                qsTr("Um efeito da camada pode ter chaves. Grave uma chave num quadro, vá para outro e mude os valores: entre elas, o efeito muda sozinho."),
                qsTr("Linha viva faz o traço tremer de leve, como nos desenhos feitos à mão, sem redesenhar.") ] },
            { id: "exportar", title: qsTr("Exportar uma animação"), scene: "exportar", parts: [
                qsTr("Em Exportar, escolha vídeo, GIF, o quadro atual ou a sequência de imagens. A prévia ao lado mostra como vai ficar."),
                qsTr("Escolha a resolução e o nome. O destino do arquivo aparece embaixo, antes de você confirmar."),
                qsTr("Vídeo e GIF levam alguns segundos; dá para cancelar sem estragar nada.") ] },
            { id: "espaco", title: qsTr("Configurar o espaço de trabalho"), scene: "modos", parts: [
                qsTr("Pelo Ateliê, as ferramentas, o pincel e as camadas viram janelas soltas, e tudo volta a encaixar."),
                qsTr("Em Configurações, Preferências gerais, você troca os atalhos e os gestos. Quem desenha com a mão esquerda passa as ferramentas para o outro lado.") ] }
        ] }
    ]

    // As LIÇÕES no editor. Cada passo aponta um controle (`target`, o objectName dele; o primeiro que estiver à vista) e diz o que
    // fazer; `done` é o que o guia observa para dar o passo por feito (LessonCoach.qml). Avançar nunca depende disso.
    readonly property var lessons: [
        { id: "primeira", title: qsTr("Sua primeira animação"), text: qsTr("Do primeiro traço até tocar e salvar."), scene: "vazio", steps: [
            { target: ["brushButton"], done: "pencil", text: qsTr("Aqui ficam as ferramentas de desenho. Toque em Pintar para pegar o pincel.") },
            { target: ["presetButton", "brushPanel"], done: "brush", text: qsTr("Toque no pincel para abrir a biblioteca e escolha um brush de que você goste.") },
            { target: ["stageCanvas"], done: "stroke", text: qsTr("Agora desenhe uma bolinha no Stage. Este é o seu primeiro quadro.") },
            { target: ["addFrameButton"], done: "frame", text: qsTr("Toque no + da timeline para criar outro quadro. Ele vem vazio, logo depois do primeiro.") },
            { target: ["onionButton", "onionSettingsButton"], done: "onion", draw: true, text: qsTr("Ligue o Onion Skin: o quadro anterior aparece por baixo, transparente. Desenhe a bolinha de novo, um pouco mais para o lado.") },
            { target: ["playButton"], done: "play", text: qsTr("Toque para ver a sua animação. Quer mais movimento? Crie outros quadros e toque de novo.") },
            { target: ["saveButton"], done: "save", text: qsTr("Salve com este botão. O FlipPad também salva sozinho de tempos em tempos.") }
        ] },
        { id: "papel", title: qsTr("Desenhar com papel"), text: qsTr("Uma cena de recortes com os brushes Papercraft."), scene: "vazio", steps: [
            { target: ["presetButton", "brushPanel"], done: "library", text: qsTr("Abra a biblioteca de pincéis.") },
            { target: ["category_Papercraft", "brushLibraryPanel"], done: "papercraft", text: qsTr("Escolha a categoria Papercraft e toque em Cartolina ou em Papelão.") },
            { target: ["stageCanvas"], done: "stroke", text: qsTr("Faça um traço largo no Stage. Veja a borda, a espessura e a sombra do papel.") },
            { target: ["brushLibraryPanel", "presetButton"], done: "cutout", text: qsTr("Agora pegue o brush Recorte, na mesma categoria.") },
            { target: ["stageCanvas"], done: "stroke", text: qsTr("Desenhe só o contorno de uma forma e feche a volta: ela vira uma peça recortada.") },
            { target: ["currentColor", "brushPanel"], done: "color", draw: true, text: qsTr("Mude a cor e faça outra peça por cima. A cor tinge o papel.") }
        ] },
        { id: "paisagem", title: qsTr("Camadas na prática"), text: qsTr("Desenhar atrás, esconder e mudar a ordem."), scene: "paisagem", steps: [
            { target: ["sideLayers", "overlayLayers", "layersButton"], done: "layers", text: qsTr("Esta cena tem o cenário numa camada e a bola em outra. Se a lista de camadas estiver fechada, abra-a neste botão.") },
            { target: ["sideLayers", "overlayLayers"], done: "layer", text: qsTr("Toque na camada Cenário: agora é nela que você desenha.") },
            { target: ["stageCanvas"], done: "stroke", text: qsTr("Desenhe uma nuvem ou uma árvore. Ela fica atrás da bola, mesmo passando por cima dela.") },
            { target: ["sideLayers", "overlayLayers"], done: "hidden", text: qsTr("Toque no olho da camada Personagem para escondê-la, e de novo para mostrar.") },
            { target: ["addLayerButton", "sideLayers", "overlayLayers"], done: "newlayer", text: qsTr("Crie uma camada nova. As setas mudam o lugar dela na pilha.") }
        ] },
        { id: "efeitos", title: qsTr("Transformar e aplicar um efeito"), text: qsTr("Mover, girar e dar brilho à bola."), scene: "paisagem", steps: [
            { target: ["transformToolButton"], done: "transform", text: qsTr("Toque em Transformar: a bola ganha alças em volta.") },
            { target: ["stageCanvas"], done: "moved", text: qsTr("Arraste a bola para outro lugar e puxe uma alça do canto para mudar o tamanho.") },
            { target: ["transformConfirmButton", "stageCanvas"], done: "confirmed", text: qsTr("Confirme com o visto. Se não gostar, o X deixa tudo como estava.") },
            { target: ["filtersButton"], done: "filters", text: qsTr("Abra os Filtros e efeitos.") },
            { target: ["filterPanel"], done: "effect", text: qsTr("Em Artísticos, escolha Contorno ou Brilho e aplique na camada. O desenho não muda: o efeito pode ser desligado depois.") }
        ] }
    ]

    // A AJUDA curta de cada área (o botão "?"): o essencial e o capítulo que explica com calma.
    readonly property var help: ({
        "stage": { title: qsTr("O Stage"), chapter: "stage", text: qsTr("É o quadro onde você desenha. A margem em volta, o Backstage, não sai no arquivo final."),
                   tips: [qsTr("Dois dedos ou a roda do mouse: zoom."), qsTr("Tecla 0: o quadro inteiro."), qsTr("Tecla F2: descreve o desenho em palavras.")] },
        "timeline": { title: qsTr("A timeline"), chapter: "timeline", text: qsTr("Cada coluna é um quadro, cada linha é uma camada. Toque para ir a um quadro; o + cria outro."),
                      tips: [qsTr("Espaço: tocar e pausar."), qsTr("Setas: quadro anterior e próximo."), qsTr("+ e -: quanto o quadro dura.")] },
        "brushes": { title: qsTr("Os brushes"), chapter: "brush", text: qsTr("Escolha um pincel pela amostra do traço. Tamanho e opacidade ficam nos controles ao lado."),
                     tips: [qsTr("A estrela guarda nos Favoritos."), qsTr("Papercraft: papel e papelão com volume."), qsTr("[ e ]: tamanho do pincel.")] },
        "layers": { title: qsTr("As camadas"), chapter: "camadas", text: qsTr("Folhas transparentes empilhadas: a de cima cobre a de baixo. Você desenha sempre na que está escolhida."),
                    tips: [qsTr("Olho: mostrar e esconder."), qsTr("Cadeado: proteger."), qsTr("Setas: mudar a ordem.")] },
        "onion": { title: qsTr("O Onion Skin"), chapter: "onion", text: qsTr("Mostra os quadros vizinhos por baixo do atual, para você acertar o movimento. Não aparece quando a animação toca nem no arquivo final."),
                   tips: [qsTr("Anteriores e seguintes: quantos quadros aparecem."), qsTr("Colorir: uma cor para antes, outra para depois.")] },
        "audio": { title: qsTr("A Área de Áudio"), chapter: "musicas", text: qsTr("Os sons ficam em faixas, alinhados com os quadros. A agulha diz onde o próximo som entra."),
                   tips: [qsTr("Albums: sons para usar em qualquer projeto."), qsTr("Borda do clipe: aparar.")] },
        "effects": { title: qsTr("Os efeitos"), chapter: "vfx", text: qsTr("Na camada, o efeito não altera o desenho e pode ser desligado depois. Na seleção, ele é aplicado de vez."),
                     tips: [qsTr("Chaves: o efeito muda ao longo dos quadros.")] }
    })

    function moduleOf(chapterId) { return book.modules.find((m) => m.chapters.some((c) => c.id === chapterId)) || null }
    function chapter(id) {
        for (const m of book.modules)
            for (const c of m.chapters)
                if (c.id === id)
                    return c
        return null
    }
    function lesson(id) { return book.lessons.find((l) => l.id === id) || null }
    // o capítulo seguinte, na ordem dos módulos ("" = era o último)
    function after(id) {
        const all = []
        for (const m of book.modules)
            for (const c of m.chapters)
                all.push(c.id)
        const i = all.indexOf(id)
        return i >= 0 && i + 1 < all.length ? all[i + 1] : ""
    }
}
