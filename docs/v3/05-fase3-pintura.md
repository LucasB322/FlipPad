# FlipPad 3D V.3 · Fase 3 — Motor avançado de pintura

Ambiente onde tudo abaixo foi **executado**: Ubuntu 24.04, GCC 13.3, Qt 6.4.2, CMake 3.28, Ninja, 2 núcleos, Qt Quick
por software (offscreen). **Não executado nesta fase:** Windows, Android, iOS, GPU real e aparelho com caneta física
(a caneta dos testes é sintética, injetada pelo mesmo caminho de um driver de tablet).

![Pincéis](../img/v3-pinceis.png)

## 1. O que foi entregue (item a item)

| Pedido | Como ficou | Onde |
|---|---|---|
| **Continuar o motor existente** | O traço clássico do FlipPad continua (mesmas curvas, peças e espessuras) e é o pincel padrão ("Caneta FlipPad"). Ao lado dele entrou um motor de **carimbos** (dabs) para os pincéis novos. Os dois passam pelo mesmo `DrawingEngine`, cache, histórico e formato. Ver §4 sobre a única mudança no clássico. | `drawing/StrokeRenderer`, `BrushDabs`, `DrawingEngine` |
| **Paint**: formatos, espessura, opacidade, cor, pressão, inclinação, estabilização, bordas suaves, pré-visualização | 4 formatos (redondo, quadrado, chanfrado, granulado) com dureza, arredondamento, ângulo e textura de papel. Espessura de 1 a 200 px (escala logarítmica). Opacidade **sem acúmulo** dentro do mesmo traço. Pressão → tamanho e → opacidade; inclinação → tamanho/ângulo quando a caneta informa. Estabilização 0–100% (atraso exponencial que alcança o fim ao soltar). Bordas com cobertura fracionária (anti-serrilhado). Pré-visualização: contorno do pincel sob o cursor e, enquanto o tamanho/opacidade é ajustado, um carimbo de verdade no centro da vista. | `domain/Stroke.h` (`BrushSettings`), `drawing/BrushDabs`, `Stabilizer`; `rendering/DrawingCanvasItem` |
| **Smudge** | Ferramenta de mistura que carrega a cor de onde passa e deposita adiante; tamanho, **intensidade** e opacidade. Respeita camada, quadro, Stage/Backstage e transparência. Um passo de desfazer ("Mistura"). Gravada como o resultado exato (retalho de pixels), então reabrir o projeto dá o mesmo desenho. | `drawing/BrushDabs` (`Smudger`), `DrawingEngine` |
| **Erase** | A borracha usa o **mesmo formato e tamanho** do pincel de pintura (vínculo ligado por padrão; pode escolher outro pincel para ela). Tem tamanho e opacidade próprios e respeita pressão e estabilização. | `app/BrushController` |
| **Biblioteca de pincéis** | 16 predefinições **próprias** do FlipPad em 5 categorias (Tinta, Esboço, Pintura, Texturas, Mistura) + "Meus pincéis" e "Favoritos". Selecionar, favoritar (estrela), ajustar parâmetros básicos, criar predefinição, apagar as suas, **exportar/importar no formato `.flipbrush`** e **restaurar os padrões** (mantém as suas). Nenhum pincel de outro aplicativo foi reproduzido. | `src/brushes/` (módulo novo); `qml/BrushLibraryPanel.qml` |
| **Controles de tamanho e opacidade** | Dois controles principais no painel do pincel: **toque direto** em qualquer ponto, **arraste contínuo**, **ajuste fino** (segurar parado ou botão direito, que trava; anda 1/10), roda do mouse e `[` `]`, **número sempre visível**. Cada ferramenta (pintar, apagar, misturar) guarda os seus valores; trocar de ferramenta troca o que os controles mostram. | `app/SliderControl`; `qml/ValueSlider.qml`, `BrushPanel.qml` |
| **Cores** | Disco cromático (matiz no anel, saturação × brilho no quadrado), controles de saturação e brilho, código hexadecimal, cor anterior × atual, **paletas personalizadas** (criar, apagar, + cor, segurar para remover), **cores recentes** (as usadas no desenho), **conta-gotas** (cor visível, volta à ferramenta anterior) e **arrastar uma amostra até o desenho para preencher** (Stage e Backstage, um passo de desfazer "Preenchimento"). | `brushes/ColorLibrary`; `app/ColorWheelItem`, `BrushController`; `qml/ColorPanel.qml`, `Swatch.qml` |
| **Desempenho** | Cada movimento pinta só a área do carimbo novo (máscara A8 que cresce com o traço) e compõe só essa área; o canvas nunca é refeito por movimento. Medido em §6. Histórico preservado (cada traço é um passo) e precisão garantida: **ao vivo = refazer do zero**, pixel a pixel. | `drawing/DrawingEngine`, `StrokeRenderer` |
| **Integração Stage/Backstage** | Todas as ferramentas (pintar, apagar, misturar, conta-gotas, soltar cor) funcionam dentro e fora do quadro; a exportação continua só com o Stage. | testes `tst_paint`, `tst_ui` |

