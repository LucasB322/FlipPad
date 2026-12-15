# FlipPad 3D V.3 · Fase 1 — Diagnóstico técnico

Base auditada: commit `1e3b9d6` (código da fase 3, restaurado de `FlipPad-fase3.zip`) + as preparações desta fase.
Ambiente: Ubuntu 24.04, GCC 13.3, Qt 6.4.2, Ninja, **1 núcleo**, renderização por software (sem GPU, sem celular).

## 1. Resumo

- O motor Flipbook está **sólido e bem testado**: conteúdo imutável compartilhado, desfazer por troca de ponteiros, caches
  reconstruíveis, reprodução com relógio monotônico, E/S em segundo plano, auditoria com ASan/UBSan/TSan. **Deve ser preservado.**
- A arquitetura de módulos é **limpa** (grafo de dependências sem ciclos; Qt Quick só no canvas e na fachada).
- Cinco lacunas **bloqueiam** a V.3: (1) o formato `.flipad` não existe (só o JSON de protótipo); (2) o raster é limitado ao
  retângulo do canvas (sem Backstage); (3) não há abstração de ferramenta; (4) a vista (zoom/ajuste) é calculada no QML e não há
  gestos; (5) a timeline é uma faixa de quadros, não uma grade camadas × quadros.
- O maior risco de **perda de dados** é simples: fechar sem salvar descarta tudo sem aviso e não há autosave nem recuperação.
- Medição nova: o custo de pôr a caneta no papel cresce com a **área do canvas** (0,64 ms em 960×540; 45 ms em 4096×4096).
- Feito nesta fase (só preparação): fixtures congeladas do formato v1 + testes de compatibilidade, testes de arquitetura (com
  prova de que falham quando violados) e a correção de 1 aviso do compilador. Nenhuma funcionalidade nova.

## 2. O que foi executado (evidência)

| Item | Resultado |
|---|---|
| Compilação **limpa do zero** (Debug, com testes e ferramentas) | 128/128 passos em 215 s; **0 erros; 1 aviso** (variável sem uso `g_ioHandoffToken` em builds sem TSan; corrigido com `[[maybe_unused]]`) |
| Testes existentes (antes das preparações) | **15/15 suítes, 272 casos passando**, 21,7 s (offscreen + Qt Quick por software) |
| Testes depois das preparações | **17/17 suítes, 291 casos passando + 1 ignorado** (o gerador das fixtures, que só roda com variável de ambiente) |
| Prova de que os testes de arquitetura detectam violações | 5 mutações temporárias (domínio incluindo rendering; history incluindo Qt Quick; QML com `XMLHttpRequest`; persistence incluindo drawing; módulo novo sem regra): **as 5 foram detectadas** e revertidas |
| Medição nova (Release): `bench_stress --canvas-probe` | seção 6 |
| **Não executado** nesta fase | Windows e Android (rodam no CI do usuário), dispositivos reais, GPU, Qt 6.2 (nada que toque Qt mudou) |

"Casos" = a contagem `Totals: N passed` do Qt Test (inclui `initTestCase`/`cleanupTestCase`), a mesma usada nas fases anteriores.

## 3. Inventário

| Módulo | Linhas | Papel | Depende de | Qt Quick |
|---|---|---|---|---|
| `domain` | 962 | `AnimationDocument` (único QObject), `Scene`, `Layer`, `AnimationFrame`, `CelContent` (cadeia imutável), `Stroke`, `BrushSettings` | — (só QtCore + `QColor`/`QRect`) | não |
| `drawing` | 1206 | `DrawingEngine`, rasterizador de traços, `ContentRasterCache` (esparso, pré-carga em thread), LRU | domain | não |
| `history` | 434 | `UndoStack` (sobre `QUndoStack`) e 9 comandos | domain | não |
| `animation` | 247 | `PlaybackController` (relógio injetável, pula quadros atrasados) | domain | não |
| `timeline` | 228 | `TimelineModel` (quadros), `LayerListModel` | domain | não |
| `persistence` | 949 | `ProjectSerializer`: JSON v1, escrita por fluxo, `.bak`, recuperação | domain | não |
| `rendering` | 913 | `FrameRenderer` (compositor, miniaturas, onion) **e** `DrawingCanvasItem`/`ThumbnailItem` (itens Quick) | drawing | **sim** |
| `app` | 1178 | `EditorController` (fachada do QML), `EditorSession`, `SelfTest`, `main` | todos | sim |
| QML | 1214 (12 arquivos) | telas e painéis | — | — |
| Testes | 6605 (17 suítes) | — | — | — |

Total de C++ de produção: 6117 linhas. Dependências **medidas** (não desejadas): `drawing, history, animation, timeline,
persistence → domain`; `rendering → drawing`; `app → todos`; `domain → nada`.

## 4. Verificação por área

