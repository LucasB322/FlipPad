# Ateliê de papel 3D (dez/2026, experimental)

Reformulação da interface a partir dos quatro vídeos de referência (caderno de capa escura, estrela de origami, folhas
que viram, sol de tiras de papel e confete). O pedido: uma interface papercraft **3D de verdade** — papel recortado com
espessura, peças que se movem como objetos físicos, janelas que se pegam com a mão — sem trocar ferramentas funcionais
por decoração e sem tirar espaço da área de desenho.

## Como ficou

| Parte | Onde | O que faz |
|---|---|---|
| Material 3D | `PaperCard` (`thickness`, `press`, `highlight`), `PaperShadow` | placa de papelão com espessura, luz na borda de cima e sombra; a face afunda ao tocar |
| Botão físico | `FlipButton.qml` | espessura proporcional ao botão; a face (com ícone e texto) desce ao apertar e volta com quique |
| Janelas de papel | `PaperWindow.qml` | aba para mover, canto dobrado para redimensionar, pilha, recolher em aba, fixar |
| Abas recolhidas | `PaperTray.qml` | as janelas recolhidas, presas na borda do divisor (na tela limpa, acima da barra) |
| Organização | `WorkspaceLayout` (C++) | lugar e tamanho (frações do espaço livre), pilha, abas, fixadas, ferramentas soltas, modos |
| Modos | `ModeMenu.qml` + `WorkspaceLayout` | Completo, Desenho, Animação, Tela limpa; cada modo lembra a própria timeline |
| Timeline recolhível | `StageController` (`timelineCollapsed`, `releaseCollapses`), `StageDivider.qml` | recolhe inteira e volta na mesma altura |
| Tela limpa | `CleanPuck.qml` | o disco de papel com as ferramentas (desdobra as peças só quando precisa) |
| Bibliotecas | `BrushLibraryPanel.qml` | categorias como abas com identidade (cor e ícone), cartões de papelão, escolher devolve ao desenho |
| Abertura | `brand/SplashScenes.*` | quatro estilos em papel (Brilho = o vídeo de referência, Folheando, Capa, Dobradura), escolhidos em Ajustes |
| Caderno da timeline | `PaperNotebook` (C++) | folhas empilhadas com fibras e a espiral de arame (aço ou cobre) |

## Decisões

- **Os painéis não foram reescritos.** `PaperWindow` só cuida de geometria, visibilidade, pilha e movimento do painel
  (que perde as âncoras); as peças da janela (aba, canto, sombra) são filhas do painel. Os nomes (`objectName`) e o
  conteúdo de cada painel continuam iguais — os testes antigos continuam valendo.
- **As contas ficam em C++** (`WorkspaceLayout`): onde a janela abre, como ela cabe numa tela de outro tamanho, a pilha e
  as abas são testadas sem QML (`tst_workspace`). O QML só chama.
- **Geometria em frações do espaço livre**: uma janela encostada à direita continua à direita no celular deitado ou num
  monitor grande; nunca sai da área nem sobe na barra de cima (a aba precisa de lugar).
- **Movimento sempre para dentro da tela**: as janelas desdobram e fecham girando em perspectiva na dobra de cima (ou na
  do lado, as gavetas), e o Qt projeta o giro de modo que a parte solta se AFASTA (fica menor). Nada passa da borda da
  janela durante o movimento (o teste de 5 tamanhos confere no meio de uma abertura e fechamento).
- **Só transformações animam**: escala, giro, translação e opacidade (GPU). O papel (textura, espessura, sombra macia) é
  pintado uma vez por tamanho; a sombra macia da janela erguida não muda de tamanho, só de lugar e opacidade.
- **Trocar de modo nunca perde trabalho**: o modo só mexe na timeline (altura e recolhida), nas camadas (Desenho fecha)
  e na tela cheia (Tela limpa). Quadro, camada, ferramenta e vista ficam (teste).
- **Comportamentos que mudaram de propósito** (os testes foram atualizados):
  - arrastar o divisor além do fim da timeline agora a recolhe (antes parava no mínimo); enquanto se arrasta, ela fica
    no mínimo e a aba avisa "Solte para recolher";
  - escolher um pincel dobra a biblioteca (volta ao desenho), a não ser que ela esteja fixada pelo alfinete da aba.
- **A abertura continua terminando na logo oficial**: a espessura do caderno e o sol de tiras somem antes do último
  quadro, e a sombra volta ao lugar de repouso (`tst_brand` compara peça por peça).

## Custo na abertura do app (medido aqui)

As peças novas deixam a interface maior para montar. Para não pesar na abertura (o problema do Android), a aba, o canto
dobrado e a sombra de cada janela só são criados quando ela abre pela primeira vez, e o menu do Ateliê e o disco da tela
limpa só quando usados. Tempo de montagem da interface (`montagem:` no registro da abertura; Release, esta máquina, sem
GPU, 10 aberturas intercaladas de cada versão): antes desta mudança, média 451 ms (377–531); com o ateliê, média 497 ms
(352–626). Sem a montagem sob demanda, numa rodada anterior de 5, tinha ficado em 608 ms. A variação entre aberturas é
grande aqui; num celular os números absolutos serão outros.

## Segunda leva (dez/2026): papel de verdade, menos cartoon

