# FlipPad 3D V.3 · Fase 8 — Sistema de exportação avançada

Ambiente onde tudo abaixo foi **executado**: Ubuntu 24.04, GCC 13.3, Qt 6.4.2, **FFmpeg 6.1.1 do Ubuntu** (libavcodec 60.31,
com libx264, libx265 e prores_ks), CMake 3.28, Ninja, 2 núcleos, Qt Quick por software (offscreen). **Não executado:**
Windows, macOS, Android, iOS, encoders de hardware (VideoToolbox, Media Foundation, MediaCodec, NVENC) e FFmpeg 7.1 ou mais novo
(veja "Limitações").

![Janela de exportação](../img/v3-exportar-video.png)

## 1. O que foi entregue

| Pedido | Como ficou | Onde |
|---|---|---|
| **Janela de exportação** | Prévia do resultado (com "100%" para ver pixel a pixel), **barra de miniaturas navegável** na ordem em que os quadros saem no arquivo (a volta do Ping Pong aparece com ↩, e o GIF mostra a duração de cada passo), **formato** (Vídeo, GIF, Quadro atual, Sequência), **resolução**, **reprodução**, **transparência**, opções do formato, nome e destino, **Cancelar** e **Exportar**, com progresso e etapa ("Renderizando e codificando: 37 de 96", "Conferindo o arquivo…"). No computador é uma janela centralizada; no celular ocupa a tela, com a prévia em cima. Enquanto ela está aberta, os atalhos do editor ficam desligados. | `qml/ExportPanel.qml`, `ExportController` |
| **Prévia fiel** | Gerada em segundo plano pela **mesma conta da exportação** (`ExportFrameSource`): tamanho de saída, fundo ou transparência, **paleta e dithering do GIF**, compressão do JPG e papel nos formatos sem alfa. **Nunca é uma captura da tela do editor.** O xadrez atrás dela é desenhado pelo QML; não existe na imagem. Um teste compara a prévia pixel a pixel com o que a exportação produz. | `export/ExportPipeline` |
| **Vídeo** | **MP4** e **MOV**; **H.264**, **HEVC/H.265** (com a etiqueta `hvc1` que os players da Apple exigem) e **Apple ProRes** (Proxy, LT, 422, 422 HQ, 4444, 4444 XQ; **só em MOV**); áudio **AAC** ou **PCM linear** (16 bits; **só em MOV**). Qualidade em 4 níveis (CRF no x264/x265, taxa de bits nos encoders de hardware). Cores BT.709, faixa limitada, `faststart`. | módulo `ffmpeg` |
| **Só combinações reais** | Cada encoder candidato é **aberto de verdade** antes de aparecer (aqui: libx264, libx265 e prores_ks abriram; h264_nvenc, h264_qsv, hevc_nvenc e hevc_qsv existem na biblioteca mas **não abriram** e não aparecem). Combinações conferidas no próprio muxer (`avformat_query_codec`) e na política do FlipPad. O que não combina com a escolha atual aparece desabilitado com o motivo ("só em MOV"). A detecção roda em segundo plano desde a abertura do aplicativo. | `FfmpegBackend::detect` |
| **One Shot e Ping Pong** | Ping Pong = ida e volta **sem repetir o quadro da ponta**: `0 1 2 3 2 1` num laço (GIF repetindo: a costura volta ao 0 sem repeti-lo) e `0 1 2 3 2 1 0` quando o arquivo não recomeça sozinho (vídeo, sequência, GIF sem laço). Cada quadro mantém a sua exposição também na volta. | `export/ExportPlan` |
| **GIF** | Codificador **próprio** (não depende do FFmpeg: existe em todas as plataformas). **2 a 256 cores** (median cut + k-means sobre histograma de 15 bits; cores exatas da arte são preservadas), **paleta personalizada** (cores digitadas `#RRGGBB`), **transparência binária com limiar de alfa** (com descarte "restaurar o fundo": o quadro anterior nunca aparece por trás), **duração automática pelo FPS** (pelo tempo acumulado, em centésimos), **durações personalizadas por quadro** (valem também na volta), **laço** (sempre, uma vez, N vezes), **Ping Pong**, **Floyd-Steinberg** (serpentina) e **dithering ordenado** (Bayer 8×8) com **intensidade 0–100%**. Quadros seguidos iguais viram um só (durações somadas); no GIF opaco, cada quadro grava só o retângulo que mudou. | `export/GifEncoder` |
| **Imagens** | **Quadro atual** ou **sequência completa** (um arquivo por tick, respeitando as exposições, ou um por quadro). **PNG, JPG** (qualidade 1–100), **TIFF** (LZW), **TGA** (codificador próprio, RLE, 32 bits com alfa) e **BMP** (24 bits). | `export/ImageEncoders` |
| **Resoluções** | **Documento, 480p, 720p, 1080p, 4K e personalizada**, sempre **com a proporção do documento**: os "p" fixam o **lado menor** (um documento em pé sai 1080 × 1920 em 1080p); na personalizada, digita-se a largura **ou** a altura e a outra é calculada. Vídeo usa lados pares (erro de proporção < 1 px). Limite de 16 a 8192 px por lado. Ampliar acima do documento é avisado (o desenho é rasterizado no tamanho do documento e ampliado). | `exportSize` |
| **Transparência** | Oferecida só onde há canal alfa: PNG, TIFF, TGA, GIF (binária) e **ProRes 4444/4444 XQ** (HEVC com alfa só com o encoder da Apple). Com ela ativa, **o papel não é pintado** e o fundo sai com alfa 0 exato; o **xadrez é só da interface**. Sem alfa (H.264, JPG, BMP), a opção fica desligada com o motivo ("H.264 não tem canal alfa. Use ProRes 4444 (MOV)."). | `finishFrame` |
| **Pipeline** | (1) **instantâneo consistente** do Flipbook (configurações + cena + áudio, copiados de uma vez; a edição continua liberada); (2) validação das escolhas; (3) preparo do áudio; (4) **fila de renderização**: uma thread compõe, em ordem, **as camadas** (o mesmo compositor da vista: efeitos, máscaras, mesclagem, opacidade) e aplica **os filtros de saída** (tamanho, fundo, paleta/dithering) até 4 quadros à frente, limitada a ~256 MB; (5) **codificação** na outra thread; (6) **sincronização do áudio**; (7) **releitura e validação** do arquivo; (8) **finalização atômica** (grava num temporário oculto ao lado e renomeia no fim). **Progresso e cancelamento** em qualquer etapa; cancelar ou falhar **não deixa nada pela metade** e **não toca num arquivo de mesmo nome que já existia**. A interface não trava (medido: pior intervalo de 24 ms num temporizador de 16 ms durante uma exportação 1080p). | `runExport` |
| **Áudio sincronizado** | A faixa da fase 7 (trecho, quadro inicial, volume) é mixada a 48 kHz estéreo com **exatamente a duração do vídeo**, alinhada ao **início do quadro** em que começa. No Ping Pong, a volta fica em silêncio (como na reprodução do editor). MP3/FLAC/AAC/M4A são decodificados pelo adaptador FFmpeg; WAV/AIFF pelos decodificadores próprios. | `prepareExportAudio`, `renderExportAudio` |
| **Validação da saída** | Vídeo: o arquivo é reaberto e **contado pacote a pacote** (codec, tamanho, FPS, número de quadros, alfa, presença e duração do áudio). GIF: estrutura e soma das durações. Imagens: cada quadro codificado é **decodificado de volta** e conferido. Se algo não confere, o arquivo **não é entregue**. | `runExport` |

