# FlipPad 3D V.3 · Fase 1 — Arquitetura alvo, modelo de dados e migração

**Status: PROPOSTA para validação.** Nada aqui, além das preparações listadas no fim, foi implementado. O que é medido está no
diagnóstico (`01-diagnostico.md`); o que é decisão está marcado como **ADR**.

## 1. Restrições (do pedido) que governam tudo

Qt 6 + C++20 + QML + CMake; **preservar o motor Flipbook**; app **exclusivamente de animação quadro a quadro**: sem editor de vídeo
genérico, sem faixas independentes de vídeo, sem keyframes nem gravação de performance; **cada quadro é uma unidade**; as linhas da
timeline são **camadas** e as células são **desenhos**; a interface **não contém a lógica** dos motores.

## 2. Vocabulário (interpretação de trabalho — precisa de confirmação)

O pedido cita **Stage** e **Backstage** sem defini-los (a especificação v0.1 e o histórico do projeto também não). Adoto, inspirado
no vocabulário do Procreate Dreams:

| Termo | Significado adotado | Efeito na arquitetura |
|---|---|---|
| **Stage** (palco) | O **quadro** da animação: o retângulo que é reproduzido, exibido nas miniaturas e exportado (tamanho, fundo, proporção) + a **vista** de edição (zoom, pan, rotação) | módulo `stage`; `StageSettings` no projeto; `StageView` só em memória |
| **Backstage** (bastidores) | A área **fora do quadro**, no mesmo espaço de coordenadas, onde o desenho pode existir (rascunho, elementos que entram/saem do quadro) e **não** é exportado | `WorkspaceSettings` (margens do espaço de trabalho); raster, camada ao vivo e compositor passam a trabalhar no retângulo do espaço de trabalho, recortando no quadro só para saída |

Se "Backstage" for a **tela de gestão de projetos** (galeria, novo, abrir, duplicar, exportar), nada do modelo de dados muda: isso é
o módulo `library` do plano (fase F8), separado da área fora do quadro. Para evitar a ambiguidade, os módulos se chamam `stage`,
`workspace` (dentro de `stage`) e `library`.

**Pergunta de validação:** a leitura acima (Backstage = área de desenho fora do quadro) é a pretendida?

## 3. Arquitetura em camadas

```mermaid
flowchart TB
    QML["QML — telas: Stage, Timeline, Painéis, Biblioteca (só apresentação)"]
    subgraph APP["app — fachadas QObject para o QML (sem regra de negócio)"]
        EC["EditorController (existente → fachada fina)"]
        SC["StageController (novo)"]
        TC["ToolController (novo)"]
        TLC["TimelineController (novo)"]
        LC["LibraryController (novo)"]
        XC["ExportController (novo)"]
        GI["GestureInterpreter (novo)"]
    end
    subgraph ENG["Motores — C++ puro, testáveis sem QML"]
        ST["stage (novo): vista, espaço de trabalho, onion"]
        TO["tools (novo): ITool, pincel v2, preenchimento, formas"]
        SE["selection e transform (novos)"]
        FI["filters (novo)"]
        DR["drawing (evolui): camada ao vivo esparsa, cache de rasters"]
        RE["rendering (divide): compositor FrameRenderer"]
        HI["history (existente + comandos novos)"]
        AN["animation (existente)"]
        TL["timeline (existente, ganha a grade)"]
        EX["export (novo)"]
    end
    subgraph DATA["Dados e arquivos"]
        DO["domain (existente + extensões aditivas)"]
        PE["persistence (v1 vira importador; novo store .flipad)"]
    end
    QML --> APP
    APP --> ENG
    ENG --> DATA
```

### 3.1 Reaproveitar, evoluir, criar

