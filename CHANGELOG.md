# Alterações

## PaperCraft 4.2.0 — idiomas, sons, acessibilidade e tutorial (31/12/2026, candidata: não lançada)

Só acréscimos à versão PaperCraft. O desenho do editor, a abertura, as animações, os pincéis e o formato dos projetos não mudaram.

**Configurações.** Uma engrenagem na tela inicial abre um painel de papel com cinco categorias: Idioma, Áudio, Acessibilidade,
Preferências gerais e Tutorial. É o mesmo painel que se abre dentro do editor, no lugar da janela Ajustes: as opções dela continuam,
em Preferências gerais e em Acessibilidade. As escolhas ficam salvas.

**Dez idiomas.** Português (Brasil), inglês, espanhol, francês, alemão, italiano, japonês, coreano, chinês simplificado e russo. A
troca é na hora e vale para tudo o que o aplicativo escreve: telas, avisos, nomes do histórico, tutorial e o que os leitores de tela
dizem. Nomes dados pela pessoa não mudam. Japonês, coreano e chinês usam fontes que vão dentro do programa.
- As traduções foram feitas por IA e ainda não passaram por quem fala cada língua.

**Sons** (`docs/SONS-DO-APLICATIVO.md`). Uma bossa nova original só na folha Criar Novo, com entrada e saída suaves; lápis no papel ao
apertar botões; chocalho depois de uma exclusão confirmada. Música e efeitos têm liga e desliga e volume próprios.

**Acessibilidade** (`docs/ACESSIBILIDADE.md`). Tamanho da interface e do texto, quatro temas (dois de alto contraste), controles
maiores, botões no lugar de arrastar, barra de apoio para uma mão, avisos falados, descrição do quadro em palavras e todos os
controles pelo teclado (desenhar ainda pede mouse, caneta ou dedo).
- Testada com um leitor de tela de verdade só no Linux (Orca). No Windows, no Android e no iPhone, falta testar.
- No tema de sempre, duas cores de texto escureceram um pouco para chegar ao contraste mínimo.

**Tutorial.** Seis módulos ilustrados, opcionais, que lembram onde a pessoa parou. As lições práticas acontecem num projeto à parte, que
some no fim: o projeto da pessoa é salvo e fechado antes, e reaberto depois. Botões "?" explicam cada área do editor.

**Exclusões.** Apagar um pincel ou um arquivo de som, que não têm desfazer, agora sempre pergunta antes. Para quadros, camadas e
desenhos, "Confirmar antes de excluir" é uma opção de Acessibilidade; de fábrica continua como era, com o Desfazer.

**Pacotes.** O Android aceita um identificador definitivo (variável `FLIPPAD_APP_ID` no GitHub); sem ela, continua o de
desenvolvimento.

**No motor**, que as duas versões usam: os textos passaram a poder ser traduzidos. A versão anterior continua só em português.

**Correções depois do primeiro teste no Windows (1/1/2027).**
- Em qualquer idioma que não fosse o português, o programa podia fechar sozinho, por exemplo ao abrir a biblioteca de sons. Os
  arquivos de tradução levavam uma tabela interna às vezes sem marca de fim, e o Qt continuava lendo a memória depois do arquivo.
  Agora são gerados sem essa tabela, e um teste confere os arquivos do pacote. Os textos traduzidos não mudaram.
- Ao abrir outro projeto, a timeline podia continuar com os quadros do projeto anterior. O defeito é antigo e valia para as duas
  versões. Os ajustes do painel de efeitos tinham o mesmo risco e receberam o mesmo cuidado.
- "Lendo…", no cartão de um projeto que ainda está carregando, aparecia em português em todos os idiomas.
- Ao fechar as Configurações ou a janela de exportação, um toque dado logo em seguida se perdia: o fundo escuro, ainda sumindo,
  segurava os toques. Agora a tela de trás responde na hora.
- No GitHub, o resumo das falhas agora mostra também quando um teste derruba o programa, e onde.