![GIF com paleta de 16 cores e dithering ordenado, no passo da volta do Ping Pong](../img/v3-exportar-gif.png)
![ProRes 4444 com transparência](../img/v3-exportar-prores-alfa.png)
![No celular](../img/v3-exportar-celular.png)

## 2. Como usar

Botão **Exportar** (barra de cima) → escolha o formato → ajuste resolução, reprodução e as opções → toque nas miniaturas para
conferir qualquer quadro → **Exportar**. O arquivo vai para a pasta de vídeos do sistema (`~/Vídeos/FlipPad` no Linux) com o
nome do projeto; nunca sobrescreve uma exportação anterior (vira "Nome (2).mp4"). O nome pode ser trocado na própria janela.

## 3. Arquitetura (o que mudou)

```
export (motor) ─ ExportSettings (escolhas, tamanhos, nomes) · ExportPlan (One Shot/Ping Pong, durações do GIF)
               ─ ImageEncoders (filtros de saída: tamanho e fundo; PNG/JPG/TIFF/BMP pelo Qt; TGA próprio)
               ─ GifEncoder (paleta, quantização, dithering, LZW, GIF89a em fluxo)
               ─ MediaBackend (PORTA: capacidades, gravar vídeo+áudio, reler, decodificar áudio)
               ─ ExportPipeline (instantâneo, ExportFrameSource = prévia e exportação, fila, validação, finalização)
ffmpeg (NOVO)  ─ FfmpegBackend: a única implementação da porta e o ÚNICO lugar que inclui libav*/libsw*
app            ─ ExportController (opções, prévia/miniaturas em segundo plano, provedor image://flipexport, exportar)
qml            ─ ExportPanel, ExportChoice, ExportField
```