## 2. Como usar

| Ação | Mouse | Toque | Caneta | Teclado |
|---|---|---|---|---|
| Pintar / misturar / apagar | botões da barra de ferramentas | idem | idem (ponta de borracha apaga) | `B` / `S` / `E` |
| Conta-gotas | botão, depois clicar ou arrastar no desenho | idem | idem | `I` |
| Tamanho | controle vertical "Tamanho" (toque direto, arraste) | idem | idem | `[` `]` |
| Ajuste fino | botão direito no controle (trava) ou segurar parado | segurar parado | segurar parado | — |
| Escolher pincel | botão com o nome do pincel → biblioteca | idem | idem | — |
| Cor | amostra da cor atual → painel de cores | idem | idem | — |
| Preencher | arrastar uma amostra (atual, recente ou da paleta) e soltar no desenho | idem | idem | — |

`.flipbrush` exportados vão para `Documentos/FlipPad/Pincéis`; o painel lista os arquivos dessa pasta para importar.
Os pincéis, ajustes, cores e o estado das ferramentas ficam nos dados do aplicativo (não no projeto).

![Biblioteca](../img/v3-biblioteca-pinceis.png)
![Cores](../img/v3-cores.png)

## 3. Arquitetura (o que mudou)

```
domain ──────► BrushSettings ampliado (motor, formato, dureza, espaçamento, ângulo, pressão, inclinação, textura,
               intensidade), ToolType Smudge/Fill, RasterPatch (retalho de pixels exatos)
brushes (NOVO) ► BrushPreset, BrushLibrary (.flipbrush), ColorLibrary, geometria do disco cromático      [só domain]
drawing ─────► BrushDabs (DabWalker, carimbos, composição, Smudger), StrokeRenderer (clássico + carimbos + retalhos),
               Stabilizer, floodFill; DrawingEngine com máscara ao vivo, mistura e fillAt
persistence ─► formato v2 (pincel completo + retalhos), lê v1
rendering ───► FrameRenderer::sampleColor; DrawingCanvasItem: conta-gotas, contorno e pré-visualização do pincel
app ─────────► BrushController, SliderControl, ColorWheelItem (o EditorController NÃO cresceu: 678/700 linhas)
qml ─────────► BrushPanel, BrushLibraryPanel, ColorPanel, ValueSlider, Swatch; ToolPanel com mistura e conta-gotas
```

- **Regras testadas** (`tst_architecture`): `brushes` entrou por decisão explícita e só depende do domínio; nenhum motor
  inclui Qt Quick; o QML continua com **8 funções JS (nenhuma nova)** e sem E/S.
- **Ao vivo = refazer:** o carimbo é determinístico (`DabWalker` com espaçamento fixo; a textura é um hash da posição,
  não um sorteio). A mesma máscara é feita ao vivo e ao reabrir; 30 cenas aleatórias conferem pixel a pixel.
- **Mistura e preenchimento são gravados como resultado** (retalho com os bytes exatos), não como receita: o resultado
  depende do que estava embaixo, e gravar o resultado garante o mesmo desenho em qualquer versão futura.

## 4. Decisões tomadas (validar se discordar)

1. **O traço clássico não foi substituído**, mas mudou num detalhe técnico, com justificativa medida: o QPainter
   suaviza a borda de forma diferente conforme o tamanho e a origem da imagem em que pinta (medido: ±1 de alfa). Ao
   vivo ele pintava pedaço por pedaço e, ao reabrir, tudo de uma vez — com opacidade isso dava diferença entre o que se
   viu e o que foi salvo. Agora a cobertura do clássico é pintada em **ladrilhos fixos de 256×256** nos dois casos.
   Diferença para o desenho antigo: **no máximo 1/255 por pixel num traço** (1 de 1573 pixels mudou) e **3/255 em 30
   traços sobrepostos** (784 de 7564 pixels com tinta mudaram). Invisível, e documentado em `tst_paint` e `tst_cache`.
