# FlipPad 3D V.3 · Fase 5 — Seleção, transformação e filtros

Ambiente onde tudo abaixo foi **executado**: Ubuntu 24.04, GCC 13.3, Qt 6.4.2, CMake 3.28, Ninja, 2 núcleos, Qt Quick
por software (offscreen). **Não executado:** Windows, Android, iOS, GPU real e tela de toque/caneta física (toque e
caneta dos testes são sintéticos, pelo mesmo caminho do Qt).

![Transformação](../img/v3-transformar.png)

## 1. O que foi entregue

| Pedido | Como ficou | Onde |
|---|---|---|
| **Seleção: 4 modos** | **Automática** (cores parecidas na camada atual, tolerância 0–100, contígua ou no quadro todo), **laço**, **retângulo** (bordas nos pixels inteiros) e **elipse** (borda suavizada). Funciona no Stage e no Backstage. | `editing/SelectionMask`, `app/SelectionController` |
| **Substituir / adicionar / remover** | Opção fixa na barra (Nova, +, −) ou por gesto: **Shift** adiciona, **Alt** remove. Tocar sem arrastar (em "Nova") limpa. | idem |
| **Inverter e limpar** | Botões e atalhos (`Ctrl+Shift+I`, `Ctrl+Shift+D`), mais "Tudo" (`Ctrl+Shift+A`). | idem |
| **Mover, escala uniforme/livre, rotação** | Caixa com 8 alças de escala, alça de girar e arrasto por dentro. Uniforme por padrão; **Shift** (ou o botão 1:1) troca para livre. | `editing/TransformState`, canvas |
| **Espelhar H/V, girar 90°** | Botões da barra (em torno do pivô). | barra do Stage |
| **Ponto de ancoragem** | Alvo laranja arrastável: pivô de girar e escalar. Mover o pivô não mexe no desenho. | `TransformState::setAnchorOnCanvas` |
| **Ajuste fino por teclado** | Setas = 1 px, **Shift + setas** = 10 px, `,` `.` = girar 1°, `+` `−` = escala 1%. Enquanto transforma, as setas não trocam de quadro. | `EditorView.qml` |
| **Alinhar ao centro e às bordas** | 7 botões: esquerda, centro H, direita, topo, centro V, base e centro — alinham a caixa ao **Stage**. | `transform::align` |
| **Snapping opcional** | Ímã (ou **Ctrl** durante o arrasto): bordas e centro da caixa encaixam nas bordas e no centro do Stage; rotação de 15 em 15°; pivô encaixa no centro da caixa e do Stage. Distância de encaixe constante na **tela** (8 px, qualquer zoom). | `transform::drag` |
| **Um quadro ou vários quadros selecionados** | Com mais de um quadro selecionado na timeline aparece o botão de escopo: a **mesma seleção e a mesma matriz** valem para todos, num **só passo** do histórico. Um desenho exposto em vários quadros é editado uma vez (continua compartilhado). | `SelectionController::applyToFrames` |
| **Stage e Backstage** | A seleção, a caixa e o resultado vivem na área de trabalho inteira (coordenadas negativas incluídas). O que passar do limite da área de trabalho é cortado. | — |
| **Qualidade e pré-visualização** | Nada é gravado até **Confirmar** (✓ ou `Enter`); `Esc`, ✗, trocar de ferramenta, de quadro ou de camada, ou o desenho mudar por baixo **cancelam sem gravar**. A prévia substitui só a imagem da célula na **vista** e é refeita **a partir do original** a cada movimento (girar 10 vezes não reamostra 10 vezes). | `FrameRenderer::setPreviewOverride` |
| **Vetorial quando dá** | Se a seleção pega **todo** o desenho da célula, a transformação é uma semelhança (mover, girar, escala uniforme, espelhar) e o resultado cabe na área de trabalho, os **traços são refeitos** na nova posição com a nova largura (nitidez total). Nos outros casos, o resultado vira **pixels prontos**, reamostrados **uma vez**, só na área que muda. | `CelContent::transformed`, `editing/CelEdit` |
| **Histórico** | Confirmar = 1 passo ("Transformar", "Filtro: …", "Efeito: …", "Máscara: …", "Aplicar efeitos definitivamente"). Desfazer devolve os mesmos ponteiros de conteúdo. | `FramesCommand`, `UpdateLayerCommand`, `CompositeCommand` |
| **Filtros** | **Matiz/saturação/brilho**, **desfoque gaussiano**, **ruído** (determinístico, monocromático ou colorido, "variar"), **nitidez** e **desfoque de lente** (disco "chapado"), este **só quando o custo cabe no orçamento** (pixels × altura do disco ≤ 300 M; senão o botão Aplicar fica desligado e aparece o aviso). | `drawing/Filters`, `qml/FilterPanel.qml` |
| **Prévia, confirmar ou cancelar** | Ao escolher um filtro a prévia aparece no Stage; os controles deslizantes atualizam ao vivo; Aplicar / Cancelar (fechar o painel também cancela). | idem |
| **Cadeia não destrutiva + aplicar definitivamente** | **Sem seleção**, o filtro vira um **efeito da camada** (até 16 em cadeia): o desenho não muda; cada efeito pode ser ligado/desligado ou removido; **"Aplicar definitivamente"** grava o resultado como pixels prontos em todos os quadros da camada e esvazia a cadeia, num passo. **Com seleção**, o filtro age só dentro dela (pixels prontos). | `Layer::effects`, compositor |
| **Mesclagem** | Normal, Multiplicar, Tela e **Adicionar** (já da fase 4, com Sobrepor, Escurecer e Clarear) — valem em vista, miniaturas, exportação e conta-gotas. | `LayerComposite` |
| **Máscaras (recorte, alfa, luminância)** | **Recorte**: a camada só aparece onde a camada-base (a primeira sem máscara abaixo) tem tinta. **Alfa / Luminância**: a camada logo abaixo vira a máscara (e deixa de aparecer sozinha). A camada de baixo de todas não usa máscara. Escolhidas no painel de filtros. | `composeLayers`, `applyMask` |
| **Formato** | **v4**: `effects` e `mask` na camada, gravados só quando diferem do padrão. v1–v3 continuam abrindo; regravados mudam só o número da versão. | `persistence` |