- **Regras testadas** (`tst_architecture`): `export` → {domain, drawing, media}; `ffmpeg` → {domain, drawing, export, media};
  **nenhum outro módulo inclui cabeçalhos do FFmpeg**; motor sem Qt Quick; QML continua com 7 funções JavaScript.
  `EditorController` inalterado.
- **FFmpeg é opcional na compilação** (`FLIPPAD_WITH_FFMPEG`, ligado por padrão; precisa de libavcodec ≥ 59.37, isto é,
  FFmpeg ≥ 5.1). Sem ele, a janela diz "Esta compilação não tem FFmpeg" e oferece GIF e imagens.
- Threads: a prévia usa um pool próprio de 1 thread (o compositor de cada fonte não é compartilhado); a exportação usa o pool
  global; a detecção de encoders, uma thread à parte. As respostas voltam à interface por slots chamados pelo nome, com os dados no
  `Store`/`Job` (mutex, atômicos e as marcas de entrega de `domain/TsanAnnotations.h`).

## 4. Compilar

**Ubuntu/Debian** (além dos pacotes das fases anteriores):

```bash
sudo apt-get install -y libavcodec-dev libavformat-dev libavutil-dev libswscale-dev libswresample-dev
# para os testes com leitores independentes (opcionais; cada caso pula se faltar a ferramenta):
sudo apt-get install -y ffmpeg mediainfo python3-pil
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug     # "FlipPad: exportação de vídeo com FFmpeg (libavcodec 60.31.102)"
cmake --build build && cd build && ctest --output-on-failure
```

**Windows (MSVC):** baixe um FFmpeg "shared" (ex.: `ffmpeg-n8.1-latest-win64-lgpl-shared-8.1.zip` do BtbN) e passe a pasta:
`cmake ... -DFFMPEG_ROOT=C:/caminho/ffmpeg-...-shared` (sem pkg-config, o CMake procura `include/` e `lib/` ali). As DLLs de
`bin/` vão ao lado do `flippad.exe`. Os workflows `windows.yml` e `pacotes.yml` fazem isso (não executados aqui).
**macOS:** `brew install ffmpeg pkg-config`. **Android/iOS:** compilam **sem FFmpeg** nesta fase (GIF e imagens; sem vídeo).

Opções: `-DFLIPPAD_WITH_FFMPEG=OFF` (sem vídeo); `-DFLIPPAD_PRORES_SOFTWARE=OFF` (não oferece o `prores_ks`; ProRes só pelo
encoder da Apple, onde existir).

## 5. Decisões tomadas (validar se discordar)

1. **ProRes "quando permitido":** o encoder da Apple (`prores_videotoolbox`) quando existe; fora da Apple, o `prores_ks` do
   FFmpeg (implementação independente, sem certificação da Apple) **é oferecido por padrão**; desligue com
   `FLIPPAD_PRORES_SOFTWARE=OFF` se a sua distribuição não puder oferecê-lo. O arquivo não se identifica como sendo da Apple.