### 4.1 Motor de desenho (`drawing`)
- Traço = pontos com pressão; a borracha é um traço com composição "apagar". `ToolType` tem só `Brush` e `Eraser`.
- Entrada: `InputNormalizer` traduz eventos do Qt em `InputSample`; o item de canvas calcula a posição (e a escala) da vista.
- Durante o traço há um **buffer ao vivo do tamanho do canvas**, reaproveitado entre traços, com repintura só da região suja.
  Ao soltar, o raster da célula nova é recortado pela caixa dos traços (esparso) e guardado por id de conteúdo; o raster de
  uma versão nova é **derivado** da anterior (copia + desenha só o último traço), pixel a pixel idêntico a refazer do zero.
- Lacunas para a V.3: não há abstração de ferramenta (o motor decide por `if` no enum); o pincel não tem opacidade, dureza,
  espaçamento nem suavização; o raster é recortado ao canvas (`ContentRasterCache::raster` intersecta com `canvasSize`), então
  **nada fora do canvas existe visualmente**; não há preenchimento, formas, conta-gotas, seleção nem transformação.

### 4.2 Animação e reprodução (`animation`)
- `PlaybackController` usa relógio **monotônico injetável**; calcula o quadro pelo tempo decorrido (não conta ticks), pula
  quadros atrasados e expõe `skippedTicks`. Verificado com relógio falso (`tst_playback`) e na interface completa
  (`bench_ui`: 11,9 fps a 12 e 23,9 fps a 24, 0 ticks pulados em cena moderada). Preservar.

### 4.3 Quadros, camadas, timeline, onion skin
- Cena única: `Scene{name, layers, frames}`; `Layer{id, name, kind, visible, opacity, locked}`; `AnimationFrame{id, hold, cels}`;
  uma **célula** (quadro × camada) aponta para um `CelContent` imutável e **compartilhável** (duplicar quadro copia ponteiros;
  editar cria conteúdo novo). `LayerKind` (Fundo, Cenário, Personagem, Efeitos) é rótulo, sem comportamento.
- Camadas: adicionar, excluir, mover, renomear, visibilidade, trava, opacidade; sem modo de mistura, grupos, máscara ou efeitos.
- Timeline: `TimelineModel` é uma **faixa de quadros** com miniaturas; as camadas ficam em outro painel. Não há grade
  camadas × quadros, seleção múltipla, copiar/colar de células nem operações por intervalo.
- Onion skin: **1 quadro antes e 1 depois, só da camada ativa**, opacidade fixa, só visualização (não exporta). Sem alcance,
  tinta, nem escopo "todas as camadas".
- `hold` é por **quadro** (duração em ticks), e "segurar" um desenho numa camada já é representável compartilhando o mesmo
  `CelContent` em quadros consecutivos.

### 4.4 Histórico (`history`)
- `UndoStack` com limite de **500 comandos** (limite por contagem, não por memória). Comandos: `SetCel`, `AddFrame`,
  `DuplicateFrame`, `DeleteFrame`, `MoveFrame`, `AddLayer`, `DeleteLayer`, `MoveLayer`, `UpdateLayer` (com fusão por id no arraste
  de opacidade). Desfazer/refazer = troca de ponteiros; um teste de propriedade com sequências aleatórias e o `tst_stress`
  (desfazer tudo → estrutura inicial exata; refazer tudo → mesmos conteúdos) garantem a consistência. O histórico **não é salvo**.

### 4.5 Formato de arquivo (`.flipad` × `.flippad.json`)
- **O formato nativo `.flipad` não existe.** Só existe o JSON versionado de protótipo, `*.flippad.json` (versão 1), como
  planejado na especificação ("SQLite virá depois"). Nenhum código lê ou escreve `.flipad`.
- Pontos fortes do v1: validação rígida (tipos, faixas, referências, limites), recusa de versões futuras, gravação atômica
  (`QSaveFile`) por fluxo, cópia `.bak` da versão anterior, recuperação automática com aviso, conteúdo compartilhado gravado uma vez,
  ~900 arquivos adulterados rejeitados sem travar.
- Lacunas: o leitor **ignora campos desconhecidos** (medido em `tst_compat`): acrescentar campos ao v1 faria um programa mais
  antigo descartá-los em silêncio ao salvar; sem infraestrutura de migração; sem metadados (título, datas, versão do programa), sem
  miniaturas, sem soma de verificação; pontos em base64 (+33%) e abrir lê o arquivo inteiro e monta a árvore JSON (pico ≈ 1× o
  tamanho do arquivo; 27,8 MiB para 1000 quadros).
- Há uma **confusão de nomes** a resolver: `.flipad` (nativo, planejado) × `.flippad.json` (protótipo).

### 4.6 Interface (QML) × lógica
- O QML tem 1214 linhas em 12 arquivos e **8 funções JS**, todas de apresentação (rolar lista, atualizar slider, fechar painel).
  Nada de E/S, rede nem regra de negócio. **A exceção que a V.3 não suporta:** o ajuste da vista (`fit`) é calculado em
  `CanvasView.qml`; zoom, rotação, pan e gestos precisam de um modelo de vista em C++.