| Módulo | Destino | O que muda |
|---|---|---|
| `domain` (`Scene`, `Layer`, `AnimationFrame`, `CelContent`) | **Reaproveitar** + extensões aditivas | campos novos com padrão que reproduz o comportamento atual (seção 5) |
| `history` | **Reaproveitar** | comandos novos; limite por **bytes** além do limite por contagem |
| `animation` (`PlaybackController`) | **Reaproveitar** sem mudança de contrato | — |
| `timeline` (`TimelineModel`, `LayerListModel`) | **Reaproveitar** como base | ganha `TimelineGridModel` (camadas × quadros) |
| `drawing` (`ContentRasterCache`, `LruImageCache`, rasterizador, derivação incremental) | **Evoluir** | cache por retângulo de espaço de trabalho; camada ao vivo esparsa; `DrawingEngine` vira executor de `ITool` |
| `rendering` | **Dividir** | compositor (`FrameRenderer`) fica como motor; `DrawingCanvasItem`/`ThumbnailItem` viram adaptadores Quick em módulo de UI |
| `persistence` | **Evoluir** | `ProjectSerializer` (JSON v1) vira **importador legado**; entra o store `.flipad` e o migrador |
| `app` (`EditorController`, `EditorSession`) | **Dividir** | `EditorController` vira fachada fina que mantém os nomes usados pelo QML; lógica nova em controladores focados |
| `stage` | **Criar** | `StageSettings`, `WorkspaceSettings`, `StageView` (zoom/pan/rotação/ajuste, conversões de coordenadas), `OnionSkinSettings` |
| `tools` | **Criar** | `ITool`, `ToolContext`, `ToolRegistry`, motor de pincel v2, preenchimento, formas, conta-gotas |
| `selection`, `transform` | **Criar** | geometria de seleção, teste de acerto em traços/máscaras, `Transform2D` aplicado a conteúdo |
| `filters` | **Criar** | `IFilter`, `FilterSpec`, `FilterStack`, implementações em CPU, cache por (conteúdo, parâmetros) |
| `gestures` | **Criar** | `GestureInterpreter`: máquina de estados sobre eventos de ponteiro → mudanças de vista e intenções |
| `export` | **Criar** | `OfflineRenderer`, `IExporter` (PNG em sequência, GIF), `ExportJob` assíncrono |
| `library` | **Criar** | catálogo de projetos: metadados, miniaturas, duplicar/renomear/excluir/importar/exportar |

### 3.2 Regras de dependência (testadas)

Hoje, **medidas e impostas por `tst_architecture`**: `domain → nada`; `drawing, history, animation, timeline, persistence → domain`;
`rendering → domain, drawing`; `app → todos`; módulos de motor nunca incluem Qt Quick/QML; o domínio não inclui pintura/janela;
QML sem E/S/rede/código dinâmico e com no máximo 8 funções JS; `EditorController` não cresce (≤ 700 linhas no `.cpp`, ≤ 240 no `.h`).

Alvo da V.3 (a regra é atualizada **junto** com o módulo que a exige, por decisão explícita):

```
domain: {}                      stage: {domain}                 selection: {domain}
transform: {domain, selection}  drawing: {domain, stage}        filters: {domain, drawing}
tools: {domain, drawing, stage, selection, transform}           history: {domain, selection, transform, filters}
animation: {domain}             timeline: {domain}              persistence: {domain}
rendering: {domain, drawing, stage, filters}                    export: {domain, drawing, rendering}
gestures: {stage}               library: {domain, persistence}  app: {todos}
```

## 4. ADRs (decisões propostas)

