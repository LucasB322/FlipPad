# FlipPad 3D V.3 · Fase 7 — Importação, texto e áudio para Flipbook

Ambiente onde tudo abaixo foi **executado**: Ubuntu 24.04, GCC 13.3, Qt 6.4.2 (com Qt Multimedia 6.4.2, formatos de imagem
do qtimageformats e QtQuick.Dialogs), CMake 3.28, Ninja, 2 núcleos, Qt Quick por software (offscreen). **Não executado:**
Windows, macOS, Android, iOS e alto-falante/microfone de verdade (veja "Áudio em dispositivo" e "Limitações").

![Menu Adicionar](../img/v3-adicionar.png)

## 1. O que foi entregue

| Pedido | Como ficou | Onde |
|---|---|---|
| **Menu Adicionar** | Botão **+** na barra de cima: **Foto, Arquivo, GIF animado, Texto, Áudio**. Cada opção mostra os formatos que **este aparelho** decodifica (ex.: "PNG, JPG, GIF, TIFF, TGA"; HEIC só aparece onde há decodificador). No celular, "Foto" usa o seletor nativo do sistema. Áudio sem saída de som continua disponível, com o aviso. Arrastar um arquivo para a janela (computador) também importa. | `qml/AddMenu.qml`, `ImportController` |
| **Validação** | Todo arquivo é reconhecido **pelo conteúdo** (assinatura), não pela extensão: um JPEG chamado `.png` é lido como JPEG; um texto chamado `.png` é recusado. TGA (sem assinatura) só com a extensão certa e cabeçalho coerente. | `media/FileProbe` |
| **Imagens** | JPG, PNG, TIFF, GIF, TGA e HEIC (quando a plataforma decodifica; aqui não). Colocadas com a **caixa de transformação** da fase 5 (mover, escalar, girar, espelhar, alinhar, encaixe), **por cima do desenho** da camada atual neste quadro, ou numa **camada nova** neste quadro ou **em todos os quadros** (o mesmo conteúdo compartilhado: nenhuma cópia de pixels por quadro). Tamanho inicial "caber no Stage" (sem ampliar) ou "tamanho real". **Transparência preservada** (alfa de 8 bits; testado em PNG, TIFF e TGA RLE). Orientação EXIF aplicada. Um passo no histórico; cancelar não muda nada. | `SelectionPlacement.cpp`, `media/ImageImport` |
| **TGA** | Decodificador **próprio** (o plugin do Qt não lê RLE): tipos 1/2/3/9/10/11, 8/15/16/24/32 bits, alfa de 1 ou 8 bits, qualquer origem. Igual em todas as plataformas. | `media/TgaDecoder` |
| **GIF animado** | Vira uma **sequência de quadros**. Durações **preservadas pelo tempo acumulado** (o erro nunca passa de meio tick no início de um quadro). Escala (caber no Stage ou 5–400%), **camada de destino** (nova ou existente), **ponto de inserção** (antes do quadro N) e modo **quadros novos** ou **sobre os quadros**; **FPS sugerido** quando o GIF é mais rápido que o projeto ("Usar 50 fps (durações exatas)"). Decodificação em segundo plano com **progresso e Cancelar** (nada muda ao cancelar). **Sobre quadros que já têm desenho: só com confirmação** ("N quadros da camada X já têm desenho e serão substituídos. Substituir?"). Quadros repetidos compartilham um conteúdo. Um passo no histórico. | `ImportController`, `media/GifImport` |
| **Texto** | Ferramenta **T** (barra de ferramentas, menu Adicionar ou tecla `T`): tocar no Stage cria; tocar num texto abre para editar; arrastar a caixa move. **Digitação e edição** (várias linhas), **fontes do sistema** (com busca) e **importadas (OTF, TTF, TTC)**, **tamanho**, **cor**, **alinhamento**, **negrito/itálico só quando a fonte tem**, **espaçamento entre letras e entre linhas**, girar. **Neste quadro** ou **na camada** (cópias ligadas em todos os quadros: conteúdo e estilo mudam juntos, a posição é de cada uma). O texto **é desenhado no quadro** (cache, miniaturas, exportação) e pode ser **convertido em desenho** (pixels) sem mudar a aparência. Sem linha do tempo própria nem animação por quadros-chave. | `TextController`, `drawing/TextLayout`, `domain/TextElement` |
| **Fontes e licenças** | Importar = instalar a fonte no aparelho (pasta do FlipPad), com a **licença lida do arquivo** (tabela `name`) e a **permissão de incorporação** (OS/2 `fsType`) à vista. **Só fontes instaláveis ou editáveis vão dentro do projeto**; restritas, "só visualizar/imprimir" e sem informação **nunca** são copiadas (o projeto guarda só o nome; em outro aparelho aparece um aviso de fonte ausente). Coleção TTC: vale a fonte mais restritiva. WOFF/WOFF2 recusados com mensagem. | `FontLibrary`, `media/FontFile` |
| **Áudio** | **Uma faixa complementar**: importar **MP3, AIFF, WAV, FLAC, AAC, M4A** (WAV e AIFF por decodificadores **próprios**; os outros pelo da plataforma), **forma de onda simplificada** (no painel e alinhada aos quadros na timeline), **início e fim** aproveitados, **quadro onde começa**, **volume** (0–200%), **remover/substituir** (um passo; desfazer volta a anterior), **gravar** quando há microfone (opcional: com a animação tocando, a partir do quadro atual). **Toca junto com a animação** e se mantém nos quadros: começa na posição do quadro atual, recomeça no laço, fica em silêncio na volta do vai-e-volta e se reposiciona se escorregar mais que 80 ms. O **arquivo original** (sem recompressão) e a forma de onda ficam no projeto. | `AudioController`, `media/AudioCodec`, `media/AudioMixer` |
| **Arquivos e segurança** | Dimensões declaradas conferidas **antes de alocar** (um PNG que declara 60000 × 60000 é recusado em milissegundos); imagens grandes **decodificadas já reduzidas** (o JPEG reduz na decodificação); teto de memória do decodificador; limites de tamanho de arquivo (256 MB imagem/fonte, 100 MB áudio) e de duração (10 min); GIF com **orçamento de memória conferido antes** (512 MB, descontando o que o projeto já tem) e sugestão de escala; WAV/AIFF/TGA/fontes conferidos contra o tamanho do arquivo. **Mensagens claras** para formato não suportado ("HEIC não é suportado neste aparelho: converta para JPG ou PNG", "Ogg … não é suportado", "PSD: exporte como PNG", WOFF, PDF, ZIP, SVG, vídeo). | `media/*` |
| **Projeto** | Formato **v5**: traços de texto, faixa de áudio (arquivo original em base64 + forma de onda) e fontes incorporadas (só as que algum texto usa). Lê v1 a v5; o v4 continua abrindo igual (só o número de versão muda ao regravar). Leitor v5 defensivo (17 adulterações testadas). | `persistence/ProjectSerializer` |

