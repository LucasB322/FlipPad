# Mega Update (V.4) — plano e decisões

Pedido: "Mega Update, fase final para o lançamento, siga a parte 1, 2 e 3; use o loading como referência para o UX da
parte 3". As três partes são feitas em sequência, sem esperar aprovação entre elas. O vídeo de referência (3 s,
1280×720) substitui a "imagem de referência" que a Parte 3 pedia para aguardar.

Regras que valem para tudo (vindas do pedido e das fases anteriores):

- Nenhum botão decorativo nem recurso falso: toda ferramenta que aparece funciona.
- Resultados reais, sem métricas inventadas. Compatibilidade só é declarada com compilação e testes efetivos.
- Não declarar "pronto para publicar" com testes, assinaturas, certificações ou requisitos pendentes.
- Cada entrega diz o que foi implementado, o que foi testado e o que está pendente, e quais arquivos mudaram.

## Parte 1 — áudio, sons, vídeos e imagens

| Etapa | Conteúdo | Estado |
| --- | --- | --- |
| P1a | Formato v6 (recipiente binário), ativos de mídia, migração do v5 | feito |
| P1b | Áudio em faixas e clipes: mixer de várias vozes, reprodução e exportação; MP2, CAF, AC3 | feito |
| P1c | Área de Áudio (edição completa) | feito |
| P1d | Albums (biblioteca de sons fora dos projetos) | feito |
| P1e | Camadas de imagem + exportar o quadro atual como imagem (PNG/JPG/WebP) | feito |
| P1f | Vídeo (computador, pelo FFmpeg); celular fica pendente e dito | feito (computador) |
| P1g | Testes, documentação, entrega da Parte 1 | feito — veja "Entrega da Parte 1" |

### Decisões

**Formato v6 = recipiente binário.** Um vídeo de 1 GB não cabe em JSON com base64 (o arquivo ficaria com ~1,4 GB de texto,
lido inteiro). Estrutura (src/persistence/ProjectContainer.h):

- 8 bytes de assinatura: `FLIPAD 0x1A 0x01`;
- blocos `[etiqueta de 4 bytes][tamanho uint64 LE][conteúdo]`:
  - `JSON`: o projeto, exatamente um, o primeiro;
  - `BLOB`: `[uint16 LE tamanho do nome][nome][bytes]`, onde o nome é o id do ativo e a leitura confere o SHA-1;
  - `END!`: tamanho 0, o último (sem ele o arquivo está truncado);
- etiquetas desconhecidas são puladas.

O JSON continua em texto dentro do recipiente. `container::jsonOfFile` lê o JSON de um arquivo v6 ou de um formato
antigo.

**Ativos.** `Scene::assets` guarda os arquivos originais (áudio, imagem, vídeo), sem recompressão. O id é
`sha1-<hex>` do conteúdo: o mesmo arquivo usado em vários clipes ou camadas é guardado uma vez. Ativos ficam fora do
histórico de desfazer; os que não são usados não vão para o arquivo.

**Áudio.** `AudioArrangement { lanes, clips }` substitui a faixa única do v5:

- um clipe começa no início do quadro `startFrame` mais `offsetUs`. Ancorar no quadro faz o som acompanhar o desenho
  quando exposições ou FPS mudam; o ajuste fino em µs serve para alinhar uma fala;
- keyframes de volume (0–100%) em tempo relativo ao clipe, com curvas linear, suave e degrau;
- fade in e fade out lineares; ganho do clipe 0–200%; volume da faixa 0–200%;
- mudo, solo, bloqueio e visibilidade; grupos de clipes (movem juntos) e grupos de faixas (nome).

**Migração v5 → v6.** O `audio` do v5 vira um ativo, uma faixa "Áudio" (id 1) e um clipe (id 2), com o mesmo trecho, o
mesmo quadro e o volume como ganho do clipe. Ao salvar por cima de um arquivo antigo (JSON), o original é guardado
antes em `<arquivo>.v5`, que versões antigas abrem tirando o `.v5` do nome. O Teatro não lista esses arquivos.

**Decodificação.**