## PaperCraft 4.1.0 — polimento, abertura 3D e pincéis de papel (30/12/2026, candidata: não lançada)

Refinamento da versão PaperCraft. A organização do editor não mudou.

**Nome.** O nome visível é só **FlipPad** (logo, abertura, Teatro, barra de título, Ajustes, pacotes), nas duas versões. A
estrela e o caderno da logo são os mesmos; saiu o selo "3D". Nomes internos, pastas e identificadores ficaram como estavam.

**Abertura 3D** (`PaperCraft/README.md`). Uma maquete de papelão montada peça por peça, com perspectiva, espessura e sombras
calculadas, que termina virando a logo do Teatro. O carregamento, os avisos de demora e de erro e o toque para pular
continuam. As quatro aberturas anteriores estão em Ajustes.

**Pincéis Papercraft** (`docs/PINCEIS-PAPERCRAFT.md`). Dezesseis pincéis de papel, papelão, cartolina e papel amassado, no
motor de desenho: quadros, camadas, desfazer, borracha, seleção, onion skin e exportação. Categoria própria, prévia, descrição e só os
ajustes de cada material. Materiais novos entram com uma ficha, sem mexer no motor.
- Projetos com peças de papel são gravados no formato **v7**; os outros continuam no v6 (`docs/COMPATIBILIDADE-DE-PROJETOS.md`).
- A miniatura do quadro sai do desenho pronto, em vez de refazer todos os traços a cada vez. Vale também para os pincéis de
  carimbo que já existiam.

**Onion Skin.** O painel do Onion Skin e o da Vista eram filhos da timeline e cresciam por cima da divisa, que pertence ao
editor e era desenhada depois: a barra ficava na frente deles e pegava os toques. Agora são painéis do editor, numa camada
acima da divisa, com a base encostada nela. Eles acompanham a divisa ao arrastar, recolher e abrir a timeline, e cabem na
janela em qualquer tamanho (no celular deitado, numa disposição mais larga e baixa). O Onion Skin ganhou um botão de fechar;
a Vista fecha com a timeline recolhida, porque aí não há o que ajustar.

**Celular deitado.** Com menos de 800 px de largura e pouca altura, o editor usava a disposição de celular em pé e a divisa
passava por cima das ferramentas. Agora usa a mesma disposição das janelas deitadas maiores.

**Planos pagos.** Revisão do que existe (nada) e do que falta: `docs/ASSINATURAS.md`.

## V.4 — Mega Update (4.0.0, versão candidata: não lançada)

Plano, decisões e estado de cada parte: `docs/v4/00-plano.md`. Notas de lançamento, o que foi e o que não foi testado e
as pendências para publicar: `docs/v4/NOTAS-DE-LANCAMENTO.md`.

### Protótipo 3D do editor: papercraft com volume de verdade (dez/2026, para aprovar)
Pedido: "uma interface com aparência de objetos reais de papercraft 3D". Antes de refazer o aplicativo inteiro, uma tela
do editor construída com um sistema de materiais novo (`docs/v4/PROTOTIPO-3D.md`). O editor de verdade NÃO mudou.
- `CraftSlab` (C++): peça física com paredes da frente e da direita (câmera oblíqua), altura e sombra projetada pela
  mesma luz; papelão ondulado (a onda na parede), cartolina, folhas empilhadas e madeira (moldura em meia-esquadria);
  bandeja com fundo rebaixado e paredes de dentro. `CraftIcon` (ícone recortado com espessura), `CraftSpiral` (arame
  redondo pelos furos), `CraftShadow` (sombra de peça levantada, movida na GPU), `Craft` (curvas de movimento).
- `CraftBox`, `CraftButton` (afunda de verdade) e `CraftLift` (levanta grupos grandes sem repintar), em QML.
- `Prototipo3D.qml`: a composição das referências (computador e celular em pé) com uma demonstração de 15,6 s — peças
  pousando, botões afundando, ferramenta subindo do estojo, gaveta deslizando, janela dobrando em perspectiva, cartão
  levantando, folha do caderno virando, quadro atual andando, caderno deitando e voltando.
