# FlipPad 3D V.3 · Fase 2 — Stage e Backstage

Ambiente onde tudo abaixo foi **executado**: Ubuntu 24.04, GCC 13.3, Qt 6.4.2, CMake 3.28, Ninja, 1 núcleo, Qt Quick por
software (offscreen). **Não executado nesta fase:** Windows, Android, iOS, GPU real, aparelho com caneta física, Qt 6.2.

![Stage e Backstage](../img/v3-stage-backstage.png)

## 1. O que foi entregue (item a item)

| Pedido | Como ficou | Onde |
|---|---|---|
| **Stage**: quadro atual, proporção e resolução do projeto, zoom e movimentação próprios, moldura, referência para composição e exportação | O Stage é o retângulo `(0,0)–(L,A)` do projeto, mostrado com moldura azul. A vista tem zoom (10%–1600%) e posição próprios; "Ajustar" mostra o Stage inteiro, centralizado, sem distorcer. A mesma geometria é usada para desenhar, mostrar e exportar. | `src/stage/StageView`, `StageViewport`; `rendering/DrawingCanvasItem` |
| **Backstage**: área maior que o quadro, limites do Stage visíveis, desenho fora preservado, mover para dentro e para fora, fora da exportação, coordenadas consistentes | A área de trabalho é o Stage mais uma margem em volta. Desenha-se nela normalmente (coordenadas negativas ou além do quadro ficam gravadas como estão). O Backstage aparece em creme com um véu e borda tracejada no limite. A ferramenta **Mover** arrasta o desenho da célula atual pela borda, com pré-visualização e um passo de desfazer. | `drawing/DrawingEngine`, `ContentRasterCache`; `domain/CelContent::translated`; `app/StageController::moveCurrentDrawingBy` |
| **Limites configuráveis** contra consumo excessivo | Margem de 0, ½, 1 ou 2 quadros por lado (Ajustes; até 4 pela API). Tetos fixos: 8192 px por lado e 40 milhões de pixels (~160 MB por raster). A entrada que passa do limite "gruda" na borda. Diminuir a margem **não apaga** nada: o que fica fora só deixa de ser visível até a margem voltar. | `stage/WorkspaceLimits` |
| **Organização**: Stage em cima, timeline embaixo, divisor arrastável (toque, mouse e caneta), posição preservada | Divisor de 22 px com pegador; arrasta com mouse, dedo ou caneta; toque duplo volta ao padrão. O `StageController` respeita a altura mínima de cada região e grava a fração em `interface.ini` (preferências de interface, não do projeto). | `qml/StageDivider.qml`; `app/StageController`, `UiPreferences` |
| **Timecode** HH:MM:SS:FF com o FPS do projeto, mostrar/ocultar | Etiqueta no canto do Stage. O tempo de um quadro é a soma das durações (hold) dos anteriores; FF é o tick dentro do segundo. A opção de mostrar fica nos Ajustes e é lembrada. | `stage/Timecode`; `qml/CanvasView.qml` |
| **Desfazer/refazer visíveis**, histórico real, sincronizados, visibilidade configurável | Botões na barra do Stage, ligados ao `UndoStack` do motor (traços, mover desenho, quadros, camadas). Ficam habilitados ou desabilitados conforme o histórico. Mostrar/ocultar nos Ajustes. | `qml/CanvasView.qml`, `SettingsPanel.qml` |
| **Tela cheia** do Stage, voltar sem perder quadro nem vista | Botão na barra do Stage (ou tecla `F`; `Esc` sai). A timeline e o divisor somem e o tocar/pausar passa para a barra do Stage. Só o layout muda: quadro, camada, ferramenta, zoom e posição continuam iguais. | `StageController::setFullscreen` |
| **Exportação** só do Stage, Backstage no projeto | PNG do quadro atual ou sequência (um PNG por tick, respeitando as durações), com fundo de papel ou transparente. Roda em outra thread sobre um instantâneo imutável, com progresso e cancelamento; a edição continua liberada. Arquivos em `Imagens/FlipPad/<projeto> <data>`. | `src/export/FrameExporter`; `app/ExportController`; `qml/ExportPanel.qml` |

## 2. Como usar

| Ação | Mouse | Toque | Caneta | Teclado |
|---|---|---|---|---|
| Desenhar / apagar | botão esquerdo (lápis/borracha) | 1 dedo | ponta (pressão); ponta de borracha apaga | `B` / `E` |
| Mover o desenho da célula | ferramenta Mover + arrastar | idem | idem | `V` |
| Arrastar a vista | botão do meio, ou ferramenta Mão | 2 dedos, ou Mão + 1 dedo | Mão | `H` |
| Zoom | roda (no cursor) ou botões − / + | pinça (no centro dos dedos) | botões | — |
| Ajustar o Stage à vista | botão "NN%" | idem | idem | `0` |
| Redimensionar Stage/timeline | arrastar o divisor (duplo clique = padrão) | idem | idem | — |
| Tela cheia | botão no canto do Stage | idem | idem | `F` / `Esc` |

Dois dedos sempre viram gesto: se um traço tinha começado, ele é **descartado** (nada de riscos acidentais). A navegação
(zoom e pan) continua funcionando durante a reprodução; desenhar e mover, não.