2. **Licenças do FFmpeg:** o FFmpeg do Ubuntu é compilado com `--enable-gpl` (libx264/libx265 são GPL). Um pacote que leve essas
   bibliotecas (o AppImage, que copia as dependências) fica sujeito à GPL. Para o Windows escolhi o build **LGPL** (sem x264/x265:
   H.264/HEVC pelo Media Foundation do sistema, quando abrir). **A licença do próprio FlipPad ainda não está definida no
   repositório**, e é ela que decide qual caminho serve.
3. **PCM só em MOV** e **ProRes só em MOV** (MP4 com PCM não é lido pelos players da Apple; ProRes em MP4 não é padrão).
4. **Vídeo com taxa constante:** um quadro de vídeo por tick (uma exposição de 4 ticks = 4 quadros iguais, que o H.264
   comprime quase de graça). Editores e players aceitam melhor do que taxa variável.
5. **Ping Pong:** sem repetir a ponta; num laço, sem repetir o quadro 0 no fim; fora de laço, termina no quadro 0.
   Áudio em silêncio na volta.
6. **Resolução:** "1080p" = lado menor 1080 (também em documentos em pé). O desenho é rasterizado **no tamanho do documento** e
   reamostrado (reduzir: média de área; ampliar: bilinear), então ampliar não ganha detalhe.
7. **GIF:** paleta **global** (uma para a animação inteira, a partir de até 16 quadros): sem piscar de cores entre quadros.
   Durações abaixo de 20 ms viram 20 ms (o mínimo que os navegadores respeitam), com aviso. "Tocar N vezes" grava N-1 repetições
   (como os navegadores leem); "uma vez" = sem a extensão de laço. Semitransparência vira opaca ou transparente pelo limiar
   (a cor dos pixels opacos é a sem pré-multiplicação).
8. **BMP em 24 bits** (o mais compatível) e **TIFF com LZW**.
9. **Destino:** pasta de vídeos do sistema; nome = projeto (ou o digitado) + número se já existir. Sequências vão numa pasta
   "Nome - quadros" que só aparece pronta.
10. **Memória do x264:** com os padrões, o próprio libx264 chega a ~1,9 GB em 4K (medido no ffmpeg de linha de comando). Acima
    de 1080p o FlipPad usa `rc-lookahead=10, bframes=3, ref=3` (≈ 0,8 GB) e entre 720p e 1080p `rc-lookahead=20`; ainda é a
    biblioteca que mais consome (veja as medições).

## 6. Testes executados