![Colocar imagem com transparência](../img/v3-colocar-imagem.png)
![Opções do GIF](../img/v3-importar-gif.png)
![GIF importado](../img/v3-gif-quadros.png)
![Texto](../img/v3-texto.png)
![Áudio](../img/v3-audio.png)

## 2. Arquitetura (o que mudou)

```
domain ─────► TextElement (texto como um "traço" do tipo Text: entra na ordem dos traços, imutável, transformação é uma
              semelhança); AudioTrack e EmbeddedFont na cena; documento: setAudio/addFont + sinais
media (NOVO) ► FileProbe (reconhecer/validar pelo conteúdo), ImageImport (decodificar com limites), TgaDecoder, GifImport
              (varredura de blocos, durações -> exposições, quadros compostos com cancelar), AudioCodec (WAV/AIFF próprios,
              forma de onda), AudioMixer (trecho, deslocamento, volume, conversão de taxa e canais), FontFile (name/OS/2, TTC).
              Só QtCore/QtGui: nada de Qt Quick nem de Qt Multimedia.
drawing ────► TextLayout (a mesma conta mede e desenha); StrokeRenderer desenha o texto na ordem dos traços
editing ────► FloatingSelection::placing (imagem solta sobre o desenho, para a caixa de transformação)
history ────► SetAudioCommand (com junção de arrastes) e SequenceCommand (camada nova + quadros = um passo)
persistence ► formato v5
app ────────► ImportController, TextController, FontLibrary, AudioController (+ AudioBackend: interfaces de saída, microfone e
              decodificador; AudioPlatform.cpp com Qt Multimedia, ou peças "indisponíveis" sem ele), WaveformItem;
              SelectionController ganhou a colocação de imagem (SelectionPlacement.cpp); EditorController inalterado (683/700)
qml ────────► AddMenu, ImportDialog (FileDialog num Loader), ImportPanel, TextPanel, AudioPanel; linha de áudio na timeline
```