- Próprios (igual em toda plataforma): WAV, AIFF e CAF com PCM (na hora); MP1, MP2 e MP3 (minimp3 sem
  `MINIMP3_ONLY_MP3`, numa thread de fundo).
- "Da plataforma": no computador, o FFmpeg que vem com o FlipPad (FLAC, AAC, M4A, AC3 e CAF comprimido); no celular, o
  Qt Multimedia.
- Cada ativo é decodificado uma vez. Desfazer e refazer não decodificam de novo: até 64 MB de reserva para os que
  saíram do projeto.

**Mixer.** Uma voz por clipe audível, com o envelope do clipe e o volume da faixa. A reprodução e a exportação montam as
vozes com a mesma função (`media::voicesFor`). A posição de cada amostra vem do instante absoluto dela, sem somar
incrementos, então não há dessincronia progressiva.

**Controlador.** `AudioController` mantém a API da faixa única (que agora se refere ao "clipe atual") e acrescenta a
edição completa: seleção, mover com encaixe no quadro, aparar, dividir, duplicar, copiar/colar (entre projetos, levando
o arquivo), apagar trecho, agrupar, ganho, fades, keyframes e faixas. Também expõe dois modelos para QML,
`AudioLanesModel` e `AudioClipsModel`. Cada edição é um passo do histórico; um arraste também.

**Albums.** A biblioteca de sons fica fora dos projetos, em `<dados do app>/Sons` (`biblioteca.json` + `arquivos/<sha1>.<formato>`).
Pôr um som na timeline copia o arquivo para dentro do projeto (o projeto continua abrindo em outro computador). Os 16
sons de fábrica são sintetizados pelo próprio programa na primeira vez (determinísticos, sem amostras de terceiros);
apagados, podem ser restaurados. Gravações do microfone entram em Voices.

**Camadas de imagem.** `Layer.content` = Drawing/Image/Video; uma camada de mídia tem `MediaPlacement` (ativo, quadro
inicial, nº de quadros — 0 = até o fim —, trecho do vídeo, posição, escala X/Y, giro, espelhos e recorte). A composição
(`MediaRasterizer`) aplica a colocação ao montar o raster, então tela, miniaturas e exportação mostram a mesma coisa; o
arquivo original nunca muda. Desenhar numa camada de mídia é recusado com o motivo. Se o leitor de imagens do sistema não
guarda o formato como camada (ex.: TGA sem plugin), a imagem entra desenhada numa camada nova, com aviso.

**Vídeo.** MP4/MOV viram uma camada de vídeo; o arquivo original fica no projeto (até 1 GiB e 15 min). A leitura é feita
pelo FFmpeg que já vem com o FlipPad (`src/ffmpeg/FfmpegVideo.cpp`), direto da memória, com a rotação gravada pelo celular
aplicada:

- num quadro do flipbook aparece o quadro do vídeo que começa até aquele instante (arredondado à precisão do arquivo);
- andar para a frente não busca de novo; voltar ou pular mais de 2 s busca no quadro-chave anterior;
- até 4 vídeos abertos ao mesmo tempo por compositor (a tela e cada exportação têm o seu).

Importar cria, se marcado, os quadros que faltam para cobrir a duração e separa o áudio numa faixa. Tudo isso é um passo
só no histórico. O clipe de áudio aponta para o mesmo ativo: nada é copiado nem recomprimido. Separar de novo o mesmo
trecho é recusado (tocaria em dobro). "Preparar rotoscopia" deixa o vídeo a 50% e bloqueado, com uma camada de desenho
nova por cima.

Limites desta entrega:

- no celular (Android/iOS) não há FFmpeg: a opção Vídeo aparece apagada, com o motivo. Um projeto com vídeo aberto ali
  guarda o arquivo e o painel da camada avisa;
- os quadros do vídeo são decodificados na thread da interface (medições na entrega).

### Entrega da Parte 1 (13/12/2026)

**Testado aqui** (Ubuntu 24.04, GCC 13.3, Qt 6.4.2, FFmpeg 6.1; sem GPU, plataforma offscreen):

