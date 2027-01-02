# FlipPad 3D V.3 · Fase 4 — Timeline Flipbook avançada

Ambiente onde tudo abaixo foi **executado**: Ubuntu 24.04, GCC 13.3, Qt 6.4.2, CMake 3.28, Ninja, 2 núcleos, Qt Quick
por software (offscreen). **Não executado:** Windows, Android, iOS, GPU real e tela de toque física (o toque e a pinça
dos testes são sintéticos, entregues pelo mesmo caminho do Qt).

![Timeline](../img/v3-timeline.png)

A timeline continua **exclusivamente flipbook**: cada coluna é um tick de FPS de um quadro (página), cada linha é uma
camada. Não há clipes, grupos de mídia nem keyframes.

## 1. O que foi entregue

| Pedido | Como ficou | Onde |
|---|---|---|
| **Estrutura**: playhead, linhas de camadas, quadro selecionado, controles, zoom, navegação | Régua com o número de cada quadro e marcas de exposição; **playhead** (bolinha laranja na régua + linha na borda do quadro atual); **moldura laranja** no quadro atual em todas as camadas; **uma linha por camada** (olho, cadeado, nome; tocar escolhe a camada); controles de reprodução com **modo**; **zoom temporal** (botões, Ctrl + roda, pinça); **barra de navegação** horizontal. | `qml/TimelinePanel.qml`, `PlaybackControls.qml` |
| **Célula = quadro ou exposição** | A timeline desenhada tem uma coluna por **tick**. O primeiro tick de um quadro mostra o desenho de cada camada (miniatura, ou um ponto quando a coluna é estreita); os ticks seguintes e os quadros que repetem o desenho do anterior mostram uma **barra de exposição**. | `timeline/TickModel` |
| **Operações com quadros** | Adicionar, excluir, duplicar, **copiar, recortar, colar**, mover, reordenar (◀ ▶, Alt + setas ou arrastar a faixa azul), **espelhar na horizontal e na vertical**, **limpar conteúdo** e **ajustar a exposição** (− / + , teclas + e −, ou arrastar a alça laranja na borda do quadro atual). | `app/TimelineController` |
| **Consistência entre camadas** | Operações de quadro valem para todas as camadas de uma vez (as camadas nunca ficam desalinhadas). Espelhar e limpar valem para a camada atual ou para todas (botão "Camada/Todas") e **nunca** mexem em camada bloqueada. | idem |
| **Multisseleção** | Toque/clique; **Shift** = intervalo; **Ctrl** = alternar; **arrastar** sobre a sequência (mouse e caneta; no dedo, com o modo "seleção" ligado); **Ctrl+A**; **Shift + ← →**. Destaque próprio: colunas azuis com uma faixa azul embaixo (que também serve para arrastar). | `timeline/FrameSelection` |
| **Ações em lote com desfazer/refazer** | Copiar, recortar, colar, duplicar, excluir, espelhar, limpar, mover e exposição agem sobre a seleção inteira, e **cada operação é UM passo** do histórico. | `history/BatchCommands` (`FramesCommand`) |
| **Camadas** | Nome, visibilidade, bloqueio, opacidade, miniatura e ordem (já existiam) + **modo de mesclagem** (Normal, Multiplicar, Tela, Sobrepor, Escurecer, Clarear, Adicionar) + **duplicar** e **combinar com a de baixo**. Criar, excluir, renomear e reordenar continuam. | `qml/LayerPanel.qml`, `TimelineController` |
| **Onion skin** | Quantos anteriores (0–5), quantos seguintes (0–5), opacidade (os mais distantes vão sumindo), **coloração** (anteriores em vermelho, seguintes em azul) e liga/desliga. Só na vista: nunca entra em miniaturas, exportação, conta-gotas ou arquivo. | `rendering/FrameRenderer`, painel "onion" da timeline |
| **Reprodução** | **One Shot** (para no fim), **Loop** e **Ping Pong** (vai e volta sem repetir as pontas), sempre respeitando o FPS e a **exposição de cada quadro**. O modo é do projeto. | `animation/PlaybackController` |
| **Gestos e régua** | Arrastar na régua = playhead; dedo nas células = rolar; pinça e Ctrl + roda = zoom temporal; roda = rolar; botões **ajustar a escala**, **centralizar o playhead** e **ver todos os quadros**. Ao mudar de quadro, a timeline rola só o necessário para ele ficar à vista. | `TimelinePanel.qml` |

