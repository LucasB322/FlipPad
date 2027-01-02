# FlipPad — animação quadro a quadro

![O editor, com uma animação feita com os pincéis Papercraft](docs/img/pc-editor.jpg)

Editor de animação 2D quadro a quadro (flipbook) em **Qt 6 + C++20 + QML**, uma evolução moderna e independente do
espírito do Flipnote Studio 3D.

A versão atual é a **PaperCraft 4.2.0**, na pasta [PaperCraft](PaperCraft/README.md): a interface construída como uma bancada
de papelão, a abertura 3D, os [pincéis de papel, papelão e cartolina](docs/PINCEIS-PAPERCRAFT.md), dez idiomas,
[opções de acessibilidade](docs/ACESSIBILIDADE.md) e um tutorial dentro do aplicativo. O que mudou em cada versão está no
[CHANGELOG](CHANGELOG.md); o que falta para distribuir em cada sistema, em [docs/DISTRIBUICAO.md](docs/DISTRIBUICAO.md); o que
falta para os planos pagos, em [docs/ASSINATURAS.md](docs/ASSINATURAS.md).

| Abertura | Teatro | Pincéis Papercraft |
|---|---|---|
| ![abertura 3D](docs/img/pc-abertura.jpg) | ![Teatro](docs/img/pc-teatro.jpg) | ![biblioteca de pincéis](docs/img/pc-pinceis.jpg) |

| Configurações | Tutorial |
|---|---|
| ![os dez idiomas](docs/img/pc-configuracoes.jpg) | ![os módulos do tutorial](docs/img/pc-tutorial.jpg) |

A raiz do repositório tem o motor, que as duas versões usam, e a interface anterior: o **ateliê de papel**
(`docs/v4/ATELIE-DE-PAPEL.md`), com painéis em janelas de papel, modos Completo/Desenho/Animação/Tela limpa e quatro
aberturas em papel. Ela continua compilando por conta própria.


## V.4 — Mega Update (4.0.0, candidata)

Áudio em faixas e Albums, imagens e vídeos como camadas, pincéis v3 com linha viva, 24 efeitos com chaves de animação,
abertura e Teatro novos (a partir do vídeo de referência) e a lixeira do Teatro. Notas de lançamento, o que foi testado
e o que falta para publicar: [docs/v4/NOTAS-DE-LANCAMENTO.md](docs/v4/NOTAS-DE-LANCAMENTO.md); plano e decisões:
[docs/v4/00-plano.md](docs/v4/00-plano.md).

## V.3

- **Redesign, Teatro e aberturas:** marca desenhada à mão (`branding/`), interface de ateliê, central de projetos com
  Criar Novo (16:9, 21:9, 9:16, 1:1) e cinco aberturas com progresso real:
  [docs/v3/12-redesign-teatro-aberturas.md](docs/v3/12-redesign-teatro-aberturas.md).

- **Fase 1** — auditoria e preparação arquitetural: [docs/v3/](docs/v3/README.md).
- **Fase 2 — Stage e Backstage (concluída):** quadro com moldura e zoom/pan próprios, área de desenho fora do quadro
  (preservada no projeto e excluída da exportação), mover desenho pela borda, divisor Stage/timeline arrastável
  (mouse, toque e caneta), timecode, desfazer/refazer na barra do Stage, tela cheia e exportação em PNG.
  Detalhes, testes e medições: [docs/v3/04-fase2-stage-backstage.md](docs/v3/04-fase2-stage-backstage.md).

- **Fase 3 — motor de pintura (concluída):** 16 pincéis próprios (formatos, pressão, inclinação, estabilização,
  textura), mistura (smudge), borracha com o formato do pincel, biblioteca com favoritos e arquivos `.flipbrush`,
  controles de tamanho/opacidade com ajuste fino, disco cromático, paletas, cores recentes, conta-gotas e arrastar uma
  cor até o desenho para preencher. Projetos passam ao formato v2 (os v1 continuam abrindo).
  Detalhes, testes e medições: [docs/v3/05-fase3-pintura.md](docs/v3/05-fase3-pintura.md).