| ADR | Decisão | Alternativas descartadas | Consequência |
|---|---|---|---|
| 1 | A célula é uma **lista imutável de operações** (`StrokeOp`, `RasterPatchOp`), em cadeia, como hoje | duas classes de conteúdo (vetor × raster); só raster | a derivação incremental e o compartilhamento por ponteiro continuam valendo; filtros e preenchimento "assados" viram `RasterPatchOp`; `strokes()` vira visão filtrada durante a transição |
| 2 | Stage e Backstage são **retângulos no mesmo espaço de coordenadas** (sem telas separadas); vista em C++ | área fora do quadro como "camadas de rascunho" | traços fora do quadro são dados normais; saída recorta no quadro |
| 3 | Contêiner **`.flipad` = SQLite embutido** (amálgama, domínio público), esquema versionado | pacote ZIP + JSON; Qt SQL | gravação incremental e atômica, carregamento sob demanda, integridade; sem plugin de driver no Android/iOS |
| 4 | Migração **não destrutiva e lado a lado**, verificada por renderização | converter no lugar | o `.flippad.json` original nunca é tocado |
| 5 | Filtros como **efeitos de camada estáticos** (sem keyframes) + "assar" | animar parâmetros por quadro | cumpre "sem keyframes"; efeito vale para a camada toda, ou é assado numa célula |
| 6 | Ferramentas atrás de `ITool`; QML só encaminha eventos | lógica de ferramenta no QML | testável sem interface; motor v1 do pincel **congelado** (pixel idêntico) |
| 7 | Controladores focados; `editor` continua existindo como fachada | reescrever o QML | migração gradual sem quebrar `tst_ui` |
| 8 | Histórico com **orçamento de bytes** | só contagem | conteúdo raster não estoura a memória |
| 9 | Exportação própria primeiro (PNG em sequência, GIF); vídeo depois | FFmpeg já | adia a decisão de FFmpeg/codec para uma fase própria |
| 10 | `hold` continua **por quadro**; "segurar" um desenho por camada = o mesmo `CelContent` em quadros consecutivos (a grade mostra como um bloco) | duração por célula | nenhuma faixa independente de tempo |

## 5. Modelo de dados V.3

```mermaid
classDiagram
    class Project {
      +ProjectInfo info
      +StageSettings stage
      +WorkspaceSettings workspace
      +OnionSkinSettings onion
      +Scene scene
    }
    class StageSettings {
      +int width
      +int height
      +Color background
      +double pixelAspect
      +int fps
    }
    class WorkspaceSettings {
      +int marginLeft
      +int marginTop
      +int marginRight
      +int marginBottom
    }
    class OnionSkinSettings {
      +int framesBefore
      +int framesAfter
      +double opacityFalloff
      +Color tintBefore
      +Color tintAfter
      +Scope scope
    }
    class Layer {
      +LayerId id
      +string name
      +LayerKind kind
      +bool visible
      +bool locked
      +double opacity
      +BlendMode blendMode
      +FilterSpec effects
    }
    class Frame {
      +FrameId id
      +int hold
    }
    class CelContent {
      +ContentId id
      +Rect bounds
      +Op ops
    }
    class Op
    class StrokeOp
    class RasterPatchOp
    Project "1" --> "1" Scene
    Scene "1" --> "*" Layer
    Scene "1" --> "*" Frame
    Frame "1" --> "*" CelContent : célula por camada
    CelContent "1" --> "*" Op
    Op <|-- StrokeOp
    Op <|-- RasterPatchOp
```

| Entidade | Hoje | V.3 | Padrão na migração do v1 |
|---|---|---|---|
| `AnimationSettings` | `canvasWidth/Height`, `framesPerSecond` | vira `StageSettings` (+ fundo, proporção de pixel) | largura/altura/fps iguais; fundo = papel atual; proporção 1 |
| espaço de trabalho | não existe (raster recortado ao canvas) | `WorkspaceSettings` (margens, em pixels) | **margens 0**: comportamento idêntico ao de hoje |
| `Layer` | id, nome, tipo, visível, trava, opacidade | + `blendMode`, + `effects` | `Normal`, lista vazia |
| `AnimationFrame` | id, `hold`, células | **inalterado** | igual |
| `CelContent` | lista de `Stroke` (+ caixa dos traços) | lista de `Op`; `StrokeOp` embrulha o `Stroke` atual | uma `StrokeOp` por traço, mesmos ids e ordem |
| `BrushSettings` | ferramenta, cor, largura, pressão | + opacidade, dureza, espaçamento, `brushEngineVersion`, `presetId` | opacidade 1, dureza do motor v1, `brushEngineVersion = 1` |
| onion skin | 1 antes + 1 depois, camada ativa, fixo | `OnionSkinSettings` | 1/1, camada ativa, sem tinta (igual a hoje) |
| metadados | nome do arquivo | `ProjectInfo` (título, criado/modificado, versão do programa) | título = nome do arquivo; datas = data do arquivo |
| seleção, área de transferência, vista | não existem | **só sessão** (não persistem), vista opcional no arquivo | — |