- **Regras testadas** (`tst_architecture`): `media` só depende de `domain`; motor sem Qt Quick; QML continua com **7 funções JS**
  (nenhuma nova: tudo por expressões e controladores C++).
- **Qt Multimedia é opcional na compilação** (`FLIPPAD_WITH_MULTIMEDIA`): sem ele o FlipPad importa WAV/AIFF e guarda o áudio no
  projeto, mas não toca nem grava, e diz isso na interface. Os pacotes passam a levar o módulo (workflows atualizados).

## 3. Decisões tomadas (validar se discordar)

1. **"Como elemento em uma camada"** = **camada nova** (neste quadro ou em todos, com o mesmo conteúdo compartilhado, ideal para
   fundos). "No quadro selecionado" = por cima do desenho da camada atual. A imagem vira **pixels** ao confirmar (transformar
   de novo depois reamostra o que está no quadro, como qualquer desenho).
2. **Texto é um elemento do desenho** (um traço do tipo texto), não uma camada nem um objeto à parte: respeita a ordem (a
   borracha passada depois apaga), é desfeito/refeito como o resto e acompanha a ferramenta Transformar sem virar pixels
   (escala uniforme, giro, espelho). "Na camada" = cópias ligadas por um grupo.
3. **Licença das fontes:** importar é instalar (o usuário responde pela licença que tem); **incorporar no projeto só quando o
   `fsType` permite** (instalável ou editável, com contornos). "Só visualizar e imprimir" não basta, porque o projeto é editável.
4. **GIF:** durações de 0–1 centésimo viram 100 ms (como nos navegadores). Cada quadro do GIF fica ao menos 1 tick: se o GIF é
   mais rápido que o FPS do projeto, a animação fica mais longa e o painel oferece o FPS que preserva as durações (o FPS não entra
   no histórico, regra do editor desde a fase 1). "Sobre os quadros" não muda a duração dos quadros existentes (mudaria todas as
   outras camadas); só os quadros que sobram seguem o GIF.
5. **Áudio:** uma faixa, que começa no início de um quadro (por **índice**: inserir quadros antes dele desloca o tempo, não o
   quadro). Sem tocar ao folhear nem de trás para frente. Volume até 200%. Gravação vira WAV 16 bits.
6. **"Foto" no celular** abre o seletor nativo (Android: galeria/arquivos). Não usei a galeria de fotos do iOS (exigiria chave de
   permissão no Info.plist, que ainda não existe no projeto).
7. **Ogg, Opus, WMA, PSD, SVG, WOFF, PDF, ZIP** são recusados com mensagem, mesmo que o decodificador do sistema às vezes os
   leia: o comportamento fica igual em todas as plataformas.

## 4. Testes executados