- **Fase 4 — timeline Flipbook (concluída):** régua com playhead, uma linha por camada, exposição (duração) por quadro,
  seleção de vários quadros (clique, Shift, Ctrl, arraste, teclado), copiar/recortar/colar/duplicar/excluir/mover/
  espelhar/limpar em lote (cada operação é um passo do desfazer), modos de mesclagem, duplicar e combinar camadas,
  onion skin com vários quadros e coloração, reprodução One Shot/Loop/Ping Pong, zoom temporal e navegação.
  Projetos passam ao formato v3 (v1 e v2 continuam abrindo). Detalhes: [docs/v3/06-fase4-timeline.md](docs/v3/06-fase4-timeline.md).

- **Fase 5 — seleção, transformação e filtros (concluída):** seleção automática (tolerância), laço, retângulo e elipse,
  com adicionar/remover/inverter; mover, escala uniforme e livre, rotação, espelhar, ponto de ancoragem, ajuste fino
  pelo teclado, alinhar ao Stage e encaixe — em um ou vários quadros, no Stage e no Backstage, com pré-visualização e
  um passo no histórico (vetorial quando o desenho inteiro é movido/girado/escalado por igual). Filtros HSB, desfoque
  gaussiano, ruído, nitidez e desfoque de lente (limitado por custo), na seleção ou como **efeitos não destrutivos da
  camada** (ligar/desligar, remover, aplicar definitivamente); máscaras de recorte, alfa e luminância. Projetos passam
  ao formato v4 (v1–v3 continuam abrindo). Detalhes: [docs/v3/07-fase5-selecao-transformacao-filtros.md](docs/v3/07-fase5-selecao-transformacao-filtros.md).

- **Fase 6 — gestos e modo Flipbook (concluída):** dois dedos movem, dão zoom e giram a vista; pinça rápida ajusta à
  tela; toques de 2/3 dedos desfazem/refazem (configurável); rejeição de palma pela caneta e gestos de trackpad.
  Timeline com duplo toque para ampliar, linhas de camadas com altura ajustável e rolagem, tira de folhear, tocar do
  início e playhead centralizado. **Modo Flipbook** em tela cheia com o essencial numa barra (ferramentas, quadros,
  reprodução, camada, onion). Atalhos de teclado configuráveis e preferências de gestos (sensibilidade, liga/desliga,
  só a caneta desenha, reduzir animações). Detalhes: [docs/v3/08-fase6-gestos-flipbook.md](docs/v3/08-fase6-gestos-flipbook.md).

- **Fase 7 — importação, texto e áudio (concluída):** menu **Adicionar** com foto, arquivo, GIF animado, texto e áudio.
  Imagens (JPG, PNG, TIFF, GIF, TGA; HEIC onde houver) com transparência, posicionadas com a caixa de transformação no quadro
  ou numa camada nova em todos os quadros; GIF animado vira quadros com as durações preservadas (escala, camada, ponto de
  inserção, cancelar e confirmação antes de substituir); texto editável no quadro ou na camada, com fontes do sistema e
  importadas (OTF/TTF/TTC, incorporadas no projeto só quando a licença permite); uma faixa de áudio (MP3, WAV, AIFF, FLAC, AAC,
  M4A) com forma de onda, início/fim, quadro inicial, volume e gravação, tocando junto com a animação. Arquivos validados pelo
  conteúdo, com limites de memória. Detalhes: [docs/v3/09-fase7-importacao-texto-audio.md](docs/v3/09-fase7-importacao-texto-audio.md).

- **Fase 8 — exportação avançada (concluída):** janela de exportação com prévia fiel (a mesma conta do arquivo, nunca uma
  captura da tela) e miniaturas navegáveis; **vídeo** MP4/MOV com H.264, HEVC e Apple ProRes e áudio AAC ou PCM linear, por
  um adaptador FFmpeg que só oferece os encoders que abrem de verdade no aparelho; **One Shot** e **Ping Pong** sem repetir os
  quadros das pontas; **GIF** com 2–256 cores, paleta personalizada, transparência por limiar, durações pelo FPS ou por
  quadro, laço, Floyd-Steinberg e dithering ordenado com intensidade; **imagens** PNG, JPG, TIFF, TGA e BMP (quadro atual ou
  sequência) em Documento/480p/720p/1080p/4K/personalizada, sempre na proporção do documento; transparência real (o xadrez é
  só da interface); pipeline com fila, progresso, cancelamento, releitura e finalização atômica. Detalhes:
  [docs/v3/10-fase8-exportacao.md](docs/v3/10-fase8-exportacao.md).