![Seleção](../img/v3-selecao.png)
![Filtros](../img/v3-filtros.png)

## 2. Como usar

| Ação | Mouse / caneta | Toque | Teclado |
|---|---|---|---|
| Ferramenta seleção | botão ⬚ (painel de ferramentas) | idem | `M` |
| Modo | varinha, laço, retângulo, elipse (barra embaixo do Stage) | idem | — |
| Adicionar / remover | Shift / Alt durante o gesto, ou + / − na barra | + / − na barra | — |
| Tudo / inverter / limpar | botões | idem | `Ctrl+Shift+A` / `I` / `D` |
| Transformar | botão de caixa (ferramentas ou barra) | idem | `Ctrl+T` |
| Mover / escalar / girar / pivô | arrastar dentro / alças / bolinha azul / alvo laranja | idem | setas, `Shift`+setas, `,` `.`, `+` `−` |
| Escala livre / encaixe | Shift / Ctrl durante o arrasto, ou botões 1:1 e ímã | botões | — |
| Confirmar / cancelar | ✓ / ✗ | idem | `Enter` / `Esc` |
| Filtros e efeitos | botão ✦ (ferramentas) | idem | `Esc` cancela |

## 3. Arquitetura (o que mudou)

```
domain ────► Layer.effects (EffectType, LayerEffect) e Layer.mask; CelContent::transformed (vetorial, semelhança)
drawing ───► Filters (HSB, gaussiano exato até σ=4 e 3 caixas acima, ruído por posição, nitidez, lente por somas
             acumuladas; alcance, espalhamento e custo); LayerComposite: composeLayers (efeitos, máscaras, mesclagem)
             + EffectCache (LRU 96 MiB e caminho incremental do traço ao vivo)
editing ───► NOVO módulo (domínio + desenho, sem Qt Quick): SelectionMask (Alpha8, 4 modos, operações, inverter,
             contorno, transformar), TransformState (matriz, alças, arrasto, encaixe, alinhar), FloatingSelection
             (buraco + conteúdo solto, composição a partir do original), filterWithinSelection, CelEdit (confirmar)
rendering ─► FrameRenderer: prévia (override da célula), rascunho de efeitos, efeitos ao vivo incrementais,
             affectedRect; DrawingCanvasItem: modo Edit (repasse do ponteiro) e sobreposição (formigas, caixa, alças)
stage ─────► StageViewport: modo Edit, EditOverlay, cursor
export ────► mesma composição (efeitos e máscaras entram na exportação)
persistence► formato v4 (validação estrita: tipo, faixa de cada parâmetro, até 16 efeitos, máscara conhecida)
app ───────► SelectionController (novo, 2 arquivos); StageController: ferramentas "select" e "transform";
             TimelineController: combinar recusa camadas com efeitos/máscaras; EditorController inalterado (683/700)
qml ───────► FilterPanel novo; barra de seleção/transformação no CanvasView; ToolPanel em 2 colunas; atalhos
```