Notas de projeto:
- **Ids nunca se reutilizam**; os alocadores continuam depois do maior id carregado (já coberto em `tst_compat`).
- **Coordenadas**: o espaço é o do quadro `(0,0)–(W,H)`; o espaço de trabalho é o quadro mais as margens (origem pode ser negativa).
  `CelRaster.origin` (já existente) aceita origem negativa; o que muda é que o recorte deixa de ser o canvas.
- **Camada ao vivo esparsa**: em vez de um buffer do tamanho do espaço de trabalho, o traço ao vivo é desenhado numa sobreposição
  por blocos; "caneta no papel" passa a custar O(1). Pincel normal = sobreposição; borracha = cópia sob demanda só dos blocos tocados.

## 6. Onde mora cada recurso

| Recurso | Módulo (motor) | Fachada | Histórico | Persistência |
|---|---|---|---|---|
| Stage e vista | `stage` | `StageController` | — (a vista não é desfeita) | vista opcional |
| Backstage / espaço de trabalho | `stage` + `drawing` + compositor | `StageController` | — | `WorkspaceSettings` |
| Ferramentas de desenho | `tools` | `ToolController` | `SetCelCommand` (existente) | `StrokeOp`, presets |
| Preenchimento, formas | `tools` | `ToolController` | `SetCelCommand` | `RasterPatchOp` / `StrokeOp` |
| Timeline Flipbook (grade) | `timeline` | `TimelineController` | comandos de células (vários de uma vez) | — |
| Seleção | `selection` | `ToolController` | — (sessão) | — |
| Transformação | `transform` | `ToolController` | `TransformCelsCommand` (novo) | conteúdo novo |
| Filtros | `filters` | `ToolController` | `UpdateLayerCommand` / `ApplyFilterCommand` | `Layer.effects` / `RasterPatchOp` |
| Gestos | `gestures` | `StageController` | desfazer/refazer por gesto → `UndoStack` | — |
| Exportação | `export` | `ExportController` | — | presets no projeto |

## 7. Formato `.flipad`

Contêiner proposto (ADR-3): um banco **SQLite** de arquivo único, com `application_id` próprio e `user_version` = versão do esquema.

```
meta(key, value)                      formato, versão do esquema, criado com (versão do programa), datas, título
project(json)                         stage, workspace, onion, presets de exportação, vista (pequeno e versionado)
layers(id, position, json)            camadas e efeitos
frames(id, position, hold)            quadros
cels(frame_id, layer_id, content_id)  células
contents(id, kind, bounds, parent_id, ops)   operações compactadas (traços como no v1, sem base64)
blobs(hash, codec, bytes)             rasters/imagens deduplicados por SHA-256
thumbs(frame_id, png)                 cache reconstruível
```

Ganhos sobre o JSON: **gravação incremental** (só o que mudou: viabiliza autosave frequente), **atômica** por transação,
**carregamento sob demanda** (rolar 1000 quadros não exige tudo em RAM), verificação de integridade (`PRAGMA integrity_check`),
tabelas desconhecidas preservadas ao regravar, sem base64 (+33%). Riscos: pastas sincronizadas na nuvem (usar a área privada do
app e `journal_mode=DELETE`; exportar = copiar o arquivo) e a dependência (SQLite embutido, sem plugins do Qt).

**Autosave e recuperação (fase F2):** cópia incremental para `<projeto>.autosave` após um intervalo sem edição; salvar de verdade
grava o principal e apaga o autosave; ao abrir, um autosave mais novo oferece recuperar. Fechar com alterações pergunta antes.

## 8. Estratégia de migração

**Regras de evolução do formato (valem desde já):**
1. Toda mudança de forma ou de significado **sobe a versão**; versões futuras são **recusadas** (nunca perdem dados em silêncio).
2. **Nunca se acrescentam campos ao v1** (o leitor v1 ignora campos desconhecidos). `tst_compat` quebra se a forma do v1 mudar.
3. Campos novos sempre com **padrão** que reproduz o comportamento anterior.
4. O programa **grava só a versão mais nova** e **lê todas as anteriores**, para sempre.
5. Cada versão tem **fixtures congeladas** (`tests/data/vN`), conferidas por SHA-256.