- `EditorController` é a fachada única: **33 métodos e 35 propriedades** para o QML (678 + 226 linhas). A V.3 o inflaria; o plano é
  dividi-lo em controladores focados (um teste agora impede que ele cresça).

## 5. Achados

| # | Área | Achado | Gravidade |
|---|---|---|---|
| F1 | Dados | Fechar sem salvar descarta tudo sem aviso; sem autosave nem recuperação de queda (`onClosing`/autosave inexistentes) | **Alta** |
| F2 | Dados | `.flipad` nativo não existe; todo projeto está no JSON de protótipo; nomes `.flipad`/`.flippad.json` confundem | Média |
| F3 | Dados | Leitor v1 ignora campos desconhecidos → regra obrigatória: **nada se acrescenta ao v1** sem nova versão (coberto por `tst_compat`) | Média |
| F4 | Dados | Uma única cópia `.bak`; sem snapshots versionados; sem soma de verificação | Média |
| F5 | Dados | Projetos ficam na área privada do app (mobile): desinstalar apaga; sem exportar/importar/duplicar/renomear/excluir; lista sem miniatura | Média |
| F6 | Arquitetura | Raster recortado ao canvas: bloqueia Backstage e conteúdo fora do quadro | Alta (para a V.3) |
| F7 | Arquitetura | Sem abstração de ferramenta; motor acoplado a Brush/Eraser | Alta (para a V.3) |
| F8 | Arquitetura | Vista calculada no QML; sem gestos | Média |
| F9 | Arquitetura | `EditorController` com 33 métodos/35 propriedades | Média |
| F10 | Arquitetura | `rendering` mistura compositor (motor) e itens Quick (UI) | Baixa |
| F11 | Desempenho | Buffer ao vivo do tamanho do canvas: pen-down 0,64 ms → **45 ms** em 4096×4096 (seção 6) | Média |
| F12 | Desempenho | Histórico limitado por **contagem** (500), não por memória: conteúdo raster da V.3 estouraria | Média |
| F13 | Desempenho | Abrir = arquivo inteiro + árvore JSON; sem carregamento sob demanda | Baixa hoje, Média na V.3 |
| F14 | Funcional | Sem preenchimento, formas, conta-gotas, seleção, transformação, filtros, exportação, gestos, grade de timeline, onion configurável | (escopo da V.3) |
| F15 | Build | Aviso `g_ioHandoffToken` sem uso | Corrigido |
| F16 | Portabilidade | Qt mínimo 6.2 (AppImage) × 6.5 (Windows/Android): APIs novas precisam passar nos dois | Média |

## 6. Medição nova: custo do traço × tamanho do canvas (Release, `--canvas-probe`)

30 traços de 24 amostras por tamanho; "caneta no papel" = `beginStroke`. Arquivo bruto: `docs/medicoes/v3-canvas-probe.txt`.

| Canvas | Buffer ao vivo | Caneta no papel (média / p95 / máx) | Movimento (`addSample`) | Soltar o traço | RSS |
|---|---|---|---|---|---|
| 960×540 (padrão) | 2 MiB | 0,64 / 0,94 / 7,2 ms | 0,01 ms | 0,48 ms | +27 MiB |
| 1920×1080 | 8 MiB | 1,80 / 3,47 / 8,1 ms | 0,00 ms | 0,71 ms | +39 MiB |
| 2732×2048 (iPad Pro) | 21 MiB | 4,62 / 12,45 / 20,3 ms | 0,01 ms | 0,97 ms | +71 MiB |
| 4096×4096 (limite) | 64 MiB | **45,1 / 51,1 / 78,5 ms** | 0,01 ms | 2,51 ms | +92 MiB |

A causa é limpar e copiar um buffer do tamanho do canvas a cada traço (O(área)). Com o Backstage o espaço de trabalho passa a
ser **maior** que o canvas, então isto tem de virar custo O(traço): camada ao vivo esparsa (por blocos) em vez de buffer completo.
(Números de 1 núcleo e software: servem para a tendência, não para aparelhos reais.)

## 7. Invariantes do motor Flipbook que a V.3 deve preservar

1. `CelContent` **imutável**, compartilhado por ponteiro; editar = conteúdo novo; duplicar quadro = copiar ponteiros.
2. Desfazer/refazer = **troca de ponteiros** (nada se refaz); ids estáveis de quadro, camada, conteúdo e traço.
3. Caches **reconstruíveis** por id de conteúdo; derivação incremental pixel a pixel idêntica ao refazer do zero.
4. O quadro é a unidade de animação; as linhas da timeline são camadas e as células são desenhos; sem faixas independentes.
5. Relógio monotônico, quadros atrasados pulados; interface nunca bloqueada por E/S (foto → gravar em outra thread → troca de sessão só no sucesso).
6. A rede de segurança de testes (estresse, sanitizers, fixtures v1) continua verde a cada fase.

## 8. O que não foi verificado

Desempenho e latência em aparelho real/GPU; execução dos testes no Windows/Android; comportamento em Qt 6.2 desta fase (nenhuma
alteração de produção que dependa de versão do Qt); acessibilidade; consumo de bateria.