- **Regras testadas** (`tst_architecture`): `editing` só depende de `domain` e `drawing`; o domínio continua sem tipos
  de imagem; QML continua com **7 funções JS** (nenhuma nova: tudo por expressões e chamadas ao C++).
- **Prévia nunca vaza**: override e rascunho de efeitos só entram na vista (`surfacesOf(view = true)`); composição
  limpa, miniaturas, exportação e arquivo nunca os veem (testado).

## 4. Decisões tomadas (validar se discordar)

1. **A seleção é estado de edição, não documento**: não entra no histórico nem no arquivo; vale para qualquer quadro e
   camada (é uma área do quadro) e continua ao trocar de quadro. Depois de transformar, **acompanha o desenho**.
2. **A seleção automática olha só a camada atual** (não a imagem composta), para "pegar o desenho desta camada".
3. **Transformar sem seleção = todo o desenho da camada no quadro** (sem contorno, só a caixa).
4. **Vetorial x pixels** (§1): vetorial só quando não há perda possível; senão pixels prontos, reamostrados uma vez
   por confirmação (duas confirmações seguidas reamostram duas vezes — o vetorial evita isso no caso mais comum).
5. **Vários quadros** usam a mesma máscara e a mesma matriz (a caixa vem do conteúdo do quadro atual). A prévia mostra
   só o quadro atual; os outros mudam ao confirmar.
6. **Filtro com seleção é destrutivo (com prévia); sem seleção vira efeito de camada não destrutivo.** O painel deixa
   escolher "Na seleção" / "Na camada" quando há seleção. Efeitos de camada valem para **todos os quadros** dela.
7. **Máscaras ficam no painel de filtros** (junto da cadeia de efeitos), não no painel de camadas.
8. **Combinar camadas recusa** se alguma das duas tiver efeitos ou máscara ("aplique ou remova antes"): combinar
   mudaria o resultado sem aviso.
9. **Orçamento do desfoque de lente**: 300 M de operações (pixels × (2r+1)), sobre a área que o filtro realmente
   percorre (tinta da célula + alcance, dentro da seleção quando for o alvo). Acima disso, sem prévia e sem aplicar.
10. **Formato v4** com validação estrita (valor fora da faixa, tipo desconhecido, mais de 16 efeitos ou máscara
    desconhecida = arquivo recusado com mensagem). Fixture v4 congelada em `tests/data/v4/efeitos.flippad.json`.
11. **Cancelar é o padrão seguro**: trocar de ferramenta/quadro/camada durante a transformação **descarta** (só
    Confirmar grava).
12. **Painel de ferramentas em 2 colunas** no layout largo (104 px): as 10 ferramentas cabem mesmo com o Stage baixo.

## 5. Testes executados