| Suíte | Casos | O que cobre |
|---|---|---|
| `tst_media` (nova) | 28 | reconhecer pelo conteúdo (16 formatos; JPEG com nome .png; texto com nome .png; TGA sem extensão); mensagens (HEIC, Ogg, WOFF, PSD, PDF, vazio, inexistente); formatos desta plataforma; **transparência** em PNG, TIFF e TGA RLE (opaco, alfa 0 e alfa 128 exatos); JPEG e TGA opacos; **EXIF** girando 90°; decodificação **reduzida** (inclusive com EXIF); **cabeçalho hostil** (60000 × 60000) recusado em < 2 s; PNG truncado; limite de tamanho; colocação (caber/real); recorte de bordas; **GIF**: estrutura e durações sem decodificar (100/250/40/500 ms), duração 0 → 100 ms, truncado/bloco desconhecido/quadros demais; **exposições pelo tempo acumulado** (inclusive o caso em que arredondar quadro a quadro erraria) e FPS sugerido; quadros **compostos** (descarte, quadros parciais otimizados), escala, **cancelar** (pelo sinal e pelo recebedor), limite de quadros; **áudio**: formatos reconhecidos, WAV 8/24/float, AIFF, ida e volta exata WAV/AIFF/AIFF-C sowt/fl32, 6 canais → estéreo, **duração acima do limite recusada pelo cabeçalho**, WAV interrompido, canais/taxa/compressão inválidos, lixo; forma de onda; tempo dos quadros pelas exposições; **mixer** (trecho, deslocamento, volume, 1 → 2 kHz, mono/estéreo); **fontes**: TTF/OTF/TTC, licença e URL, fsType (restrita, visualizar, editável, só bitmaps, bits conflitantes, coleção = a mais restritiva), arquivos quebrados |
| `tst_import` (nova) | 36 (+1 pulado) | menu por plataforma; **imagem** no quadro (posição, transparência, desfazer), **por cima de um traço sem apagá-lo**, **camada nova em todos os quadros com um só conteúdo** (prévia por cima antes de confirmar; girada 90°), imagem grande reduzida e encaixada, cancelar, camada bloqueada e arquivos ruins com mensagem; **GIF** (durações → exposições, camada nova, centralizado, transparente, um passo), FPS ajustado, quadros repetidos compartilhados, **substituir só com confirmação** (cancelar = nada mudou; confirmar = troca, mantém exposições), **cancelar durante a decodificação**, 240 quadros, **orçamento de memória** (recusa e aceita com escala menor), camada bloqueada; **texto** (prévia exata sem gravar, um passo, pintado em vermelho no quadro), tocar/arrastar/tocar fora pelo canvas **mantendo a ordem dos traços**, apagar o conteúdo = excluir, **cópias na camada** (conteúdo em todas, posição só na editada, excluir todas), **converter em desenho com os mesmos pixels**, Transformar mantém o texto vetorial, trocar de quadro/ferramenta confirma, camada bloqueada, desenho mudando por baixo cancela; **fontes** (instalável vai junto, restrita/visualizar não, editável OTF vai, duplicada, quebrada, filtro, remover) e **negrito/itálico só quando existem** (TTC com Bold), espaçamento; **áudio** (importar, trecho, quadro inicial, volume em um passo por arraste, trecho mínimo, substituir/remover/desfazer sem decodificar de novo), **decodificador assíncrono**, **decodificador real da plataforma em MP3, FLAC, M4A e AAC** (passou aqui), **sincronia** com saída falsa (começa no quadro, entrega o trecho certo, corrige escorregamento de 150 ms, laço, pausa), **vai-e-volta em silêncio na volta**, exposições/FPS deslocam a faixa, sem saída de som, **gravação** com a animação (vira a faixa a partir do quadro; curta demais; cancelar; sem microfone); **dispositivo do sistema** (abaixo); **salvar e reabrir com tudo** (imagem TGA em todos os quadros, GIF, texto com fonte importada, MP3 com trecho/volume): mesmos traços, áudio, fontes e **pixels de todos os quadros**; fonte ausente avisada |
| `tst_compat` (ampliada) | 30 (+5 pulados) | **fixture v5 congelada** (`tests/data/v5/texto-audio.flippad.json`, SHA-256): abre com textos (girado, fonte incorporada, cópias ligadas), áudio e só a fonte usada; o gravador reproduz o arquivo; o texto renderiza igual ao reabrir; **17 adulterações v5 recusadas** (transformação que não é semelhança, escala absurda, texto vazio, tamanho 0, alinhamento/cor inválidos, caixa negativa, NaN, texto sem objeto ou com pontos, trecho do áudio inválido, formato desconhecido, volume, base64 quebrado, forma de onda longa, sem dados) + fontes quebradas/repetidas + "v4" com texto; v4 → v5 só muda a versão |
| `tst_ui` (ampliada) | 76 (eram 65) | menu Adicionar abre cada fluxo (Texto, Áudio, Foto com o **seletor de arquivos real** do QtQuick.Dialogs e o filtro com TGA); **imagem pelo painel** em todos os quadros; **GIF pelo painel sobre desenho → confirmação → substituir**; **texto digitado no canvas** sem disparar atalhos (T, H, S, B, V, espaço), cor/alinhamento, Esc cancela; linha de áudio na timeline e painel; quadro atual visível na timeline depois de importar 240 quadros; **painéis novos com nome falado e dentro da janela em 5 tamanhos, sem avisos do QML** |
| demais 27 suítes | 472 | sem regressão (2 testes de versão ajustados para v5) |
| **Total** | **642 + 6 pulados** | **31/31 suítes** (contagem com `initTestCase`/`cleanupTestCase`) |