| Suíte | Casos | O que cobre |
|---|---|---|
| `tst_exportpipeline` (nova) | 24 | **sem FFmpeg**: plano One Shot/Ping Pong (pontas, exposições na volta, 1 e 2 quadros); tamanhos (presets pelo lado menor, em pé, personalizada por largura/altura, pares, proporção < 1 px, limites); durações do GIF (12 fps somam exatamente 1 s, exposições, personalizadas na volta, mínimo de 2 cs); paleta (cores exatas, limite 2..256, vaga da transparência, personalizada e validação); Floyd-Steinberg preserva a média (30% de branco com preto/branco); ordenado com intensidade 0/50/100% e padrão periódico 8×8; limiar de alfa (127/128) sem dithering nos buracos; **GIF relido pelo leitor do Qt** (pixels, descarte, laço, durações); LZW com dados aleatórios atravessando o limite de 4096 códigos; quadros iguais fundidos; **formatos de imagem** (alfa exato em PNG/TIFF/TGA, papel em JPG/BMP); **transparência sem papel nem padrão**; quadro atual em tamanho personalizado; **pipeline com backend falso**: um quadro por tick na ordem do Ping Pong, áudio com a duração exata e o clique na amostra certa, silêncio na volta, progresso em ordem; **cancelar no meio** (nada sobra; arquivo antigo intacto); **falha do encoder** (mensagem, limpeza) e **recuperação** na tentativa seguinte; **releitura que não confere** é recusada; opções indisponíveis com mensagem; GIF e sequência sem backend; destino impossível; instantâneo independente de edições feitas durante a exportação |
| `tst_exportfiles` (nova) | 17 | **arquivos reais** conferidos por **ferramentas independentes**: só encoders que abrem são anunciados (os de GPU recusados aqui) e cada um grava de verdade; **MP4 H.264 + AAC** lido igual por **ffprobe** e **MediaInfo** (codec, 640 × 360 personalizado, 12/1 fps, 11 quadros com exposições, BT.709, AAC 48 kHz, duração) e **decodificado pelo ffmpeg** na ordem certa; **HEVC Ping Pong** (`hvc1`, ordem 0..4..0 sem repetir a ponta); **ProRes 4444 com alfa** (`yuva444p`, MediaInfo "4444", alfa 0 no fundo e 255 na tinta) e 422 HQ opaco com o papel; **sincronia do áudio** (MP4+AAC: clique a ≤ 3 ms do esperado; MOV+PCM: na amostra exata) com o clarão do quadro 6 no 7º quadro decodificado; **FPS** 5, 24 e 60 exatos; **qualidade** (PSNR: baixa 31,3 dB / máxima 42,1 dB; arquivo maior); **GIF lido pelo Pillow** (6 quadros do Ping Pong, durações 100/300/100…, laço, ≤ 7 cores + transparência, fundo transparente, quadro anterior não aparece; durações personalizadas 1000/200/70/200 ms; sem laço; **todas as cores da paleta personalizada**); **imagens lidas pelo Pillow** (PNG 4K, TIFF 480p, TGA 720p com alfa; BMP RGB e JPG 1080p com papel); **cancelar uma codificação real**; **pasta apagada no meio** (mensagem clara, nada sobra) e **recuperação**; MP3 decodificado pelo adaptador |
| `tst_exportwindow` (nova) | 10 | detecção de capacidades **fora da thread da interface** (construtor < 100 ms); só opções reais e correções automáticas (ProRes só no MOV, transparência desliga ao sair do 4444, PCM cai para AAC no MP4); sem FFmpeg = GIF/imagens; **prévia igual pixel a pixel à exportação** e que muda com cores, dithering, intensidade, transparência, resolução e qualidade do JPG; miniaturas na ordem do Ping Pong; durações por quadro; **interface respondendo durante uma exportação 1080p** (pior intervalo 24 ms) e cancelamento pela janela; nomes que nunca sobrescrevem |
| `tst_ui` (ampliada) | 77 (eram 76) | janela real: prévia carregada do provedor no tamanho de saída, GIF + Ping Pong, toque numa miniatura, **teclas não disparam atalhos com a janela aberta**, digitar o nome, exportar e fechar; a janela cabe em 5 tamanhos de tela, sem avisos do QML; exportação PNG pela interface só com o Stage |
| `tst_architecture` | 10 (+1) | `ffmpeg` só na porta; ninguém mais inclui libav* |
| demais 29 suítes | 557 | sem regressão (`tst_stagecontroller`: o nome do PNG exportado mudou para "Projeto - quadro 0001.png") |
| **Total** | **695 + 6 pulados** | **34/34 suítes** |

- **Autoteste** (`flippad --self-test`): ganhou "GIF exportado e relido" e, havendo FFmpeg, "vídeo exportado e relido pelo
  FFmpeg" + a lista de encoders. APROVADO.
- **ASan + UBSan + LSan:** 34/34 suítes. Suprimido: a libx265 3.5 perde 1168 bytes a cada abertura de encoder (pilha só dentro
  dela; o contexto é fechado corretamente).
- **ThreadSanitizer** em `tst_exportpipeline` e `tst_exportwindow`: **0 avisos** (a primeira rodada acusou a entrega de
  resultados por lambdas criados na thread de trabalho; passei a entregar por slots com os dados no Store/Job e as marcas de
  entrega). `tst_exportfiles` não roda sob TSan: o próprio runtime do TSan falha ao criar processos (ffprobe, mediainfo) num
  programa com várias threads.