![Onion skin](../img/v3-timeline-onion.png)

## 2. Como usar

| Ação | Mouse | Toque | Teclado |
|---|---|---|---|
| Escolher quadro + camada | clicar na célula | tocar na célula | `←` `→`, `Home`, `End` |
| Selecionar vários | arrastar, Shift + clique, Ctrl + clique | ligar o modo seleção (⬚) e arrastar | `Shift + ← →`, `Ctrl+A` |
| Playhead | clicar ou arrastar na régua | idem | — |
| Copiar / recortar / colar | botões | idem | `Ctrl+C` `Ctrl+X` `Ctrl+V` |
| Duplicar / excluir | botões | idem | `Ctrl+D`, `Delete` |
| Mover a seleção | arrastar a faixa azul, ◀ ▶ | idem | `Alt + ← →` |
| Exposição | arrastar a alça laranja, − / + | idem | `+` `−` |
| Espelhar | botões | idem | `Shift+H`, `Shift+V` |
| Zoom temporal | Ctrl + roda, botões | pinça | — |
| Rolar | roda, barra de navegação | arrastar com o dedo | — |

## 3. Arquitetura (o que mudou)

```
domain ────► Layer.blend; AnimationSettings.playbackMode; AnimationDocument::setFrameHold e replaceFrames;
             CelContent::mirrored (pontos, inclinação, ângulo do pincel e pixels prontos)
history ───► BatchCommands: FramesCommand (lista de quadros antes/depois), InsertLayerCommand, CompositeCommand
timeline ──► FrameSelection (seleção por id), TickModel (uma linha por tick), TimelineModel com início em ticks,
             seleção e células por camada
animation ─► PlaybackController: One Shot / Loop / Ping Pong com exposições
drawing ───► LayerComposite (modo de mesclagem -> composição do QPainter, usado pela vista, miniaturas e exportação)
rendering ─► onion skin com N anteriores/seguintes, esmaecimento e coloração; mesclagem em toda composição
persistence► formato v3
app ───────► TimelineController (novo); o EditorController cresceu 5 linhas (683/700)
qml ───────► TimelinePanel novo; PlaybackControls com modo; LayerPanel com mesclagem, duplicar e combinar
```

- **Operações em lote = uma lista "antes" e uma "depois".** `FramesCommand` guarda as duas listas de quadros (ids,
  exposições e os **ponteiros** das células — o desenho é imutável, então copiar a lista não copia desenho) e as aplica
  com `replaceFrames`, que chega à lista pedida pelas operações finas de sempre (inserir, remover, mover, trocar
  células). Modelos, caches e miniaturas recebem os sinais de sempre e o desfazer é exato por construção. 60 rodadas
  aleatórias de embaralhar/remover/criar/mudar exposição e células conferem o resultado quadro a quadro.
- **Regras testadas** (`tst_architecture`): o domínio continua sem tipos de imagem (o espelhamento dos pixels prontos é
  feito byte a byte); o QML caiu de 8 para **7 funções JS** e a catraca foi apertada para 7.

## 4. Decisões tomadas (validar se discordar)

1. **Exposição = duração do QUADRO** (em ticks de FPS, de 1 a 1000), igual para todas as camadas. Não existe
   duração independente por camada: isso desalinharia as camadas, o oposto do que foi pedido. A "exposição de conteúdo
   de uma camada" aparece de duas formas: ticks extras de um quadro e quadros seguidos com o **mesmo desenho** naquela
   camada (por exemplo, um fundo desenhado uma vez e exposto em todos os quadros).