| Suíte | Casos | O que cobre |
|---|---|---|
| `tst_editing` (nova) | 18 | retângulo/elipse/laço, substituir/adicionar/remover, Backstage; inverter/limpar/tudo/área; **contorno conferido aresta por aresta** contra a definição (máscaras aleatórias); seleção automática (tolerância, contígua x global, vazio); matriz, pivô, espelho e alças; arrasto (mover, uniforme, livre, borda, sem inverter, depois de girar, rotação e encaixe de 15°); encaixe e alinhamento no Stage; conteúdo flutuante (cópia exata em translação inteira, buraco, Backstage, corte no limite); HSB preserva alfa; **gaussiano contra o exato** (σ 1–12); ruído determinístico e só onde há tinta; nitidez e lente (disco, orçamento); **filtro na seleção nunca muda fora dela**; cadeia cresce e é cacheada; **efeitos ao vivo incrementais = cálculo completo** (25 amostras, cadeia com todos os tipos); máscaras recorte/alfa/luminância |
| `tst_selection` (nova) | 20 | gestos reais pelo controlador; seleção automática na camada atual; **prévia sem gravar e confirmação em 1 passo**, nada muda fora da seleção nem na outra camada, desfazer/refazer exatos; cancelar por botão, ferramenta, quadro e desfazer; camada vazia/bloqueada/oculta; **vetorial** (traços refeitos, largura) x **pixels** (seleção parcial, escala livre); alças, Shift, Esc no meio do arrasto, alinhar, espelhar, encaixe; **Backstage** e corte no limite; **vários quadros em 1 passo** e desenho compartilhado editado uma vez; filtros na seleção (fora idêntico, 3 filtros combinados, alfa preservado, desfazer); cancelar e orçamento da lente (quadro 4000×3000); **cadeia de efeitos** (rascunho só na vista, ligar/desligar, remover, aplicar definitivamente em todos os quadros, desfazer); máscaras e recusa de combinar; efeitos e máscaras salvos e reabertos; **traço ao vivo numa camada com efeito = cálculo completo**; **160 operações aleatórias** (outras camadas nunca mudam; desfazer tudo volta ao início); desenho grande |
| `tst_ui` (ampliada) | 48 (eram 46) | selecionar com o mouse no canvas real, transformar com teclado (setas não trocam de quadro), `Enter`, girar pela alça da tela, `Esc` cancela, espelhar e confirmar pela barra, atalhos de seleção; painel de filtros: efeito na camada, ligar/desligar, aplicar definitivamente, cancelar, fechar o painel cancela, máscara de recorte |
| `tst_compat` (ampliada) | 25 + 4 pulados | **fixture v4 congelada** (SHA-256), abre com efeitos/máscaras/transformação vetorial intactos, escritor v4 estável (JSON e fluxo), mesma imagem depois de reabrir, **arquivos hostis recusados** (tipo, faixa, quantidade, máscara, campo faltando), campos v4 ignorados num v3 |
| demais 23 suítes | 409 | sem regressão |
| **Total** | **520 + 4 pulados** | **27/27 suítes** no `ctest` (contagem com `initTestCase`/`cleanupTestCase`); os pulados são os geradores das fixtures |

- **ASan + UBSan + LSan:** as 27 suítes, **0 relatos**.
- **Autoteste do aplicativo** (`flippad --self-test`): **APROVADO**.
- **Prova de que os testes detectam defeitos** (falhas injetadas e revertidas, script em `/tmp`, não entregue):
  1. buraco não aberto ao soltar a seleção → pego (`tst_editing`, `tst_selection`);
  2. filtro ignorando a seleção (cobertura 255 em tudo) → pego nas duas suítes. (A primeira tentativa — pular só o
     atalho de cobertura 0 — não era defeito: misturar com cobertura 0 devolve o original.)
  3. escopo de vários quadros ignorado → pego;
  4. efeitos ao vivo sem ler a vizinhança → pego (`tst_editing`);
  5. vetorial sem escalar a largura → pego;
  6. trocar de quadro sem cancelar → pego;
  7. vetorial mesmo saindo da área de trabalho → **não era pego**; o teste do Backstage foi reforçado e agora pega;
  8. combinar camadas com efeitos → pego.