2. **Formato `.flippad.json` versão 2.** O pincel completo e os retalhos (mistura/preenchimento) exigem campos novos.
   Projetos v1 continuam abrindo (fixtures congeladas). Um v2 salvo só com traços clássicos muda apenas o número da
   versão. Retalhos: base64 de dados comprimidos, tamanho declarado conferido antes de descomprimir, limite de 64 M
   pixels por retalho e 256 M por projeto, pixels pré-multiplicados validados.
3. **Preenchimento por arrastar e soltar** preenche a região de mesma cor da **camada atual** sob o ponto (tolerância
   32). Se o ponto cai num buraco transparente cercado de linha, a tinta passa 1 px por baixo da linha (sem halo
   branco). Dentro do Stage, o preenchimento fica no Stage; no Backstage, na área de trabalho.
4. **Cores recentes = cores usadas no desenho** (traço ou preenchimento), não toda cor experimentada no disco.
5. **Escolher um pincel enquanto a borracha está ativa** desliga o vínculo "borracha = pincel de pintura" (ela passa a
   ter o seu próprio). Religa no botão da biblioteca.
6. **Conta-gotas lê a cor visível** (camadas compostas, papel no Stage). No Backstage vazio não há cor: nada muda.

## 5. Testes executados

| Suíte | Casos | O que cobre |
|---|---|---|
| `tst_paint` (nova) | 24 | determinismo do carimbo; formatos, dureza, textura; **pressão e inclinação**; caneta × dedo; **opacidade sem acúmulo**; transparência; **ao vivo = refazer em 30 cenas aleatórias**; clássico dentro do arredondamento; estabilização; borracha; **mistura** (arraste, intensidade, opacidade, camada/quadro/área de trabalho, transparência, nunca lê fora do recorte); **desfazer/refazer de tudo**; preenchimento (dentro, Stage, nada a fazer, recolorir, camada bloqueada, Backstage + mover); conta-gotas; **transições entre ferramentas**; **bordas do canvas**; **desenho grande** (área suja < 80×80 por movimento, nenhuma renderização completa) |
| `tst_brushlibrary` (nova) | 20 | predefinições próprias e válidas; categorias; favoritos; criar/ajustar/renomear/apagar; restaurar; salvar e reabrir; **exportar e importar `.flipbrush`**; 11 arquivos hostis recusados por inteiro (tudo ou nada); limites; recentes e paletas; geometria do disco |
| `tst_brushcontroller` (nova) | 13 | controle deslizante (toque, arraste, fino, trava, passos, log); **tamanho/opacidade por ferramenta**; borracha com o formato do pincel; predefinições, ajustes e **estabilização chegando ao motor**; exportar/importar/restaurar; sincronia com o caminho antigo; HSV/hex/anterior/recentes/paletas; persistência; **conta-gotas pela vista**; **soltar cor num canvas real**; mistura = 1 passo "Mistura" |
| `tst_compat` (ampliada) | 16 + 2 pulados | v1 → v2; versões futuras recusadas; **fixture v2 congelada**; escritor v2 estável; renderização igual depois de salvar/reabrir; v1 com mistura recusado; retalhos hostis recusados |
| `tst_ui` (ampliada) | 39 (eram 32) | ferramentas e atalhos; **controles com mouse, botão direito e dedo**, número na tela e pré-visualização; biblioteca (categoria, seleção, estrela, criar, exportar, apagar); disco, hex e conta-gotas; **soltar cor com mouse e com o dedo**; **dedo pinta e mistura**; **caneta: a espessura segue a pressão** (caminho da plataforma) |
| `tst_cache` (ajustada) | 13 | oráculo = `StrokeRenderer`; diferença para o caminho antigo ≤ 4 (medido 3) |
| demais 18 suítes | 320 | sem regressão (inclui `tst_architecture`, `tst_stress`, `tst_backstage`, `tst_export`) |
| **Total** | **445 + 2 pulados** | 24/24 suítes no `ctest` (a contagem inclui `initTestCase`/`cleanupTestCase`, como na Fase 2); os pulados são os geradores das fixtures, que só rodam sob demanda |