- Ajustes > "Ver o protótipo 3D do editor" abre o protótipo no aplicativo (e o X volta); `flippad_prototipo` grava
  quadros e vídeo. Teste novo em `tst_ui` (abre pelos Ajustes, passa pelos trechos da demonstração sem avisos do QML e
  fecha).

### Papel de verdade (as imagens de referência) e quatro aberturas (dez/2026, segunda leva)
O pedido: seguir de perto as duas imagens de referência (computador e celular) — "menos cartoon e mais paper craft" —
e usar o vídeo de referência como abertura, com mais três no mesmo estilo. Detalhes: `docs/v4/ATELIE-DE-PAPEL.md`.
- **Material**: sem contorno de tinta e sem traço tremido. Cada peça é papel cortado: a borda é a espessura (um tom mais
  escuro do mesmo papel), sombra macia, luz na borda de cima e fibras. Fundo de papel kraft, painéis creme, azul nos
  destaques e ícones coloridos por função (pasta, salvar, grade, papel vegetal, exportar, ajustes), como nas imagens.
- **Timeline num caderno de espiral** (`PaperNotebook`, novo item em C++): folhas empilhadas e a espiral de arame (aço
  no computador, cobre no celular). No computador os controles de reprodução ficam escritos na folha.
- Stage numa moldura de papel kraft chanfrada; régua do divisor e abas de papel; paleta de cores numa pasta kraft com
  a aba do nome (no computador, réguas de tamanho e opacidade mais curtas quando o painel é baixo, para as cores
  aparecerem); cartões das camadas com espessura e cadeados cor de couro; zoom e exposição em encaixes bege.
- Celular em pé: fileira de ferramentas e do pincel mais baixas, a segunda linha da reprodução menor e a timeline um
  pouco mais alta (aparecem duas camadas em vez de uma).
- **Quatro aberturas** em papel, todas terminando na logo oficial (teste em cada estilo): **Brilho** (o vídeo de
  referência, a de fábrica: a estrela balança, a orelha levanta; no final o canto da folha enrola, tiras de papel
  estouram por trás do caderno e a estrela brilha), **Folheando** (flipbook), **Capa** (o caderno chega fechado e a capa
  vira) e **Dobradura** (triângulos de papel montam a estrela, que gira em 3D). Ajustes escolhe o estilo ou
  **Alternar** (um diferente a cada vez); "Ver" mostra a abertura e volta para onde estava.
- O acabamento de papel das peças da abertura é pintado uma vez (as peças continuam só se movendo na GPU): todas as
  peças custam 47,5 ms num layout de celular com densidade 3 (antes 19,6 ms); as do primeiro quadro, 12,1 ms (antes
  5,5 ms). Medido nesta máquina; num celular será mais.
- Correção: uma janela de papel fechada no meio do pouso deixava a sombra "no ar" visível durante a dobra (o teste de 5
  tamanhos pegou a sombra passando da borda da janela).
- Testes novos: `tst_brand` (cada estilo termina na logo; o Brilho segue o vídeo; Folheando é flipbook; Capa chega
  fechada; Dobradura monta a estrela e gira) e `tst_ui` (escolher, alternar e ver a abertura nos Ajustes).

### Ateliê de papel 3D: janelas, modos, timeline recolhível e abertura nova (dez/2026, experimental)
Reformulação ousada da interface a partir dos vídeos de referência (detalhes e decisões: `docs/v4/ATELIE-DE-PAPEL.md`).
Nenhuma ferramenta foi trocada por decoração; os painéis continuam os mesmos por dentro.
- **Material 3D**: botões, painéis, abas e cartões são placas de papelão com ESPESSURA visível (a borda escura embaixo),
  luz na borda de cima e sombra de contato; ao tocar, a face do botão afunda na espessura e volta com um quique (o
  ícone e o texto descem junto); ligado, fica meio afundado. Só transformações animam (GPU); o papel é pintado uma vez.