## 3. Arquitetura (o que mudou)

```
domain ──────────────► CelContent::translated (conteúdo novo deslocado; o original não muda)
stage   (NOVO) ──────► StageView (zoom/pan/conversões), StageViewport (QObject), WorkspaceLimits, Timecode   [só domain]
drawing ─────────────► área de trabalho no motor e no cache; imagem ao vivo ESPARSA (cresce com o traço)
rendering ───────────► FrameRenderer::paintStage (coordenadas do quadro); DrawingCanvasItem vira viewport
export  (NOVO) ──────► OfflineRenderer (recorte pelo Stage), PNG de quadro e de sequência                     [domain, drawing]
app ─────────────────► StageController, ExportController, UiPreferences (o EditorController NÃO cresceu)
qml ─────────────────► CanvasView (Stage + barra), StageDivider, SettingsPanel, ExportPanel, ToolPanel
```

- **Regras testadas** (`tst_architecture`): `stage` e `export` entraram por decisão explícita; nenhum motor inclui
  Qt Quick; o QML continua com 8 funções JS (nenhuma nova) e sem E/S; o `EditorController` ficou do mesmo tamanho.
- **"Só o Stage é exportado" vale por construção, em duas camadas:** o `OfflineRenderer` usa um cache cuja área de
  trabalho é o próprio Stage (o Backstage nem é rasterizado) e a imagem de saída tem o tamanho do Stage.
- **Coordenadas consistentes:** uma única transformação (`StageView::stageToViewport`) é usada para pintar e, invertida,
  para a entrada. Os testes conferem ida e volta em 2000 vistas aleatórias e, na janela real, que o traço cai no pixel
  do quadro que estava sob o cursor em 6 combinações de zoom e posição.

## 4. Decisões tomadas (validar se discordar)

1. **Backstage = área de desenho fora do quadro** (como na Fase 1). A gestão de projetos continua no painel Projetos.
2. **O limite do Backstage é preferência da interface**, não do projeto: o formato `.flippad.json` v1 **não mudou**
   (`tst_compat` intacto). Desenhos fora do quadro já cabem no v1, porque os pontos são números com sinal.
3. **Mover = o desenho inteiro da célula atual** (camada ativa, quadro atual). A seleção parcial fica para a fase de seleção.
4. **Pinça de dois dedos**: antes o segundo dedo era ignorado; agora vira gesto de zoom/pan e o teste antigo foi
   substituído por um que verifica o novo contrato.
5. **Grade e onion skin em telas estreitas** (< 560 px) saem da barra superior e ficam nos Ajustes, para caberem os
   botões de Exportar e Ajustes.

## 5. Testes executados

| Suíte | Casos | O que cobre |
|---|---|---|
| `tst_stage` (nova) | 17 | ajuste e proporção, zoom no cursor (300 casos aleatórios), pan limitado, ida e volta de coordenadas (2000 vistas), pinça, limites e tetos de memória, `clampMove` (500 casos), timecode (propriedade com 8 FPS) |
| `tst_backstage` (nova) | 18 | desenho dentro, fora e cruzando a borda; recorte só na saída; desligar o Backstage não apaga; entrada grudada na borda; imagem ao vivo esparsa; **25 cenas aleatórias: ao vivo = replay pixel a pixel**; mover pela borda com desfazer; ida e volta idêntica; salvar e reabrir com coordenadas negativas; memória limitada; `paintStage` = exportação dentro do Stage |
| `tst_export` (nova) | 10 | exportação = composição da tela; **oráculo independente** (projeto maior recortado no Stage); Backstage no projeto e fora do PNG; PNG legível e atômico; sequência com holds; progresso e cancelamento sem sobras; erros; exportar em outra thread enquanto edita |
| `tst_stagecontroller` (nova) | 15 | divisor (mínimos, arrasto, persistência, reset, valores inválidos); preferências corrompidas; tela cheia preserva quadro, camada, ferramenta e vista; Backstage aplicado ao motor e em projetos novos ou abertos; timecode com FPS; ferramentas; mover pelo histórico real; recusas; exportação em segundo plano |
| `tst_canvas` (ampliada) | 21 (eram 11) | mesmas coordenadas na entrada e na tela; papel, moldura e véu na janela real; roda; botão do meio e mão; mover com pré-visualização; limite e cancelamento por 2º dedo; Backstage pela vista; navegação durante a reprodução; caneta nos 3 modos; pinça |
| `tst_ui` (ampliada) | 32 (eram 19) | Stage acima do divisor acima da timeline em 5 tamanhos; **divisor com mouse, toque e caneta**, mínimos, persistência e duplo clique; tela cheia com `Esc`; desfazer/refazer reais e ocultáveis; timecode ocultável; zoom e mão; mover para o Backstage e desfazer; exportar pela interface sem Backstage no PNG; **caneta no Stage gera 1 traço com pressão** |
| demais 15 suítes | 261 | sem regressão (inclui `tst_compat`, `tst_stress`, `tst_architecture`) |
| **Total** | **374 + 1 pulado** | 21/21 suítes no `ctest`; o pulado é o gerador das fixtures v1, que só roda sob demanda |