O pedido: seguir de perto as duas imagens de referência (área de trabalho e celular), que são a NOSSA interface
refeita em papel — "menos cartoon e mais paper craft" — e usar o vídeo de referência 1000508599 como abertura, com mais
três no mesmo estilo.

**O material.** Sai o contorno de tinta e o traço tremido (o "cartoon"); entra papel cortado:
- `PaperCard` sem contorno: a borda é a espessura (um tom mais escuro do mesmo papel, com uma linha de corte de 1 px),
  sombra macia em camadas, face com um gradiente leve e fibras, e a luz na borda de cima. Cores escuras ganham só um
  fio de 1 px; papéis coloridos, até 2 px.
- Paleta kraft (`Theme.qml`): fundo de papel kraft com fibras, painéis creme, azul `#4A86C5`, ícones coloridos por
  função (pasta âmbar, salvar azul, grade verde, papel vegetal vermelho, engrenagem azul-acinzentada), como nas imagens.
- Botões (`FlipButton`): papel creme com espessura proporcional; apertar afunda a face (sem o giro de "carimbo");
  ligado = azul-claro com fio azul. O ícone é o desenho limpo (sem a segunda passada de lápis).
- **A timeline é um caderno de espiral** (`PaperNotebook`, C++): folhas empilhadas, a folha de cima com fibras e a
  espiral de arame (aço no computador, cobre no celular, como nas referências) passando por furos. A reprodução fica
  escrita na folha (computador) ou logo acima do caderno (celular).
- O Stage numa moldura de papel kraft com chanfro; o divisor é uma régua de papel com a aba de recolher; a paleta de
  cores é uma pasta kraft com a aba do nome; os cadeados das camadas são botões cor de couro.

![as quatro aberturas](../img/v4-aberturas.jpg)

**As aberturas.** Quatro, todas no acabamento do vídeo (cartão preto quente com luz na borda, folha com fibras, sombras
macias sobre o papel laranja) e todas terminando exatamente na logo oficial:

| Estilo | Entrada | Esperando | Final |
|---|---|---|---|
| **Brilho** (o vídeo; a de fábrica) | o caderno é colocado na mesa, a espiral desce, a estrela brota girando | a estrela balança e flutua; a orelha da folha levanta de vez em quando | a estrela aperta os olhos, o canto da folha ENROLA (o verso aparece), tiras de papel estouram por trás do caderno, estrelinhas voam e a estrela brilha (cunhas, agulhas de luz e brilhinhos) |
| **Folheando** | o caderno cai inclinado; duas folhas viram (folheada); a estrela brota | flipbook: uma folha vira por vez e a estrela pula de folha em folha | a última folha termina de virar, a estrela pula, confete |
| **Capa** | o caderno chega fechado, com capa de cartão preto, e a capa vira | a estrela respira e dá um pulinho de vez em quando | a estrela dá um giro no ar e aterrissa; tiras e confete |
| **Dobradura** | triângulos de papel giram em 3D e montam a estrela | a estrela gira em 3D (de lado fica fina; de costas, sem rosto) | dois giros no ar, aterrissa; tiras e triângulos de papel |

Ajustes > "Animação de abertura" escolhe o estilo ou **Alternar** (cada abertura usa a seguinte à da última vez); "Ver"
mostra a abertura escolhida e volta para onde estava. A logo da abertura mantém o contorno da estrela (a identidade da
logo não muda); no vídeo, a estrela não tem contorno.

**Decisões e custos (medidos aqui):**
- As peças continuam sendo pintadas UMA vez e só movidas (GPU). O acabamento de papel (fibras, cartão, sombra macia)
  é feito nessa pintura única: todas as 41 peças levam 47,5 ms num layout de celular 390×844 com densidade 3 (antes, 36
  peças em 19,6 ms); as quatro peças do primeiro quadro, 12,1 ms (antes 5,5 ms). Medido nesta máquina (Release), peça
  por peça; num celular será mais. As sombras largas são calculadas em meia resolução.
- O último quadro é a logo oficial com as sombras macias do papel: 2,0% dos pixels da logo diferem mais que 90 (soma
  RGB) da logo plana; o teste continua exigindo menos de 4% em cada estilo.
- Peças novas: a orelha da folha (separada da folha, para levantar e enrolar), o canto enrolando (o verso da folha), o
  verso da estrela, a agulha de luz, o brilhinho de quatro pontas e as tiras de papel em cunha.

## Atalhos

- Ctrl+1 Completo · Ctrl+2 Desenho · Ctrl+3 Animação · Ctrl+4 Tela limpa · Ctrl+J abre/recolhe a timeline.
- Android: "voltar" fecha o menu do Ateliê antes de qualquer outra coisa.

## O que foi testado aqui e o que não foi

Testado nesta máquina (Ubuntu 24.04, Qt 6.4.2, sem GPU, toque simulado pelo Qt): ver "O que foi testado" nas notas de
lançamento e o relatório da entrega. **Não** testado: dedo de verdade num celular ou tablet (arrastar janelas, o canto e
a aba da timeline), fluidez numa GPU de celular, leitores de tela com as peças novas, e o Qt 6.5.3 do Android/Windows/iOS
(o CI do repositório compila e roda os testes nessas plataformas).