- `ctest` em Debug: 43 de 43 conjuntos passam. Novos: `tst_container` (9), `tst_audioarea` (16), `tst_medialayers` (8),
  `tst_video` (9); `tst_ui` ganhou a importação de vídeo pela interface, a Área de Áudio com o mouse, o celular em pé e as
  miniaturas das camadas em 16:9, 21:9, 1:1 e 9:16 (o teste falha com o código antigo: 52 × 52 numa linha de 46).
- AddressSanitizer + UBSan + LeakSanitizer: `tst_video`, `tst_medialayers`, `tst_container`, `tst_audioarea` e
  `tst_import` sem nenhum achado.
- Sintaxe para Windows (mingw-w64 com os cabeçalhos do Qt 6.5): os 95 arquivos fora do módulo FFmpeg compilam. Os dois
  arquivos do módulo FFmpeg compilam com os cabeçalhos do FFmpeg 8.1 (o do pacote Windows), sem avisos.
- clang 14 + libc++ (como o NDK do Android): os 26 arquivos novos ou alterados compilam.
- A interface com OpenGL de verdade (Mesa, Xvfb) mostra a camada de vídeo; um ponto azul sobre o painel da camada só
  aparece no renderizador por software do Qt (não é do FlipPad).
- Medições do vídeo (Release): `docs/medicoes/v4-p1-video-probe.txt`.

**Não testado aqui** (precisa do CI do repositório ou de um aparelho): compilar e rodar no Windows, macOS, Android e iOS;
saída de som real; GPU real; vídeos 4K, HEVC e de taxa variável de celular.

**Pendente, dito na interface quando aparece:**

- vídeo no celular (sem FFmpeg);
- FLAC, AAC, M4A e AC3 no celular dependem do decodificador do sistema (sem ele, o áudio fica guardado e não toca ali);
- arrastar a agulha num vídeo com quadros-chave raros engasga (até ~0,5 s por quadro novo, medido);
- a biblioteca inicial tem 16 sons sintetizados: é pequena de propósito (só o que temos direito de distribuir).

## Parte 2 — brushes e VFX

O formato v6 continua aberto (não congelado) até a entrega final. A fixture congelada do v6 é gerada só no fim, para
incluir os campos dos brushes e efeitos.

### Decisões

- **Motor de pincéis v3** (`BrushSettings`): dispersão, variação de tamanho/opacidade/ângulo, seguir o traço, velocidade
  → tamanho, afinar no começo e no fim, fluxo, pressão → textura/dispersão/formato, escala da textura, curva de pressão
  (Bézier), ponta de imagem e Blob. Os campos novos só vão para o arquivo quando diferem do padrão: traços antigos saem
  pixel a pixel iguais (testado). A variação de cada carimbo vem de um hash do primeiro ponto do traço + índice do
  carimbo: o traço ao vivo, ao reabrir e na exportação é o mesmo.
- **Pontas** (texturas e elementos): 35 pontas ORIGINAIS desenhadas por código (`BrushTips.cpp`, gerador determinístico),
  em Natureza, Cenários, Texturas e Elementos. Nenhum pacote comercial (Moho ou outro) foi copiado. Pontas do usuário
  (PNG) entram no projeto e no pincel exportado, identificadas pelo SHA-1.
- **Linha viva** (Animated Brushes / Line Boil): o traço guardado nunca muda; a variação é calculada ao desenhar, a partir
  do quadro, da semente (salva no projeto) e de 8 parâmetros. Modos: Linha parada, Feito à mão, Line Boil (ciclo de 3
  desenhos), Orgânico e Personalizado. Vale para o pincel (traços novos), para desenhos prontos (só a seleção, ou o
  desenho inteiro, nos quadros escolhidos na timeline), para a camada inteira (efeito "Linha viva na camada", que deforma
  a imagem pronta: serve para imagens e preenchimentos) e pode ser **convertida em desenhos editáveis** (variação manual:
  cada quadro recebe o seu desenho, parado, para retocar à mão).