2. **A timeline desenhada tem uma coluna por tick**, não por quadro. Com colunas de largura igual, régua, playhead, zoom
   e "ir até o quadro" são exatos mesmo com exposições diferentes (uma lista com larguras variáveis só estima a posição
   dos itens fora da tela).
3. **Copiar/colar usa uma área de transferência interna de quadros** (não a do sistema) e ela é esvaziada ao abrir
   outro projeto (os desenhos apontam para camadas daquele projeto). Colar insere depois da seleção e cria ids novos:
   dá para colar várias vezes.
4. **Excluir todos os quadros deixa um quadro vazio**: o flipbook nunca fica sem página.
5. **Combinar camadas**: se a de cima só tem traços de pincel e as duas estão em modo normal e 100%, os traços dela
   passam para o fim da lista da de baixo (continua editável, imagem idêntica — testado pixel a pixel). Nos outros
   casos (borracha, mistura, opacidade, mesclagem), as duas são compostas como imagem (pixels prontos) e a camada
   resultante fica com 100% de opacidade (a opacidade já está nos pixels). Diferença medida: **1/255** por canal. Com
   um modo de mesclagem na camada de cima, a mistura passa a ser com a camada de baixo apenas (antes era com tudo que
   estava abaixo); isso só muda onde a de baixo é transparente. Combinar recusa camadas bloqueadas ou ocultas.
6. **Formato `.flippad.json` versão 3**: `blend` na camada e `playbackMode` no projeto, gravados **só quando diferem
   do padrão** (normal / loop). Assim um projeto v1 ou v2 regravado muda apenas o número da versão (testado contra as
   fixtures congeladas). Num arquivo v1/v2 esses campos são ignorados; num v3, valores desconhecidos são recusados com
   mensagem. Fixture v3 congelada em `tests/data/v3/timeline.flippad.json` (SHA-256 conferido).
7. **Onion skin é preferência da vista** (salva junto das preferências da interface), não do projeto; **o modo de
   reprodução é do projeto** (como o FPS: marca o projeto como modificado, fora do histórico).
8. **Dedo nas células rola a timeline**; para selecionar arrastando com o dedo, liga-se o modo seleção (⬚). Mouse e
   caneta selecionam arrastando direto.
9. **Divisor Stage/timeline**: posição padrão de 62% para **55%** do Stage, e a timeline ganhou altura mínima maior,
   para as linhas de camadas caberem.

## 5. Testes executados

| Suíte | Casos | O que cobre |
|---|---|---|
| `tst_flipbook` (nova) | 20 | substituir quadros (60 rodadas aleatórias, sem recarregar o modelo); seleção por clique, Shift, Ctrl, arraste (inclusive voltando atrás da âncora), intervalo, tudo, Shift + setas, acompanhar o quadro atual; **cada operação em lote = 1 passo, e desfazer devolve exatamente o estado anterior em todas as camadas** (duplicar, excluir, recortar, colar, mover, exposição, espelhar, limpar, novo quadro); camadas alinhadas ao duplicar/copiar/colar/recortar, colar depois de excluir a camada de origem, excluir tudo; mover e reordenar seleções não contíguas; exposições, régua (x ↔ quadro), arraste de exposição em 1 passo, **timecode com exposições**; espelhar (só camadas escolhidas e desbloqueadas, desenho exposto continua compartilhado, ida e volta, imagem espelhada, pixels prontos exatos); duplicar camada; combinar (por lista, com borracha, com opacidade/mesclagem, recusas); mesclagem na vista, conta-gotas, exportação e desfazer; **onion skin** (N fantasmas, esmaecimento, coloração, desligado, nunca na composição limpa); preferências do onion; **reprodução nos 3 modos com exposições 1, 2, 1, 3** (tabela de ticks e relógio falso); modo de reprodução e mesclagem no **v3**; documento de 1200 quadros × 4 camadas |
| `tst_ui` (ampliada) | 46 (eram 39) | régua, linhas de camadas, ticks e playhead; clique/Shift/Ctrl/arraste nas células escolhendo a camada; botões e **atalhos** das operações em lote, cada uma um passo; **arrastar a faixa azul** (com marcador de onde vão entrar) e a **alça de exposição**; zoom por botões e Ctrl + roda, roda, barra de navegação, centralizar e ajustar à vista, rolar até o quadro escolhido; **dedo rola, pinça dá zoom, modo seleção seleciona**; painel do onion, modos de reprodução, mesclagem, duplicar e combinar camadas |
| `tst_compat` (ampliada) | 20 + 3 pulados | v1 e v2 regravados só mudam a versão; **fixture v3 congelada**, abre com exposições, mesclagens, onion/visibilidade, desenho compartilhado e modo ping pong; escritor v3 estável; mesclagem faz diferença depois de reabrir; versão 4 recusada |
| `tst_timeline` (ajustada) | 14 | uma célula mudada atualiza a miniatura só daquele quadro; o seguinte recebe só as células (pode ter deixado de ser continuação) |
| demais 21 suítes | 375 | sem regressão |
| **Total** | **475 + 3 pulados** | 25/25 suítes no `ctest` (contagem com `initTestCase`/`cleanupTestCase`, como antes); os pulados são os geradores das fixtures |