![Stage e Backstage](docs/img/v3-stage-backstage.png)
![Pincéis](docs/img/v3-pinceis.png)
![Timeline](docs/img/v3-timeline.png)
![Transformação](docs/img/v3-transformar.png)
![Modo Flipbook](docs/img/v3-flipbook.png)
![Adicionar texto](docs/img/v3-texto.png)
![Exportar GIF com dithering](docs/img/v3-exportar-gif.png)

## Baixar e usar

O usuário final só baixa, abre e usa — sem instalar nada. Arquivos: `FlipPad-x86_64.AppImage` (Linux),
`FlipPad-windows-x64-portatil.exe` (Windows), `FlipPad-android.apk` (Android) e TestFlight/App Store (iOS).
**Hoje só o AppImage do Linux foi gerado e testado em ambiente limpo**; os demais têm pipeline pronto, mas ainda não
executado. Detalhes, passos por sistema, teste de aceitação e limitações em [docs/DISTRIBUICAO.md](docs/DISTRIBUICAO.md).
Para gerar o AppImage: `bash scripts/build-appimage.sh`. Autoteste de qualquer pacote: `flippad --self-test captura.png`.

## O que funciona

- Desenho com mouse, toque e caneta (pressão, inclinação e ponta "borracha"); pincéis da biblioteca, mistura,
  borracha, conta-gotas, preenchimento por arrastar a cor, disco cromático e paletas (V.3 fase 3).
- **Camadas** (Fundo, Cenário, Personagem, Efeitos + as que você criar): adicionar, renomear (duplo clique),
  excluir, reordenar, ocultar, bloquear, opacidade, miniatura e seleção. Cada camada tem conteúdo independente por quadro.
- Quadros: adicionar, duplicar, excluir, copiar, recortar, colar, mover, espelhar, limpar e ajustar a exposição, um ou
  vários de uma vez; timeline com régua, playhead, linhas de camadas e miniaturas reais (V.3 fase 4).
- Onion skin (até 5 quadros antes e depois, opacidade e coloração), grade, reprodução por relógio monotônico em One
  Shot, Loop ou Ping Pong, FPS e exposição de cada quadro.
- Undo/redo de tudo (traços, quadros, camadas, visibilidade, bloqueio, opacidade, nome).
- Salvar/abrir projetos (JSON versionado), painel de projetos, atalhos: `Ctrl+Z`, `Ctrl+Shift+Z`, `Ctrl+S`,
  `Espaço` (tocar/pausar), `←` `→` (quadros), `B` (pincel), `S` (misturar), `E` (borracha), `I` (conta-gotas),
  `[` `]` (tamanho), `Ctrl+C/X/V/D/A`, `Delete`, `Shift + ← →` (estender a seleção), `Alt + ← →` (mover quadros),
  `+` `−` (exposição), `Shift+H`/`Shift+V` (espelhar), `Home`/`End`, `V` (mover desenho), `H` (mão),
  `F` (tela cheia), `Esc` (sair da tela cheia), `0` (ajustar o Stage à vista).
- Stage e Backstage, zoom (roda, pinça, botões), divisor arrastável, timecode, exportação PNG (V.3 fase 2).
- Seleção (automática, laço, retângulo, elipse), transformação com prévia (mover, escalar, girar, espelhar, pivô,
  alinhar, encaixe; um ou vários quadros), filtros e efeitos de camada, máscaras (V.3 fase 5). Atalhos: `M` (seleção),
  `Ctrl+T` (transformar), `Ctrl+Shift+A/I/D` (tudo/inverter/limpar), `Enter`/`Esc` (confirmar/cancelar), setas e
  `Shift`+setas (mover 1/10 px), `,` `.` (girar 1°), `+` `−` (escala 1%) durante a transformação.
- Gestos (V.3 fase 6): dois dedos = mover/zoom/girar a vista, pinça rápida = ajustar, toque com 2/3 dedos =
  desfazer/refazer, tira de folhear, modo Flipbook (`F`). Atalhos configuráveis em Ajustes → Atalhos (`Shift+Espaço`
  tocar do início, `N` novo quadro, `R` endireitar a vista, `Ctrl+O` projetos, entre outros).
- Adicionar (V.3 fase 7): botão **+** na barra de cima; `T` = ferramenta Texto; `Esc` cancela o texto ou a importação; no
  computador, arrastar um arquivo para a janela importa.

Regras: camada **bloqueada** recusa editar o conteúdo (desenhar, apagar, limpar); camada **oculta** também recusa
desenho; renomear/opacidade/visibilidade/ordem continuam permitidos. Durante a reprodução o desenho é ignorado.