- **Efeitos (VFX)**: 24 tipos em 4 grupos (Imagem, Artísticos, Animados, Linha viva), não destrutivos na cadeia da
  camada. Qualquer efeito com valores pode ser **animado com chaves** (linear, suave, manter): no painel, "Gravar chave"
  e, com chaves, mexer num valor grava a chave do quadro atual. Os animados (pulsar, ciclo de cor, tremor, piscar, grão de
  filme, linha viva) mudam sozinhos a cada N quadros. Cada quadro é avaliado à parte (`effectAt`), o cache separa as
  fases e "Aplicar definitivamente" grava em cada quadro o que se via nele.
- Efeitos que mudam com o tempo não podem ir para dentro de uma seleção (lá o filtro vira pixels de um quadro só): o
  painel diz isso e mantém o efeito na camada.
- Balde com 3 tipos: região (cores parecidas), fechar falhas (o contorno com buracos de até N px segura a tinta) e todas
  as camadas (a região vem do desenho visível).

### Entrega da Parte 2 (14/12/2026)

**Testado aqui** (Ubuntu 24.04, GCC 13.3, Qt 6.4.2, FFmpeg 6.1; sem GPU, plataforma offscreen):

- `ctest` em Debug: todos os conjuntos passam (o número exato está no relatório da entrega). Novos: `tst_brushengine`
  (motor v3, pontas, Blob, linha viva, cache por variação, ida e volta no arquivo) e `tst_vfx` (cada efeito
  determinístico, dentro da faixa e visível; imagens vazias/minúsculas; chaves e eases; fases dos animados; cache;
  arquivo e recusa de valores fora da faixa; exportação quadro a quadro; painel de chaves com desfazer; gravar
  definitivamente; linha viva só na seleção; converter mantém o que se via). `tst_ui` ganhou a biblioteca de pincéis
  nova, o balde, e o painel de efeitos animando a camada com chaves + aplicar/converter a linha viva pelos botões.
- Medições (Release): `docs/medicoes/v4-p2-vfx-probe.txt` (efeitos e linha viva) e
  `docs/medicoes/v4-p2-brush-probe.txt` (cada pincel da biblioteca em 8/40/120 px).

**Limites conhecidos (medidos):**

- os efeitos rodam na CPU, na thread da interface. Em 1920×1080 os mais pesados levam 90–270 ms na primeira vez que um
  quadro aparece (desfoques, aquarela, contorno, brilho); depois o cache responde em ~1–2 ms. Um efeito ANIMADO pesado
  (ex.: brilho pulsante, ~120 ms por fase) deixa a primeira passada da reprodução lenta; da segunda em diante é cache;
- "União" do Blob é visual (manchas da mesma cor se juntam); não vira uma forma vetorial única;
- as chaves dos efeitos ficam no painel de efeitos; a timeline ainda não mostra os losangos das chaves;
- os parâmetros da linha viva e o "período" dos animados não são animáveis por chave (só os valores do efeito).

## Parte 3 — UX definitiva

Referência: o vídeo da abertura que o usuário enviou ("use o loading como referência para o UX da Parte 3"), analisado
quadro a quadro:

- fundo de papel laranja texturizado (~#EBA753);
- caderno espiral recortado (contorno preto grosso, papel creme ~#E7E3CF/#F3EEDC, margem rosa, pautas azul-claras,
  2 ou 3 folhas atrás, espiral preta em cima, três barras à esquerda, canto inferior direito dobrado) — é a própria logo
  (`branding/logo-simbolo.svg`, com os grupos espiral, páginas, folha, linhas, movimento, estrela e rosto);
- estrela de papel amarela (~#ECC24F), com olhos de ponto, sorriso e bochechas rosadas;
- sequência: a estrela balança em stop-motion → o canto da página se enrola (≈1,0–1,5 s) → explosão de confete de papel
  (1,6–2,4 s) → a estrela aperta os olhos → as partículas somem com um brilho → sorriso normal;
- sombras suaves.

### Decisões

- **Abertura**: uma só, a do vídeo, desenhada por código com a logo oficial animada por partes (`SplashScenes.cpp`):
  entrada de 1,2 s em stop-motion (12 poses por segundo), espera animada enquanto a interface carrega, e o final (1,1 s:
  página que enrola, confete, estrela de olhos fechados, brilho) que **só começa quando o aplicativo está pronto**. A
  tira de progresso mostra o progresso medido (montar a interface é indeterminado: três bolinhas que não avançam; depois,
  a fração de miniaturas prontas). Tocar pula assim que estiver pronto; "Reduzir animações" mostra só o quadro final e
  sai assim que estiver pronto. As cinco aberturas sorteadas da V.3 saíram: a identidade agora é uma só.
- **Paleta e tipografia** (`qml/Theme.qml`): papel laranja e contorno de recorte (abertura e Teatro), papel do caderno,
  estrela, verde suave, rosa pastel, azul-céu; cores por tipo de conteúdo (desenho, imagem, vídeo, áudio, efeitos) usadas
  igual na timeline e no painel de camadas; uma escala de texto (20/15/13/12/11 px). A ação principal passou para um azul
  mais intenso: texto branco sobre ela tem contraste 5,4:1 (antes 3,3:1, abaixo do mínimo AA de 4,5:1).
- **Teatro**: o mesmo papel laranja da abertura (a passagem é contínua); cada projeto é um caderninho de espiral
  recortado; favorito vira um adesivo de estrela; **Lixeira** com restaurar, apagar de vez e esvaziar, sempre com
  confirmação. O resto (recentes, favoritos, pastas, busca, ordem, criar com 16:9/21:9/9:16/1:1 e personalizado) já
  existia e foi mantido.
- **Editor**: a mesa de madeira continua (o Stage segue sendo o centro e não ganhou decoração). Ferramentas agrupadas
  por finalidade (Desenhar, Selecionar, Criar, com o nome do grupo quando há altura), barra de cima em grupos (adicionar
  | projeto | vista | exportar | painéis), nome para leitores de tela em todos os botões só de ícone; tipo da camada
  (cor) e "fx" com o número de efeitos na timeline e no painel de camadas; os ajustes avançados do pincel abrem um grupo
  por vez; a espiral da timeline ficou igual à da logo (antes parecia uma fileira de zeros).
- **Ajustes > Sobre**: versão, o que a compilação tem (Qt, FFmpeg, Qt Multimedia, sistema) e o inventário de licenças
  dentro do aplicativo; "Reduzir animações" também nos Ajustes.
- **Formato v6 congelado**: `tests/data/v6/mega-update.flipad` (SHA-256 no `tst_compat`), com tudo das Partes 1 e 2.
- **Versão 4.0.0** (CMake, Android versionCode 400, iOS 400). É uma **candidata**: veja as pendências abaixo.

### Entrega da Parte 3 (14/12/2026)

**Testado aqui** (Ubuntu 24.04, GCC 13.3, Qt 6.4.2, FFmpeg 6.1; sem GPU, plataforma offscreen): o relatório da
entrega lista os números (ctest, interface, sanitizers, compilação cruzada). Novos: `tst_production` (um projeto
realista com 9 camadas, pincéis v3, linha viva, imagem, vídeo, áudio e efeitos com chaves: desfazer tudo e refazer tudo
volta igual pixel a pixel; salvar e reabrir dá os mesmos quadros; GIF, PNG e MP4 com áudio com o número certo de
quadros), a fixture v6 congelada, a abertura nova (`tst_brand` e `tst_ui`), a lixeira do Teatro e o Sobre.

**Não testado aqui** (precisa do CI do repositório ou de aparelhos): compilar e rodar no Windows, macOS, Android e iOS;
toque, caneta e gestos em aparelho de verdade; leitores de tela; GPU real; desempenho em celular.

**Pendências para o lançamento oficial** (nenhuma delas dá para resolver só com código):

- **Licença do FlipPad**: não existe `LICENSE`. Sem ela não dá para distribuir, e ela decide o caso do FFmpeg GPL do
  AppImage (docs/LICENCAS.md);
- **assinaturas e certificados**: Windows (Authenticode), macOS/iOS (Apple Developer, notarização), Android (chave de
  upload da Play Store);
- testes nas plataformas-alvo (CI + aparelhos) e a revisão de acessibilidade com leitores de tela;
- o uso do nome "FlipPad" e da inspiração no Flipnote (marcas de terceiros).