- **ASan + UBSan + LSan**: 8 suítes (as 4 novas, canvas, interface, desenho e cache) com **0 relatos**.
- **Autoteste do aplicativo** (`flippad --self-test`): **APROVADO** com a interface nova.
- **Prova de que os testes detectam defeitos** (3 falhas injetadas e depois revertidas, com a suíte voltando a 21/21):
  a imagem ao vivo não crescer foi pega por 6 casos de `tst_backstage`; a entrada sem limite à área de trabalho, por 1
  caso; e o divisor não ser gravado nas preferências, por 1 caso de `tst_stagecontroller`.
- **Achado do Qt 6.4 (documentado no teste):** um `QTabletEvent` mandado direto à janela com `sendEvent` não move um
  `DragHandler` (ele é ativado e desativado no mesmo evento). Pelo **caminho da plataforma** (`QWindowSystemInterface`,
  o mesmo de um driver de tablet) funciona: confirmei num programa isolado e é assim que o teste injeta a caneta. Esse
  caminho usa cabeçalhos privados do Qt; sem eles (`qt6-base-private-dev` no Ubuntu) só a parte de caneta desses dois
  testes é pulada, com aviso.

## 6. Medições (Release, 1 núcleo, rasterização por software)

Custo de pôr a caneta no papel (`beginStroke`), 30 traços por tamanho (`bench_stress --canvas-probe --workspace N`).
Dados brutos: `docs/medicoes/v3-fase2-canvas-probe.txt`.

| Quadro | Fase 1 (buffer do tamanho do quadro) | Fase 2, sem Backstage | Fase 2, Backstage 1 quadro | Fase 2, Backstage máximo |
|---|---|---|---|---|
| 960×540 | 0,64 ms | 0,14 ms | 0,12 ms (área 2880×1620) | 0,11 ms (8192×4860) |
| 1920×1080 | 1,80 ms | 0,27 ms | 0,27 ms (5760×3240) | 0,26 ms (6442×6208) |
| 2732×2048 | 4,62 ms | 0,36 ms | 0,35 ms (7302×5476) | 0,35 ms (6434×6214) |
| 4096×4096 | **45,1 ms** | **0,35 ms** | 0,35 ms (6324×6324) | 0,35 ms (6324×6324) |

O custo agora depende do desenho já existente na célula, não do tamanho do quadro nem do Backstage. A maior imagem ao
vivo medida foi 8,3 MiB, contra 64 MiB antes em 4096×4096. As áreas de 6324×6324 e 8192×4860 mostram os tetos de memória
agindo. A coluna "Fase 1" foi medida em outro contêiner do mesmo tipo: serve para a ordem de grandeza.

## 7. Compilar e testar

Linux (Ubuntu 24.04):
```bash
sudo apt-get install -y build-essential cmake ninja-build pkg-config qt6-base-dev qt6-declarative-dev \
  qt6-declarative-dev-tools qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtquick-layouts \
  qml6-module-qtquick-shapes qml6-module-qtqml qml6-module-qtqml-workerscript qml6-module-qttest \
  fonts-dejavu-core libgl-dev libvulkan-dev
sudo apt-get install -y qt6-base-private-dev   # opcional: só para os testes de caneta pela plataforma

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
cd build && QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ctest --output-on-failure
./src/app/flippad                              # o aplicativo
```

Windows e macOS: instale o Qt 6 (6.5 recomendado) pelo instalador oficial ou pelo `aqtinstall` (que já traz os
cabeçalhos privados) e use os mesmos comandos de CMake. Os pacotes saem do workflow `pacotes.yml`, sem mudanças nesta fase.

Medição: `cmake -S . -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build-rel --target bench_stress`,
depois `./build-rel/tests/bench_stress --canvas-probe --workspace 1`.

Capturas: `./build/tools/flippad_shot --out x.png [--backstage] [--fullscreen] [--settings] [--export] [--divider 0.5] [--size 420x820]`.

## 8. Limitações conhecidas

- Validado só em Linux, com software e sem GPU. Windows, Android, iOS e aparelhos com caneta real não foram executados
  nesta fase (os testes de caneta usam eventos sintéticos, pelo caminho da plataforma).
- Exportação só em PNG (quadro e sequência). GIF e vídeo ficam para depois. No Android, a pasta de imagens do aplicativo
  ainda não é compartilhada com a galeria.
- Mover leva a célula inteira; sem seleção parcial, rotação ou escala (fase de seleção e transformação).
- O limite do Backstage vale para todos os projetos (é preferência de interface), não é guardado no projeto.
- Miniaturas da timeline e das camadas mostram só o Stage (coerente com a exportação).
- A vista não gira (só zoom e pan).
- `QQuickPaintedItem` continua sendo o item do canvas; com zoom alto num quadro grande o custo de enviar a textura é do
  tamanho da vista, não do quadro. Medir em GPU real antes de trocar por `QQuickRhiItem`.

![Tela cheia](../img/v3-tela-cheia.png)
![Ajustes e divisor](../img/v3-ajustes-divisor.png)