- **Autoteste do aplicativo** (`flippad --self-test`), usado nos pacotes: ganhou 4 verificações (decodificadores de imagem
  presentes, texto medido e desenhado com as fontes do pacote, WAV de ida e volta, **QtQuick.Dialogs disponível**). APROVADO.
- **ASan + UBSan + LSan:** 31/31 suítes. O LeakSanitizer acusou memória das **bibliotecas do sistema** (PulseAudio/GStreamer, uma
  vez por processo, ao iniciar o Qt Multimedia); ela fica em `tests/lsan.supp` (nenhuma pilha passa por código do FlipPad). O
  workflow e o `COMO-REPETIR.md` usam o arquivo.
- **Prova de que os testes detectam defeitos** (12 falhas injetadas e revertidas; todas pegas, uma depois de reforçar o teste):
  reconhecer pela extensão; sem limite de pixels do cabeçalho; alfa descartado; exposições quadro a quadro (**não foi pega no
  começo**: o exemplo 100/250/40/500 ms dá o mesmo resultado nos dois jeitos; acrescentei 6 × 130 ms, que diferencia); quadros
  repetidos sem compartilhar; substituir sem confirmação; cancelar ignorado; Transformar sem atualizar o texto; fonte restrita
  incorporada; áudio sem correção de escorregamento; mixer ignorando o início do trecho; gravador perdendo o volume.
- **Áudio em dispositivo:** com um servidor PulseAudio de saída nula, o teste `systemAudioDevicesAreWiredUp` confere que o
  `QAudioSink` é aberto, pede amostras ao mixer e para ao pausar. **O ritmo não pôde ser verificado:** essa saída nula não consome
  em tempo real neste ambiente (até o `pacat` leva 3 s para tocar 2 s), e não há microfone (o teste de gravação real é pulado).
- **Achados durante a fase:** (a) o plugin TGA do Qt não lê RLE nem o TGA 24 bits do Pillow → decodificador próprio; (b) o
  GStreamer do Qt 6.4 falhou no AIFF (o FFmpeg leu) → WAV/AIFF por decodificadores próprios; (c) o modo "puxar" do `QAudioSink`
  parou depois do primeiro buffer no PulseAudio → saída em modo "empurrar" com temporizador; (d) com o atraso fixo do
  dispositivo (~70 ms) a correção de escorregamento recomeçava o áudio sem parar → agora mede o atraso uma vez (depois de 100 ms
  tocados) e só corrige a **variação**; e desliga a correção se houver 3 recomeços em 3 s; (e) a barra de cima não cabia em 360 px
  com o botão novo → botões de 40 px em telas estreitas; (f) o painel de texto escondia o Stage no celular → fica embaixo; (g) na última rodada o teste de "painéis dentro da janela" pegou que esse painel ficava com a **altura congelada** (644 px em qualquer janela, saindo da tela em 360 × 640 e 800 × 600): trocar a âncora de cima pela de baixo deixava as duas ligadas por um instante e o Qt fixava a altura → posição por `y`, sem trocar âncoras (a captura do celular foi refeita).