- **Defeitos achados pelos testes novos antes da entrega:** (a) o contorno da seleção **perdia as bordas verticais no
  Backstage** (y negativo usado como "fechado") — corrigido; (b) o desfoque gaussiano por 3 caixas errava até **29/255**
  com σ = 1 — raios pequenos (σ ≤ 4) passaram a usar o núcleo gaussiano exato (erro 0; acima, ≤ 4/255).

## 6. Medições (Release, 2 núcleos, quadro 1920×1080, área de trabalho 5760×3240)

`bench_stress --frames 12 --edit-probe` — dados brutos em `docs/medicoes/v3-fase5-edit-probe.txt`. Quadro 1 com 300
traços de 4 a 40 px; 11 quadros com 40.

| Operação | Tempo |
|---|---|
| Selecionar retângulo 1600×900 / elipse 1200×800 (máscara + contorno) | 38 / 33 ms |
| Seleção automática contígua / global | 58 / 94 ms |
| Inverter (com contorno) | 47 ms (era 363 ms antes de reescrever o contorno) |
| Começar a transformar metade do quadro | 6 ms |
| **Prévia a cada movimento** (girar + escalar metade do quadro, a partir do original) | média **4,0 ms**, máx 4,8 ms |
| Confirmar por pixels (1 quadro) | 84 ms |
| Desenho inteiro girado 30° e 80%: começar + prévia / confirmar (**vetorial**: 300 traços refeitos, 0 pixels prontos) | 52 / 12 ms (+ 237 ms para rasterizar os traços refeitos na primeira composição) |
| Confirmar a mesma transformação em 12 quadros (1 passo) | 213 ms |
| Filtros na seleção 1200×800 (prévia ≈ aplicar): HSB / gaussiano r12 / ruído / nitidez / lente | 47 / 74 / 18 / 52 / 46 ms |
| Efeito na camada, compor o quadro frio → quente (cache): HSB / gaussiano / ruído / nitidez / lente | 68 / 119 / 25 / 106 / 85 → 1,1–1,6 ms |
| **Traço ao vivo numa camada com desfoque r8**, repintar a região suja por amostra | antes **109 ms**; agora p50 **2,0 ms** (o 1º toque da caneta refaz tudo: ~110 ms) |
| Traço ao vivo sem efeito (referência) | 0,01 ms |
| Aplicar definitivamente o desfoque em 12 quadros | 1,2 s |

## 7. Compilar e testar

Igual às fases anteriores. Além disso:

```bash
./build-rel/tests/bench_stress --frames 12 --edit-probe
./build/tools/flippad_shot --select-demo | --transform-demo | --filter-demo [--size 420x820] --out x.png
```

## 8. Limitações conhecidas

- Validado só em Linux, por software, sem tela de toque nem caneta física.
- A prévia de "vários quadros" mostra só o quadro atual.
- Pixels prontos reamostram (bilinear) a cada confirmação; o caminho vetorial só vale para o desenho inteiro com
  semelhança. A textura de papel de um pincel com grão fica presa ao papel (não gira junto no vetorial).
- Não há ferramenta para mover só o contorno da seleção (sem o desenho) nem para editar a máscara com pincel.
- Filtros dentro da seleção são destrutivos (por decisão, §4.6); não destrutivo é o efeito de camada.
- "Aplicar definitivamente" em muitos quadros bloqueia a interface (1,2 s para 12 quadros de 1080p), sem barra de
  progresso. Efeitos pesados deixam a primeira passada da reprodução mais lenta (depois, cache de 96 MiB).
- O primeiro toque da caneta numa camada com efeito refaz o efeito inteiro (~110 ms em 1080p com desfoque r8).
- Máscaras sem inversão e sem pintura própria; a camada de baixo de todas não usa máscara.

![Celular](../img/v3-transformar-celular.png)
