# Inventário de licenças das dependências distribuídas

Levantamento técnico do que vai dentro de cada pacote. **Não é parecer jurídico**: antes de publicar, confirme com
quem puder dar esse parecer.

| Componente | Onde vai | Licença | Obrigação principal |
|---|---|---|---|
| **FlipPad (este código)** | todos | **NÃO DEFINIDA** (não existe arquivo `LICENSE`) | **Bloqueio**: sem licença, terceiros não podem redistribuir; e não dá para cumprir a GPL abaixo |
| Qt 6 — Core, Gui, Qml, Quick, Multimedia | todos | LGPLv3 (ou comercial) | ligação dinâmica (como já é feito: `.so`/`.dll` separadas); entregar o texto da licença e permitir trocar as bibliotecas; avisar onde obter o código do Qt. No iOS a ligação é estática: exige permitir relink (entregar os objetos) ou licença comercial do Qt |
| FFmpeg (libavcodec, libavformat, libavutil, libswscale, libswresample) — **Windows** | `.exe` | LGPL 2.1+ (build "lgpl-shared" do BtbN, sem x264/x265) | DLLs separadas ao lado do executável (feito) + `FFmpeg-LICENSE.txt` (feito) + oferta do código-fonte |
| FFmpeg do Ubuntu — **Linux (AppImage)** | AppImage | LGPL 2.1+, **mas ligado a libx264 e libx265 (GPL 2+)** — verificado com `ldd` na libavcodec do Ubuntu | **Bloqueio**: o pacote distribui código GPL. Opções: (a) licenciar o FlipPad sob GPL e oferecer o código-fonte; (b) trocar por um FFmpeg LGPL sem x264/x265 (H.264/HEVC ficariam sem codificador no Linux, ou usar VA-API/OpenH264) |
| libx264, libx265 | AppImage (via FFmpeg) | GPL 2+ | ver linha acima. Além disso, H.264/HEVC têm patentes (MPEG LA/Access Advance) cuja situação depende do país |
| Demais dependências da libavcodec do Ubuntu (libmp3lame, libopus, libdav1d, libaom, libvpx, libsvtav1…) | AppImage | LGPL/BSD/MIT conforme o pacote | `copyright` de cada uma copiado para `usr/share/doc` (o script copia libavcodec/libavformat/x264/x265; **as outras ainda não** — pendência) |
| Fontes DejaVu Sans (regular e negrito) | AppImage | licença livre Bitstream Vera + domínio público | manter o aviso (feito: `usr/share/doc/fonts-dejavu-core/copyright`) |
| Mesa/libGL/EGL de reserva | AppImage | MIT | manter o aviso — **pendência**: o script não copia o `copyright` delas |
| minimp3 (decodificador de MP1/MP2/MP3), `third_party/minimp3` — V.3.1; MP1/MP2 no Mega Update | todos (compilado no programa) | **CC0 1.0** (domínio público) | nenhuma; o texto fica em `third_party/minimp3/LICENSE` |
| Leitura de vídeo (MP4/MOV) pelo FFmpeg — Mega Update | Windows, Linux, macOS (onde o FFmpeg vai junto) | a mesma do FFmpeg de cada pacote (linhas acima) | decodificar H.264/HEVC também é coberto por patentes em alguns países (mesma observação da linha da libx264) |
| Sons de fábrica dos Albums (16 sons) — Mega Update | todos | **sintetizados pelo próprio programa** (`src/media/SoundSynth.cpp`), sem nenhum arquivo ou amostra de terceiros | segue a licença do FlipPad |
| Pontas de pincel de fábrica (35: Natureza, Cenários, Texturas, Elementos) — Mega Update, Parte 2 | todos | **desenhadas pelo próprio programa** (`src/drawing/BrushTips.cpp`, gerador determinístico), sem imagens de terceiros; nenhum pacote comercial (ex.: Moho) foi copiado | segue a licença do FlipPad |
| Música ambiente e efeitos da interface (`PaperCraft/sons`) — PaperCraft 4.2.0 | todos os da versão PaperCraft | **compostos e sintetizados pelo projeto** (código em `PaperCraft/sons/fonte`), sem gravações, amostras ou melodias de terceiros; ver `docs/SONS-DO-APLICATIVO.md` | segue a licença do FlipPad |
| Fontes FlipPad Japones, Coreano e Chines (`PaperCraft/fontes`) — PaperCraft 4.2.0 | todos os da versão PaperCraft (dentro do programa) | **SIL Open Font License 1.1**: recortes da Noto Sans CJK, com o nome da família trocado | manter o texto da licença junto (`PaperCraft/fontes/LICENCA-OFL.txt`, também dentro do programa); não vender as fontes sozinhas |
| Ilustrações das Configurações e do Tutorial (`PaperCraft/arte`) — PaperCraft 4.2.0 | todos os da versão PaperCraft | desenhadas pelo projeto (gerador em `PaperCraft/arte/fonte`) | segue a licença do FlipPad |
| Traduções (`PaperCraft/i18n`) — PaperCraft 4.2.0 | todos os da versão PaperCraft | feitas para o projeto | segue a licença do FlipPad |
| Qt TextToSpeech (leitura do Tutorial em voz alta) — PaperCraft 4.2.0 | Windows e Android, quando o módulo está no Qt de quem compila | LGPLv3 (ou comercial), como o resto do Qt | a mesma da linha do Qt; a voz é a do sistema |
| Fontes de teste `tests/data/import/*.ttf/.otf` | **não** vão nos pacotes | geradas pelo projeto | — |
| Áudio de teste `tests/data/import/tom-pausa-tom.mp3` | **não** vai nos pacotes | gerado pelo projeto (ffmpeg + LAME, tons senoidais) | — |
| Áudios e vídeos de teste `tests/data/import/tone*.*`, `video-*.mp4/.mov` | **não** vão nos pacotes | gerados pelo projeto (ffmpeg, sinais sintéticos); comandos em `tests/data/import/LEIA-ME-video.txt` | — |
| Marca (logo, ícones, ilustrações das ferramentas) `branding/` | todos | desenhada para o projeto (`branding/fonte/desenhar.py`); ícones gerados por `flippad_marca` | segue a licença do FlipPad |

## Antes de publicar

1. Escolher e adicionar a licença do FlipPad (`LICENSE`). Ela decide a opção para o FFmpeg do Linux.
2. Resolver o FFmpeg GPL do AppImage (opção a ou b acima).
3. Incluir no pacote os TEXTOS completos das licenças. Feito no Mega Update: Ajustes > Sobre > Licenças mostra este
   inventário dentro do aplicativo; os textos completos (LGPL, licenças das bibliotecas) ainda só vão nas pastas `doc`
   dos pacotes.
4. **O nome.** Já existe na App Store o *DigiCel FlipPad Animation App* (DigiCel Inc.), de animação quadro a quadro, a mesma
   finalidade (<https://apps.apple.com/us/app/id639401327>, visto em 30/12/2026). Decidir se o nome fica ou muda **antes** de
   publicar e de fixar o identificador do aplicativo, com uma busca de marcas (no Brasil, no INPI). Verificar também a identidade
   inspirada no Flipnote (marca de terceiros).
