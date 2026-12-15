# FlipPad 3D V.3 · Plano de fases

**Status: PROPOSTA.** Nenhuma fase além das preparações da Fase 1 foi iniciada. Cada fase só começa depois da validação da anterior;
cada uma termina com: compila do zero, **todos** os testes passando (incluindo `tst_compat` e `tst_architecture`), medições antes/depois
e relatório. Detalhes e justificativas: `01-diagnostico.md` e `02-arquitetura.md`.

## Ordem e por quê

1. **Dados antes de recursos** (F2): a V.3 aumenta a quantidade e a complexidade do que o usuário cria; hoje fechar sem salvar perde tudo.
2. **Fundações do motor antes das ferramentas** (F3): o espaço de trabalho (Backstage) muda o raster, a camada ao vivo e o compositor;
   ferramentas escritas antes teriam de ser refeitas.
3. **Ferramentas antes de seleção/transformação/filtros** (F4 → F6/F7): eles dependem de `ITool` e das operações de célula.
4. **Timeline em grade depois das ferramentas** (F5): exige seleção de células e a divisão do `EditorController`.
5. **Exportação e biblioteca por último entre os recursos** (F8): consomem tudo que vem antes.

## Fases

| Fase | Escopo | Módulos | Critérios de aceite (verificáveis) | Não inclui |
|---|---|---|---|---|
| **F2 — Dados seguros e `.flipad`** | store SQLite embutido; `ProjectInfo`; migrador v1→v2 com verificação por renderização; "abrir legado → salvar como `.flipad`"; autosave e recuperação; aviso ao fechar com alterações; histórico por bytes (infraestrutura) | `persistence`, `domain` (info/versão), `app`, CI (4 plataformas) | todas as fixtures v1 migram e **renderizam pixel a pixel iguais**; matar o processo durante a gravação nunca perde o último salvo (falha injetada); fuzz de `.flipad` corrompido sem travar; abrir 1000 quadros sob demanda com RSS menor que hoje; `tst_compat` v1 intacto; CI verde em Linux/Windows/Android | Backstage, ferramentas novas |
| **F3 — Stage e Backstage** | módulo `stage` (`StageSettings`, `WorkspaceSettings`, `StageView`); vista em C++ (zoom, pan, rotação, ajuste) tirando o `fit` do QML; gestos de **vista** (pinça, pan, rotação); raster/compositor por retângulo de espaço de trabalho, saída recortada no quadro; **camada ao vivo esparsa**; `OnionSkinSettings` (modelo) | `stage`, `drawing`, `rendering` (divisão), `app` | caneta no papel **< 4 ms em 2732×2048 e < 8 ms em 4096×4096** (`--canvas-probe`, mesmo equipamento da linha de base); conteúdo fora do quadro visível no Backstage e **ausente** na reprodução/miniaturas; projetos v1 idênticos com margens 0; conversões de coordenadas ida e volta exatas (teste de propriedade) | ferramentas novas, filtros |
| **F4 — Ferramentas e pincel v2** | `tools` (`ITool`, `ToolRegistry`); porte de pincel/borracha **pixel a pixel idêntico** (motor v1 congelado); presets (tamanho, opacidade, dureza, suavização); preenchimento, formas, conta-gotas; `ToolController` | `tools`, `drawing`, `history`, `app` | renderização dos projetos v1 idêntica; cada ferramenta com testes unitários e de histórico; latência caneta→imagem não pior que a linha de base (5,3 ms); presets persistidos no `.flipad` | seleção, filtros |
| **F5 — Timeline Flipbook em grade** | `TimelineGridModel` (linhas = camadas, colunas = quadros); seleção de células/intervalos; copiar, colar, duplicar, limpar, estender (comandos com várias células); blocos de "hold" derivados da identidade do conteúdo; onion configurável na interface; **divisão do `EditorController`** | `timeline`, `history`, `app`, QML | desfazer/refazer em lote exato (como `tst_stress`); `tst_ui` verde; `EditorController` abaixo da catraca; nenhuma lógica nova no QML | faixas independentes de tempo, keyframes |
| **F6 — Seleção e transformação** | `selection`, `transform`: retângulo e laço; mover/escalar/girar; copiar/colar/apagar; pré-visualização **não destrutiva**; vetor primeiro, depois `RasterPatchOp` | `selection`, `transform`, `tools`, `history` | `TransformCelsCommand` desfaz exato; transformar e desfazer devolve os mesmos pixels; testes de propriedade sobre matrizes | filtros |
| **F7 — Filtros** | efeitos de camada **estáticos** (sem keyframes) e "assar" na célula; desfoque, matriz de cor, contorno, posterizar; cache por (conteúdo, parâmetros) | `filters`, `rendering` | efeito não altera o conteúdo guardado; "assar" cria `RasterPatchOp` desfazível; custo medido por filtro | filtros animados |
| **F8 — Gestos de comando, exportação, biblioteca** | desfazer/refazer por gesto; `OfflineRenderer` + PNG em sequência + GIF; `ExportController` assíncrono com progresso e cancelamento; `library` (metadados, miniaturas, duplicar/renomear/excluir/importar/exportar) | `gestures`, `export`, `library`, `app` | exportar N quadros sem bloquear a interface; GIF/PNG idênticos ao que a reprodução mostra; biblioteca sem tocar nos arquivos abertos | vídeo (MP4), áudio |
| **F9 — Endurecimento** | medições em aparelhos reais e GPU (avaliar Scene Graph/RHI só com ganho ≥ 2×); acessibilidade; CI com Qt 6.2 e 6.5; sanitizers contínuos; empacotamento dos 4 sistemas | todos | metas de latência e memória em aparelho; matriz de CI verde; teste de aceitação "baixar → abrir → usar" nos 4 sistemas | — |

## Decisões que preciso que você valide antes da F2

1. **Stage/Backstage**: Backstage = área de desenho **fora do quadro** (e a gestão de projetos fica no módulo `library`)? *(pergunta principal)*
2. **ADR-3**: `.flipad` = **SQLite embutido** (amálgama), com o JSON v1 apenas como importador.
3. **ADR-1**: célula = lista imutável de operações (traço e remendo raster) — mantém o motor atual.
4. **Limite do Backstage**: margem máxima do espaço de trabalho (sugestão: até 100% do quadro em cada lado, teto de 8192 px por lado).
5. **Exportação**: PNG em sequência e GIF na F8; vídeo (MP4) e a decisão sobre FFmpeg ficam para uma fase própria.
6. **Ordem**: F2 (dados) antes de F3 (Stage/Backstage).

## O que NÃO muda

O motor Flipbook (conteúdo imutável compartilhado, desfazer por troca de ponteiros, caches reconstruíveis, relógio monotônico,
E/S em segundo plano), a identidade visual inspirada no Flipnote Studio 3D, a regra "quadro = unidade", e as restrições do pedido
(sem editor de vídeo, sem faixas independentes, sem keyframes, sem gravação de performance).