- **Janelas de papel** (`PaperWindow`): pincéis, cores, ajustes, gestos e atalhos, efeitos (VFX), camadas (tela
  estreita) e mídia viram janelas com uma ABA colada em cima (puxe para mover; dois toques recolhem) e um CANTO DOBRADO
  (puxe para mudar o tamanho, com mínimo). A janela tocada vem para a frente; segurada, ela se ergue (sombra macia e uma
  leve inclinação). Abrir desdobra a folha na dobra de cima (ou gira a gaveta na dobra do lado), em perspectiva e
  sempre para dentro da tela; fechar dobra de volta (≤ 0,19 s). **Recolher** dobra a janela numa aba colorida presa na
  borda do divisor; tocar na aba a traz voando de volta ao mesmo lugar. Lugar e tamanho ficam guardados (em frações do
  espaço livre: a janela continua do mesmo lado em outra tela) e **Restaurar organização** volta tudo ao de fábrica.
- **Modos do ateliê** (botão Ateliê na barra de cima, Ctrl+1…4): **Completo**, **Desenho** (a timeline recolhe na aba e
  as camadas fecham: o Stage cresce), **Animação** (a timeline ganha espaço) e **Tela limpa** (a tela cheia do Stage,
  com as ferramentas num disco de papel que desdobra as peças). Cada modo lembra a própria timeline; trocar de modo não
  mexe no quadro, na camada, na ferramenta nem na vista.