**Caminho:** `.flippad.json` (v1) → modelo lógico v2 (em memória) → `.flipad` (SQLite).

```
abrir v1 → ler e validar (leitor v1, intocado) → migrar v1→v2 (função pura: preenche padrões) →
verificar (renderizar todos os quadros do v1 e do migrado e comparar; relatório de avisos) →
oferecer "Salvar como .flipad" (o v1 original NUNCA é alterado nem apagado)
```

- **Não destrutiva**: o arquivo original fica ao lado; o novo é outro arquivo; um `.bak` extra do original é feito antes de qualquer
  regravação do mesmo nome.
- **Verificável**: a verificação por renderização compara os pixels do modelo v1 e do migrado **na mesma execução** (sem hashes de
  pixel entre plataformas, que variam com a versão do Qt).
- **Reversível**: como o original permanece, desfazer a migração é apagar o `.flipad`.
- **Avisos**: p.ex. traços com pontos fora do quadro (viram conteúdo de Backstage se o espaço de trabalho for ativado).
- Migrações futuras (v2→v3…) seguem a mesma cadeia de funções puras, testadas contra as fixtures de cada versão.

## 9. Riscos de compatibilidade

| # | Risco | Prob. | Impacto | Mitigação / teste |
|---|---|---|---|---|
| C1 | Programa antigo descarta campos novos em silêncio (leitor v1 ignora desconhecidos) | Média | Alto | regra 2 + `tst_compat` (forma do v1 congelada) + recusa de versão futura |
| C2 | Nomes `.flipad` × `.flippad.json` coexistindo | Média | Baixo | `.flipad` só o novo; `.flippad.json` só importação; associação de arquivo e MIME na F2 |
| C3 | Colisão de ids após migrar | Baixa | Alto | alocadores depois do maior id (`tst_compat`) |
| C4 | Traços antigos passam a ter outro pixel quando o pincel evoluir | Média | Alto | `brushEngineVersion = 1` congelado; teste de renderização por versão, na mesma execução |
| C5 | Conteúdo fora do quadro de projetos v1 aparece ao ativar o Backstage | Média | Baixo | margens 0 por padrão; aviso na migração |
| C6 | `CelContent::strokes()` → `ops()` quebra consumidores (persistência, renderizador, testes) | Alta | Médio | adaptador durante a transição; troca numa fase só, com `tst_stress`/`tst_compat` |
| C7 | SQLite em pasta sincronizada na nuvem | Média | Alto | área privada, `journal_mode=DELETE`, exportar = copiar |
| C8 | Qt 6.2 (AppImage) × 6.5 (Windows/Android) | Média | Médio | CI com as duas versões; nada novo sem passar nas duas |
| C9 | Histórico por contagem com conteúdo raster | Média | Alto | orçamento de bytes (ADR-8) + teste de estresse de memória |
| C10 | Divisão do `EditorController` quebra o QML | Média | Médio | fachada `editor` mantém os nomes; `tst_ui` como rede |
| C11 | Confusão entre `hold` e blocos da grade | Média | Médio | grade deriva blocos da identidade do conteúdo; `hold` segue por quadro |

## 10. Preparações implementadas nesta fase (e só elas)

1. `tests/data/v1/*` — duas fixtures **congeladas** do formato v1 (mínima e típica) + `tst_compat` (10 casos): abertura exata,
   estabilidade do gravador v1, pixels iguais após salvar e reabrir, alocadores de ids, recusa de versões futuras, política de campos
   desconhecidos, integridade por SHA-256. `.gitattributes` impede conversão de fim de linha nas fixtures.
2. `tst_architecture` (9 casos) — as regras da seção 3.2, **com prova de que falham quando violadas**.
3. `bench_stress --canvas-probe` — a medição da seção 6 do diagnóstico.
4. Correção do aviso do compilador (`[[maybe_unused]]`).