## Requisitos e compilação

Versão mínima do Qt: **6.4** (a menor que foi compilada e testada: Qt 6.4.2, g++ 13.3, CMake 3.28, Ninja; Ubuntu 24.04).

```bash
sudo apt-get install -y cmake ninja-build pkg-config qt6-base-dev qt6-declarative-dev \
  qt6-declarative-dev-tools qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtquick-layouts \
  qml6-module-qtquick-shapes qml6-module-qtqml qml6-module-qtqml-workerscript qml6-module-qttest \
  fonts-dejavu-core libgl-dev libvulkan-dev \
  libavcodec-dev libavformat-dev libavutil-dev libswscale-dev libswresample-dev   # vídeo (opcional; V.3 fase 8)
# testes com leitores independentes dos arquivos exportados (opcionais): sudo apt-get install -y ffmpeg mediainfo python3-pil

# comandos efetivamente usados
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
cd build && ctest --output-on-failure        # o CTest já define QT_QPA_PLATFORM=offscreen e QT_QUICK_BACKEND=software
./src/app/flippad                            # precisa de tela (ou: QT_QPA_PLATFORM=offscreen ... para CI)

# medições (Release) e capturas da interface
cmake -S . -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build-rel --target bench_core
QT_QPA_PLATFORM=offscreen ./build-rel/tests/bench_core
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ./build/tools/flippad_shot --out captura.png --size 1180x720 --frame 2 --onion --grid
```

Projetos ficam em `~/Documents/FlipPad/*.flipad` (salvos automaticamente; `.flippad.json` antigos abrem e são salvos como `.flipad`, sem apagar o original).

### Windows (.exe)

Este ambiente de desenvolvimento é Linux e não alcança o Qt para Windows nem o SDK da Microsoft, então **o .exe não foi
gerado nem testado aqui** (e um binário Linux não roda no Windows). Há duas formas de obtê-lo, ambas **ainda não executadas**:

1. **GitHub Actions (sem instalar nada):** suba o repositório, abra *Actions → Windows → Run workflow* e baixe o artefato
   `FlipPad-windows-x64` (zip com `flippad.exe` + DLLs do Qt). O fluxo (`.github/workflows/windows.yml`) usa MSVC + Qt 6.5.3,
   compila, roda os testes e roda o `windeployqt`.
2. **Local:** com Visual Studio (C++), CMake e Qt para MSVC 64 bits instalados:
   `.\scripts\build-windows.ps1 -QtDir "C:\Qt\6.5.3\msvc2019_64"` → `dist\FlipPad-windows-x64.zip`.

Se o Windows pedir `VCRUNTIME140.dll`, instale o *Microsoft Visual C++ Redistributable x64*.

## Arquitetura

```mermaid
flowchart BT
  domain --> QtCoreGui[QtCore e QtGui]
  drawing --> domain
  history --> domain
  animation --> domain
  timeline --> domain
  persistence --> domain
  rendering --> drawing
  rendering --> QtQuick
  app --> rendering & history & animation & timeline & persistence
  qml -. chama .-> app
```

`src/domain` (modelo puro) · `drawing` (traços, rasterização, cache) · `history` (comandos/undo) · `animation` (reprodução)
· `timeline` (modelos de lista para o QML) · `persistence` (arquivo) · `rendering` (composição, itens Qt Quick) ·
`app` (EditorController, sessão, main) · `qml/` (só interface). O QML não tem regra de domínio: chama o `EditorController`.

**Modelo de dados:** `AnimationDocument` → `Scene` (uma, por ora) → `Layer`s (índice 0 = fundo) e `AnimationFrame`s;
**quadro × camada = célula** (opcional) → `CelContent`, um conteúdo **imutável** (lista de traços; a borracha também é traço)
compartilhado por `std::shared_ptr`. Duplicar um quadro copia só ponteiros; editar cria um conteúdo novo (cópia ao editar);
desfazer/refazer troca ponteiros; o raster em cache é indexado pelo id do conteúdo, então nunca fica "velho".

**Decisões**
- Onion skin = quadro anterior/seguinte **da camada ativa**, sob o desenho atual dela; é só efeito de visualização
  (nunca vai para dados, miniaturas ou composição "limpa").