## 5. Medições (Release, 2 núcleos)

`bench_stress --frames 1 --import-probe` — dados brutos em `docs/medicoes/v3-fase7-import-probe.txt`.

| Medida | Valor |
|---|---|
| Foto JPEG 4000 × 3000: inteira / já reduzida para 1920 × 1080 | 65 ms (45,8 MB de pixels) / 24 ms (5,9 MB) |
| GIF de 240 quadros 320 × 240 até entrar no projeto (decodificar + gravar) | 63 ms; 70 MB de pixels na memória |
| Texto de 2 linhas, 48 px: medir + desenhar | 0,07 ms |
| Prévia ao digitar (célula com conteúdo do GIF) | 0,06 ms por tecla |
| WAV de 3 min estéreo (30 MB): decodificar / forma de onda | 53 ms / 22 ms (18 000 valores, 17 KB no projeto) |
| Mixagem com conversão 44,1 → 48 kHz e volume | 5,9 µs por bloco de 10 ms (0,06% de um núcleo) |
| Projeto com esse WAV: salvar / abrir / arquivo | 101 ms / 301 ms / 40 MB |

GIFs ficam como pixels prontos na memória (4 bytes por pixel do quadro, só a área com tinta); no arquivo, comprimidos.

## 6. Compilar e testar

Igual às fases anteriores, com os pacotes novos (Ubuntu): `qt6-multimedia-dev qt6-image-formats-plugins
qml6-module-qtquick-dialogs qml6-module-qtquick-controls qml6-module-qtquick-templates qml6-module-qt-labs-folderlistmodel`.

```bash
python3 scripts/make-import-fixtures.py      # recria as fixtures (Pillow, fontTools, ffmpeg); já estão no repositório
./build-rel/tests/bench_stress --frames 1 --import-probe
./build/tools/flippad_shot --add-menu | --import-image demo | --import-panel arquivo.gif | --gif arquivo.gif | --text-demo |
                           --audio demo --audio-panel --out x.png
```

## 7. Limitações conhecidas

- **Nada de áudio foi ouvido**: a sincronia foi verificada com uma saída falsa (relógio controlado) e a ligação com o Qt
  Multimedia com uma saída nula que não toca em tempo real. Precisa de teste em aparelho (alto-falante, Bluetooth com atraso
  grande, microfone). O atraso fixo é compensado pelo buffer pedido (80 ms); atrasos maiores (Bluetooth) ficam medidos e
  tolerados, mas o som chega depois do quadro.
- **Pacotes não gerados nesta fase:** os workflows foram atualizados (módulos `qtmultimedia qtimageformats`, conferência de
  `Qt6Multimedia.dll`, `qtiff.dll`, `QtQuick/Dialogs` no Windows; pacotes apt no Linux; plugins no AppImage), mas não rodaram.
  No AppImage (Qt 6.2 do Ubuntu 22.04), MP3/FLAC/AAC/M4A dependem do GStreamer do sistema; WAV/AIFF funcionam sempre.
- **Android/iOS:** o pedido de permissão do microfone usa a API do Qt 6.5 (pacotes); no iOS faltam as chaves
  `NSMicrophoneUsageDescription`/`NSPhotoLibraryUsageDescription` no Info.plist (sem elas a gravação é negada pelo sistema).
- **HEIC** não decodifica neste ambiente (sem plugin); funciona onde o Qt tiver (macOS/iOS com qtimageformats, KImageFormats).
- O texto guarda a caixa medida ao criar: se a fonte faltar em outro aparelho e a substituta for bem mais larga, a sobra além da
  folga pode ser cortada (há aviso de fonte ausente). Fontes com licença restrita nunca viajam no projeto.
- Imagens importadas viram pixels; não há "objeto imagem" reeditável. Sem recorte de imagem na importação.
- Áudio por índice de quadro (decisão 5); sem tocar ao folhear; sem exportar o áudio junto (a exportação continua de imagens).
- Cópias de texto "na camada" só existem nos quadros que já existiam ao criar (quadros novos não recebem a cópia).