- **Timeline recolhível**: arrastar o divisor além do fim recolhe a timeline inteira (a aba avisa "Solte para
  recolher"); recolhida, sobra a borda da gaveta com a aba "Timeline": tocar ou puxar abre de novo na mesma altura. Uma
  dobra à direita (e Ctrl+J) faz o mesmo. Abrir e recolher animam as alturas; arrastar segue o dedo.
- **Ferramentas e pincel em janelas** (Ateliê > Organização): o painel sai da grade, o Stage fica mais largo e o painel
  vira uma janela de papel; "Encaixar" volta.
- **Bibliotecas como peças de papel**: as categorias de pincéis são abas com cor e ícone próprios (a cor aparece também
  na lombada de cada cartão); cada pincel é um cartão de papelão que afunda ao toque e se ergue escolhido. Escolher um
  pincel dobra a biblioteca e devolve ao desenho, a não ser que ela esteja **fixada** (alfinete na aba).
- **Abertura nova** (os mesmos vídeos): o caderno tem espessura (capa de trás e bordas das folhas) e cai inclinado em
  perspectiva até assentar plano; a sombra cresce conforme ele chega à mesa; os triângulos da estrela giram em 3D
  mostrando o verso; no final, um sol de tiras de papel abre atrás do caderno e o confete gira no ar. O último quadro
  continua sendo a logo oficial (teste).
- Abertura do app: as peças de cada janela (aba, canto, sombra), o menu do Ateliê e o disco da tela limpa só são
  montados quando usados. Montagem da interface, medida aqui (10 aberturas intercaladas): 451 → 497 ms em média.
- Testes novos: `tst_workspace` (lugar, tamanho, pilha, abas, fixar, modos, timeline recolhida, restaurar) e, no
  `tst_ui`, janelas (mover, redimensionar, frente, recolher e desdobrar, restaurar), modos e o disco da tela limpa, a
  biblioteca que dobra ao escolher e as ferramentas em janela. Os testes do divisor e da biblioteca foram atualizados
  para o comportamento novo (arrastar além do fim recolhe; a biblioteca fica aberta só fixada).

### Correção do carregamento no Android e ateliê de papel (dez/2026)
- **Causa do "Montando o ateliê…" sem fim**: a interface (Teatro + editor) monta por trás da abertura num `Loader`
  assíncrono. O Qt 6.5 só monta, enquanto há animação, ~1/3 de um quadro de vsync POR QUADRO DESENHADO (2 ms num
  celular de 120 Hz), e a abertura antiga repintava a tela inteira com QPainter a cada quadro, com a linha principal
  parada durante a sincronização. Num celular, a montagem andava poucos milissegundos por segundo. Agora um
  `IncubationDriver` monta em fatias de tempo em toda volta do laço de eventos (sem depender dos quadros), e a abertura
  nova só move peças já pintadas (GPU). Medido aqui, simulando um aparelho (1 núcleo, escala 2,2, laço com linha de
  desenho, a mesma abertura antiga): a interface ficava pronta 5,5 s depois do primeiro quadro; com o driver, 2,5 s.
- **Falha visível**: se o `Loader` da interface terminar com erro, a abertura mostra um bilhete com o erro, "Tentar de
  novo" e "Copiar registro" (antes ficava em "Montando o ateliê…" para sempre). Demorando mais de 20 s, a abertura avisa.
- **Registro da abertura** (`diagnostico/abertura.txt` na pasta de dados; logcat com `[abertura]`): etapas com tempos,
  erros do QML, a montagem e uma vigia que anota se a linha principal parar de responder. Ajustes > Sobre copia.
- **Sons iniciais em segundo plano**: na primeira vez, a síntese dos 16 sons dos Albums segurava a janela antes de ela
  aparecer (2,7 s nesta máquina); agora roda numa linha separada (os Albums mostram "Preparando os sons iniciais…").
- Achado na investigação: rotinas de desenho do Qt 6.4.2 do Ubuntu deixam os registradores AVX "sujos" e a síntese
  ficava 15× mais lenta na linha principal (1,7 s em vez de 0,1 s no mesmo som, medido); `resetSimdState()` resolve onde
  a conta é pesada (x86 de computador).
- Ícones: as tabelas de caminhos e nomes saíram de dentro de cada botão (centenas de cópias) para uma tabela única em
  C++: a montagem da interface ficou ~11% mais rápida (média de 5 aberturas: 404 → 359 ms).
- **Abertura nova** dos quatro vídeos de referência: capa escura que cai e abre, estrela de triângulos de papel
  (origami), caderno-flipbook durante a espera, final que forma a logo oficial com confete e vira como uma página.
- **Movimento de papel** em toda a interface (`PaperMotion`): painéis, janelas, menus, diálogos e avisos; troca de tela;
  botões (sombra ao apontar, quique ao tocar, "carimbo" ao ligar); camadas e abas da timeline; avisos viram bilhetes;
  "trabalhando" com a estrela pulando (`PaperLoader`). "Reduzir animações" desliga tudo.
- CI: o workflow Pacotes confere os módulos QML dentro do APK; workflow novo **Android (emulador)** abre o APK num
  Android 13 e confere a abertura pelo logcat (capturas de tela no artefato).
- Testes novos: `tst_startup` (a abertura de verdade com `--startup-check`, nos dois laços de desenho; o driver; o
  registro; a vigia; os sons em segundo plano), falha da interface na abertura (`tst_ui`), coreografia e peças da
  abertura (`tst_brand`: o último quadro é a logo oficial).

### Experiência definitiva (Parte 3)
- **Abertura nova** a partir do vídeo de referência (caderno da logo, estrela, confete), com progresso real; o final só
  começa quando o aplicativo está pronto. Substitui as cinco aberturas da V.3.
- **Teatro** sobre papel laranja; projetos como caderninhos de espiral; favorito como adesivo; **Lixeira** (restaurar,
  apagar de vez, esvaziar — com confirmação).
- **Editor**: ferramentas agrupadas (Desenhar, Selecionar, Criar), barra de cima em grupos, tipo da camada e "fx" na
  timeline e no painel de camadas, ajustes avançados do pincel um grupo por vez, espiral da timeline como a da logo.
- **Acessibilidade**: nomes para leitores de tela nos botões só de ícone, contraste AA no botão principal, "Reduzir
  animações" em todas as animações e também nos Ajustes.
- **Ajustes > Sobre**: versão, o que a compilação tem e o inventário de licenças.
- Versão **4.0.0**; formato **v6 congelado** (fixture em `tests/data/v6`).

### Correções (depois da entrega da Parte 3)
- **Painel de efeitos**: com uma fonte mais larga (DejaVu Sans, a do CI do GitHub), o botão "Manter" das chaves ficava
  fora do painel e não dava para tocar (falha do `tst_ui` no CI). As fileiras de botões agora quebram linha, e os botões
  das chaves ficam sempre no mesmo lugar (desabilitados quando não valem), sem pular ao gravar uma chave.
- **Albums**: em vários sons, os botões da linha (favoritar, pôr na timeline, mais) saíam do cartão; a legenda agora
  encolhe com reticências.
- **Área de Áudio** em tela estreita: o botão "mais" de cada faixa ficava cortado.
- Testes de interface: um clique num botão que não está ao alcance (fora da janela ou cortado pelo painel) agora falha
  dizendo onde ele está, em vez de acertar outra coisa; novo teste confere que nenhum botão fica cortado de lado em 5
  tamanhos de janela. Para rodar com a fonte do CI: `tests/fonts/fontconfig-dejavu.conf`.
- `tst_ui` com tempo limite próprio (20 min): com ASan leva ~5,5 min e o workflow Sanitizers cortava em 250 s.

### Formato do projeto
- **Formato v6**: recipiente binário com o projeto em JSON e os arquivos originais (áudio, imagem, vídeo) em blocos
  conferidos por SHA-1. Um arquivo usado várias vezes é guardado uma vez. Projetos v1–v5 abrem como antes; ao salvar por
  cima de um projeto antigo, o original fica guardado em `<arquivo>.v5`.

### Áudio
- **Área de Áudio**: várias faixas (nome, volume, mudo, solo, bloqueio, visibilidade, ordem, grupos) e clipes (mover com
  encaixe no quadro, aparar, dividir na agulha, duplicar, copiar/colar entre projetos, apagar um trecho, agrupar),
  forma de onda, zoom, ganho, fades, keyframes de volume (0–100%) com curvas. Cada edição é um passo do histórico.
- **Albums**: biblioteca de sons fora dos projetos (Sound Effects, Music, Ambience, Foley, Voices, Favoritos e álbuns
  próprios): importar, buscar, ouvir antes, favoritar, ver informações e pôr na timeline. Vem com 16 sons de fábrica
  sintetizados pelo próprio programa.
- Formatos: MP3, MP2, WAV, AIFF e CAF (PCM) decodificados pelo FlipPad em toda plataforma; FLAC, AAC, M4A, AC3 e CAF
  comprimido pelo FFmpeg no computador (no celular, pelo sistema).
- A reprodução e a exportação calculam cada amostra pelo instante absoluto: sem dessincronia em gravações longas.

### Imagens e vídeos
- **Camadas de imagem** (PNG, JPG, WebP e o que o sistema ler): o arquivo original fica no projeto; posição, escala,
  giro, espelho, recorte, opacidade e os quadros em que aparece são ajustes, sempre reversíveis.
- **Camadas de vídeo** (MP4/MOV, no computador): cada quadro do flipbook mostra o quadro do vídeo daquele instante, com
  a rotação de celular aplicada. Importar cria os quadros que faltam e separa o áudio numa faixa, alinhado, num passo
  só. "Preparar rotoscopia" deixa o vídeo a 50% e bloqueado, com uma camada de desenho por cima. No celular, vídeo ainda
  não funciona: a opção aparece apagada, com o motivo.
- O quadro atual exporta também em **WebP** (com transparência e qualidade).
- Painel de camadas: a miniatura cabe na linha em 16:9, 21:9, 1:1 e 9:16 (antes estourava em 1:1 e 9:16) e mostra se a
  camada é imagem ou vídeo.

### Pincéis
- **Motor de pincéis v3**: dispersão, variações (tamanho, opacidade, ângulo), seguir o traço, velocidade, afinar no
  começo e no fim, fluxo, curva de pressão e pressão controlando textura, dispersão e formato. Traços antigos não mudam.
- **Biblioteca nova**: busca (sem acento), prévia do traço em cada pincel, categorias (Principais: Redondo simples, Tinta,
  Carvão, Pastel, Lápis; Formas; Texturas; Natureza; Cenários; Elementos; Linha viva...), coleções próprias, duplicar,
  renomear, restaurar o original, exportar/importar e importar uma ponta PNG.
- **Blob**: pincel de formas preenchidas (silhuetas), com borda dura ou macia.
- **35 pontas originais** de texturas e elementos (folhas, grama, nuvens, estrelas, tijolos, pedras...), desenhadas pelo
  próprio programa.
- **Balde com 3 tipos**: região, fechar falhas (contorno com buracos) e todas as camadas; tolerância e tamanho da falha.
- **Linha viva** (line boil): Linha parada, Feito à mão, Line Boil, Orgânico e Personalizado, com 8 parâmetros e semente
  salva no projeto. Vale para o pincel, para desenhos prontos (seleção ou desenho inteiro, nos quadros escolhidos), para
  a camada inteira e pode virar desenhos editáveis, um por quadro.

### Efeitos
- **24 efeitos** não destrutivos na camada, em 4 grupos: Imagem (cor, contraste, equilíbrio de cor, opacidade, desfoques,
  nitidez, ruído, grão), Artísticos (papel, lápis, aquarela, tinta que escorre, contorno de desenho animado, brilho suave,
  esboço, retícula, grão de filme, deslocamento de cor), Animados (brilho pulsante, ciclo de cor, tremor, piscar) e
  Linha viva na camada.
- **Chaves de animação** em qualquer efeito com valores (linear, suave, manter); ajustar um efeito que já está na camada;
  "Aplicar definitivamente" grava em cada quadro o que se via nele.

### Correções
- Escolher um arquivo no seletor do sistema não fazia nada (o sinal do seletor nunca tinha sido ligado).

## V.3.1 — correções (em andamento)

Detalhes, causas e verificação: `docs/v3/13-correcoes-renderizacao-importacao-interface.md`.

### Correções
- **Rastros e imagens fantasmas** ao dar zoom, mover ou girar a vista, mudar o Backstage, trocar de quadro ou
  redimensionar, com o mouse sobre o desenho. O repinte inteiro virava parcial quando o contorno do pincel pedia um
  repinte no mesmo quadro (o Qt reenvia o hover a cada quadro). Agora o repinte inteiro pede a vista toda.
- **Imagens importadas** voltaram a aparecer no desenho ao colocar e ao confirmar (a mesma causa).
- **MP3** decodificado pelo próprio FlipPad (minimp3, CC0), em segundo plano e igual em toda plataforma. Antes dependia do
  Qt Multimedia, que pode ficar sem decodificador sem avisar: o MP3 ficava "lendo" para sempre (Qt 6.5) ou o programa
  fechava (Qt 6.4). Duração exata (sem o enchimento do codificador).
- **Backend de áudio do Qt conferido** antes do uso: se o plugin preferido não carrega, usa outro que carregue; se nenhum
  carrega, o som fica indisponível com o motivo. FLAC/AAC/M4A nunca mais ficam "lendo" para sempre (prazo de 20 s).
- O autoteste mostra qual backend de áudio carregou no pacote.

## V.3 (em preparação — ainda não lançada)

Situação: compila e passa em todos os testes no Linux. No GitHub, os workflows de Linux e Windows passaram com a V.3
(relato do usuário). No Android o código compila, mas o APK parou no manifesto; a correção está abaixo e falta
reexecutar. iOS ainda sem confirmação.
Detalhes e pendências: `docs/v3/11-fase9-lancamento.md`.

### Novidades
- **Teatro**: a central de projetos que aparece ao abrir o FlipPad — miniaturas do conteúdo real, busca, ordem, recentes,
  favoritos, pastas, renomear, duplicar, mover e excluir com lixeira e desfazer.
- **Criar Novo**: Wide Screen 16:9, Ultrawide 21:9, Social 9:16 e Square 1:1, com resolução, FPS, fundo e quadros iniciais.
- **Cinco aberturas** desenhadas à mão (sorteadas sem repetir), com o progresso real do carregamento.
- **Marca nova** (logo desenhada à mão, ícones para Windows, Linux, Android e iOS) e a interface como um **ateliê**:
  mesa de madeira, painéis de papel, Stage emoldurado, timeline como caderno, paleta de tinta, lápis, borracha e mistura
  ilustrados, instrumentos de tamanho e opacidade.
- **Mão dominante** (ferramentas do lado oposto), painel de camadas com largura ajustável e avisos de "salvo"/"criado".
- **Stage e Backstage**: área de desenho além do quadro, divisor arrastável, timecode, tela cheia.
- **Pintura**: pincéis com formato, pressão, inclinação e estabilização; mistura (smudge); borracha com o formato do
  pincel; biblioteca de pincéis `.flipbrush`; disco cromático, paletas, cores recentes e conta-gotas.
- **Timeline Flipbook**: linhas por camada, exposições (×1, ×2…), seleção de vários quadros, copiar/recortar/colar,
  espelhar, mover; onion skin configurável; One Shot, Loop e Ping Pong.
- **Seleção e transformação**: automática, laço, retângulo, elipse; mover, escalar, girar, espelhar, pivô, alinhar.
- **Filtros**: matiz/saturação/brilho, desfoque, ruído, nitidez, lente; efeitos não destrutivos por camada; máscaras.
- **Gestos**: dois dedos para mover/zoom/girar, toques para desfazer/refazer, rejeição de palma; modo Flipbook em
  tela cheia; atalhos configuráveis.
- **Importação, texto e áudio**: fotos com transparência, GIF animado em quadros, texto com fontes do sistema ou
  importadas (respeitando a licença da fonte), uma faixa de áudio com forma de onda e gravação.
- **Exportação**: vídeo MP4/MOV (H.264, HEVC, ProRes) com áudio, GIF próprio (2–256 cores), sequência de imagens,
  transparência real, prévia fiel antes de exportar.
- **Projetos**: extensão `.flipad`; salvamento automático; o projeto atual é salvo antes de abrir ou criar outro.

### Mudanças
- O antigo painel "Projetos" do editor deu lugar ao Teatro (botão de cortinas ou `Ctrl+O`).
- A janela aceita altura a partir de 360 px (celular deitado).
- Os ajustes de vista da timeline (zoom, ajustar, centralizar, altura das linhas) ficam num único botão.
- Projetos `.flippad.json` abrem normalmente; ao salvar, é criado um `.flipad` e o arquivo antigo fica intacto.

### Correções
- **Android:** o APK da V.3 não era gerado (`androiddeployqt`, código 12). O comentário no topo de
  `android/AndroidManifest.xml` tinha `--`, que o XML não aceita dentro de comentário. O manifesto agora é o modelo do
  Qt 6.5.3 com o ícone e o nome do pacote fixado em `org.qtproject.example.flippad` (o mesmo dos APKs anteriores). O
  `tst_brand` lê o manifesto do mesmo jeito que o `androiddeployqt` e confere que todo recurso citado do ícone existe.
- **Workflow Pacotes (v4):** o "RESUMO DOS ERROS" do Android passou a mostrar as mensagens do `androiddeployqt` e as
  últimas linhas do registro.

### Limitações conhecidas
- No celular deitado o Stage fica pequeno (o modo Flipbook em tela cheia funciona melhor).
- A lixeira do Teatro não se esvazia sozinha.
- Exportação de vídeo indisponível no Android e no iOS (FFmpeg desligado nessas plataformas).
- O histórico de desfazer não é salvo no projeto.
- Sem duração independente por camada e sem keyframes (fora do estilo flipbook).