- **Prova de que os testes pegam defeitos** (15 injetados e revertidos, todos pegos): Ping Pong repetindo a ponta; durações
  arredondadas passo a passo; papel pintado com transparência; áudio ignorando o quadro inicial; validação sem contar quadros;
  gravar direto no destino; **PCM no MP4 (não foi pego de início**: o backend falso já não declarava a combinação; reforcei o
  teste); encoder anunciado sem abrir; limiar de alfa com `<=`; intensidade do dithering ignorada; prévia sempre opaca; GIF
  transparente sem limpar o quadro anterior; vídeo com lados ímpares; vídeo ignorando exposições; atalhos ativos com a janela
  aberta. *Achado do processo:* meu script de injeção restaurava os arquivos com a data antiga e o Ninja não recompilava (os
  defeitos se acumulavam e "pegavam" por engano); corrigido e refeito do zero. Conferi o script da fase 7: ele regravava os
  arquivos (data nova), então aquele resultado vale.
- **Achados durante a fase:** (a) memória do libx264 (+1,76 GB em 4K) → limites por tamanho de quadro (+0,9 GB); (b) a
  detecção passou a abrir todos os candidatos (170 ms) → foi para segundo plano; (c) com a janela aberta, uma tecla mudava a
  ferramenta do editor por trás → janela modal para atalhos; (d) ícone da opção de transparência desenhado fora do recorte no
  celular; (e) "Personalizada" começava vazia → começa do tamanho atual.

## 7. Medições (Release, 2 núcleos, 48 quadros 1920 × 1080 a 24 fps, fundo compartilhado + personagem por quadro)

`bench_stress --frames 48 --export-probe` — dados brutos em `docs/medicoes/v3-fase8-export-probe.txt`.

| Medida | Valor |
|---|---|
| Detectar encoders (abre 7 candidatos) | 9–190 ms (fora da interface) |
| Prévia 1080p: vídeo / JPG / GIF 32 cores ordenado / GIF 256 cores Floyd-Steinberg | 2,6 / 15 / 30 / 50 ms (+ 40–48 ms para a paleta, uma vez por mudança) |
| GIF 854 × 480, 256 cores, Floyd-Steinberg | 0,71 s (68 quadros/s), 1,0 MB, +17 MiB |
| GIF 854 × 480 Ping Pong, 64 cores, ordenado | 1,0 s (92 quadros/s), 305 KB |
| Sequência PNG 1080p | 1,8 s (27 imagens/s), +55 MiB |
| H.264 1080p + AAC | 0,91 s (53 quadros/s), +318 MiB (era +436) |
| HEVC 1080p + AAC | 2,0 s (24 quadros/s), +374 MiB |
| ProRes 4444 com alfa 1080p + AAC (prores_ks) | 8,1 s (5,9 quadros/s), 17 MB |
| H.264 4K (ampliado) + AAC | 3,3 s (15 quadros/s), **+895 MiB** (era +1760) |

O que mais pesa na memória é o encoder de software; a parte do FlipPad (fila de até 4 quadros, ≤ 256 MB) é pequena perto dele.

## 8. Limitações conhecidas

- **Só o Linux foi executado.** Encoders do sistema (VideoToolbox, Media Foundation, MediaCodec) e de GPU têm código e entram na
  lista só se abrirem, mas **nunca foram abertos aqui**. O caminho para FFmpeg ≥ 7.1 (`avcodec_get_supported_config`) compila
  por condição de versão e **não foi compilado** (aqui é 6.1).
- **Android e iOS sem vídeo** nesta fase (sem FFmpeg nos pacotes): GIF e imagens funcionam. Um backend com MediaCodec/AVFoundation
  direto, ou o FFmpeg compilado para eles, fica para depois.
- Pacotes **não gerados**: workflows atualizados (FFmpeg LGPL no Windows com conferência das DLLs; libav* no Linux), não rodaram.
- **Ampliar** acima do tamanho do documento interpola (sem redesenhar os traços na resolução maior).
- HEVC 4K ainda usa ~1,1 GB (a libx265 não cede muito com as opções testadas).
- A prévia do vídeo mostra a imagem antes da compressão (não simula os artefatos do H.264/HEVC; a do JPG simula).
- Não há exportação de um intervalo de quadros nem de camadas separadas; as escolhas da janela não são lembradas entre sessões.