- **ASan + UBSan + LSan:** as 24 suítes, **0 relatos**. O LSan pegou um vazamento real que a suíte normal não via:
  uma ligação QML (`property real pointer: ... mouseX ...`) no controle deslizante vazava ~28 MB de rastreamento de
  ligações por execução da interface neste Qt 6.4 (comparei com a Fase 2 compilada igual: 0 vazamentos). Corrigido
  calculando a posição dentro dos sinais; depois disso, 0 vazamentos.
- **Autoteste do aplicativo** (`flippad --self-test`): **APROVADO**. Ele agora usa pincéis de fábrica numa pasta
  descartável, para que os pincéis salvos do usuário não mudem o resultado.
- **Prova de que os testes detectam defeitos** (falhas injetadas e revertidas, suíte de volta a 24/24):
  1. borracha ignorando a opacidade → pega por `tst_paint` e `tst_cache`;
  2. mistura lendo fora do recorte → **não era pega**; escrevi `theSmudgerNeverReadsOrWritesOutsideItsClip`, que pega;
  3. controlador sem aplicar a estabilização da predefinição → **não era pega**; o teste de predefinições passou a
     conferir a estabilização no motor e pega.

## 6. Medições (Release, 2 núcleos, rasterização por software, quadro 1920×1080)

`bench_stress --brush-probe`: cada pincel em 8, 40 e 120 px, 12 traços de 60 amostras com pressão variando; a mistura
roda sobre 8 faixas de tinta. Dados brutos: `docs/medicoes/v3-fase3-brush-probe.txt`.

| Pincel | 40 px: média / p95 / máx por amostra | 120 px: média / p95 / máx | refazer a camada do zero (120 px) |
|---|---|---|---|
| Caneta FlipPad (clássico) | 0,06 / 0,07 / 1,81 ms | 0,28 / 0,36 / 3,01 ms | 31,5 ms (12 traços) |
| Nanquim | 0,07 / 0,09 / 1,48 ms | 0,25 / 0,47 / 2,04 ms | 96,3 ms |
| Giz (granulado) | 0,07 / 0,08 / 1,36 ms | 0,18 / 0,49 / 1,92 ms | 67,9 ms |
| Aerógrafo (macio) | 0,09 / 0,11 / 1,65 ms | 0,35 / 0,47 / 3,26 ms | 100,7 ms |
| Dedo (mistura) | 0,05 / 0,10 / 0,15 ms | 0,15 / 0,42 / 0,69 ms | 71,3 ms (20 traços, 8 de tinta) |
| Mistura suave | 0,10 / 0,12 / 0,18 ms | 0,27 / 0,46 / 0,56 ms | 71,2 ms |

Pior caso entre os 48 pincel×tamanho: média 0,35 ms, p95 0,51 ms por amostra; o maior pico isolado foi 6,8 ms (uma
amostra, quando a máscara ao vivo cresce). Uma caneta manda ~120–240 amostras/s, então o custo cabe com folga num
quadro de 16 ms. "Refazer a camada" é o custo de abrir um projeto ou de cache frio, não do desenho ao vivo.

## 7. Compilar e testar

Igual à Fase 2 (ver [04-fase2-stage-backstage.md §7](04-fase2-stage-backstage.md)). Além disso:

```bash
./build-rel/tests/bench_stress --brush-probe                     # medição por pincel (Release)
./build/tools/flippad_shot --brush-demo --out x.png [--brushes] [--colors] [--tool smudge] [--size 420x820]
```

## 8. Limitações conhecidas

- Validado só em Linux, por software, sem GPU e sem caneta física. A inclinação só foi testada com valores sintéticos.
- Exportar/importar `.flipbrush` usa uma pasta fixa (`Documentos/FlipPad/Pincéis`); falta o seletor de arquivos do
  sistema (chega com a fase de arquivos/compartilhamento, junto com o Android/iOS).
- A mistura e o preenchimento são gravados como pixels: um projeto com muita mistura fica maior que um só de traços
  (os retalhos são comprimidos e limitados, ver §4.2).
- O preenchimento olha só a camada atual (não "todas as camadas visíveis").
- No renderizador por software do Qt 6.4 os ícones vetoriais (`Shape`) não respeitam o recorte de um `Flickable`; os
  painéis roláveis usam `layer.enabled` para recortar. Em GPU isso não é necessário, mas não foi medido.
- Sem pincéis com imagem de ponta personalizada (carregar PNG) nem dinâmica de cor (jitter); ficaram fora do pedido.

![Celular](../img/v3-pinceis-celular.png)