- Miniaturas são desenhadas na própria escala a partir dos traços, sem passar pelo cache de rasters em tamanho real.
- Renderização: mantido `QQuickPaintedItem` (alvo `Image`) com repintura só da região suja. Não houve necessidade medida
  de algo mais complexo (ver desempenho); trocar só mexeria em `DrawingCanvasItem`.
- Caneta: o Qt Quick 6.4 não entrega `QTabletEvent` a um item próprio; usamos um filtro de eventos na janela.
- Formato: não existia formato anterior em disco (a persistência nasce nesta fase), logo **não há o que migrar**; o arquivo já
  é versionado (`version: 1`), recusa versões futuras, valida tudo na leitura e grava de forma atômica.

## Desempenho (Release, container com 1 CPU, canvas 960×540, rasterização por software)

A fase 3 mediu e otimizou o motor (relatório completo, com antes × depois e como repetir: [docs/RELATORIO-FASE3.md](docs/RELATORIO-FASE3.md)):

| Cenário | Antes | Depois |
|---|---|---|
| 100 quadros × 4 camadas: memória do cache de rasters | 251 MiB | 28 MiB (rasters esparsos) |
| 500 quadros: 2ª passada de reprodução | 8,75 ms/quadro (cache estourava) | 0,42 ms/quadro |
| 20 camadas × 100 quadros: 2ª passada | 20,9 ms/quadro | 0,65 ms/quadro |
| 3000 traços numa célula (histórico de 500): RSS | +372 MiB | +41 MiB |
| Salvar 1000 quadros: interface bloqueada | 517 ms | ≈ 0 ms (grava em outra thread, por fluxo, com cópia de segurança) |
| Abrir 1000 quadros: interface bloqueada | 290 ms | 0,9 ms (lê e valida em outra thread) |
| Latência caneta → imagem na interface completa (software) | — | 5,3 ms |

Isto **não** representa celulares nem GPU: latência e FPS em aparelho real precisam ser medidos lá (`bench_ui`).

## Testes

34 suítes Qt Test, **695 casos, todos passando** (+6 pulados: geradores de fixture e o microfone; Qt 6.4.2 e FFmpeg 6.1.1, V.3 fase 8; a contagem de 272 casos da época também passou no Qt 6.2.4 sob X11 real):
domínio, camadas, conteúdo imutável em cadeia, caches e pré-carga em segundo plano, motor de desenho, histórico (teste de
propriedade com sequências aleatórias), modelos de lista, reprodução (relógio monotônico), persistência (escrita por fluxo,
cópia de segurança e recuperação, ~900 arquivos inválidos/adulterados rejeitados sem travar), composição, item de canvas,
controlador (salvar/abrir em segundo plano), **interface QML completa** e uma suíte de **estresse** (operações aleatórias em
lote com desfazer/refazer exato, troca rápida de quadros, projetos grandes, orçamento de cache, liberação de memória). Sem
avisos nos sanitizers (ASan, UBSan, LeakSanitizer e ThreadSanitizer). A caneta e o toque foram testados com **eventos sintéticos**.

## Limitações conhecidas

- Uma cena por documento (o modelo e o arquivo já são por cena).
- Memória: o cache de rasters guarda só a área usada de cada célula (orçamento de 256 MiB, ajustável por `FLIPPAD_CACHE_MB`);
  com milhares de quadros de desenho denso o cache enche até o teto e o resto é refeito sob demanda.
- Onion skin só da camada ativa; sem grupos de camadas nem keyframes (fora do escopo flipbook).
- Não verificados: hardware real (Apple Pencil, Wacom, toque), builds Android/iOS, GPU (RHI), latência em dispositivos.
- Um item sobreposto ao canvas não bloquearia a caneta dentro da área do canvas (filtro na janela).
- Sem efeitos sonoros na interface; o áudio é só a faixa complementar da fase 7, cujo ritmo ainda não foi ouvido em aparelho.
- Persistência: `.flipad` com conteúdo JSON v5, salvamento automático e cópia de segurança; o recipiente SQLite (ADR-3) ainda não foi feito.
- Layout testado a partir de 360×640; janelas muito baixas em paisagem ficam apertadas.

## Próximos passos sugeridos

1. Raster por área usada/tiles e pré-carga na reprodução. 2. Recipiente SQLite do `.flipad`. 3. Onion skin colorido e por camada.
4. Sons e animações no estilo Flipnote (Qt Multimedia). 5. Validar em dispositivos (caneta, toque, Android/iOS).