- **ASan + UBSan + LSan:** as 25 suítes, **0 relatos**.
- **Autoteste do aplicativo** (`flippad --self-test`): **APROVADO** (com preferências da timeline descartáveis).
- **Prova de que os testes detectam defeitos** (falhas injetadas e revertidas):
  1. substituir quadros sem copiar as exposições → pego (`tst_flipbook`, 4 falhas);
  2. a âncora da seleção andando junto com o arraste → **não era pego**; o teste de seleção passou a voltar e avançar
     além da âncora e agora pega;
  3. ping pong repetindo as pontas → pego;
  4. espelhar sem manter o desenho compartilhado → pego;
  5. combinar "por lista" mesmo com borracha na camada de cima → **não era pego**; teste novo com borracha pega;
  6. onion skin entrando na composição limpa → pego (`tst_rendering`).
- O primeiro rascunho da medição em Release **travou** (índice negativo numa lista do próprio programa de medição, não
  do aplicativo); corrigido antes de medir.

## 6. Medições (Release, 2 núcleos, 2000 quadros × 4 camadas, 3999 ticks)

`bench_stress --timeline-probe` — dados brutos em `docs/medicoes/v3-fase4-timeline-probe.txt`.

| Operação | Tempo |
|---|---|
| Selecionar tudo | 0,1 ms |
| Duplicar tudo (2000 → 4000 quadros) / desfazer / refazer | 58 / 50 / 51 ms |
| Mover 501 quadros para o fim | 21 ms |
| Espelhar 501 quadros (camada atual) | 6 ms |
| Exposição +1 em 501 quadros | 10 ms |
| Copiar + colar 501 quadros / excluir 501 | 15 / 13 ms |
| Ler as 60 colunas visíveis da timeline (o que a tela faz ao rolar) | média 0,11 ms, máx 0,16 ms |
| Quadro de um tick na reprodução (One Shot / Loop / Ping Pong) | 0,9 / 0,9 / 1,4 µs |

## 7. Compilar e testar

Igual às fases anteriores. Além disso:

```bash
./build-rel/tests/bench_stress --timeline-probe [--frames 2000]
./build/tools/flippad_shot --timeline-demo [--onion-panel] [--size 420x820] --out x.png
```

## 8. Limitações conhecidas

- Validado só em Linux, por software, sem tela de toque física.
- Com muitas camadas, as linhas encolhem até 18 px; além disso as de baixo ficam fora da timeline (não há rolagem
  vertical nela). O painel de camadas continua mostrando todas.
- Copiar/colar quadros não usa a área de transferência do sistema (não passa quadros entre projetos).
- Combinar camadas com modo de mesclagem é aproximado onde a camada de baixo é transparente (§4.5).
- Não há duração independente por camada (decisão §4.1) nem keyframes/clipes (fora do escopo flipbook).

![Celular](../img/v3-timeline-celular.png)
