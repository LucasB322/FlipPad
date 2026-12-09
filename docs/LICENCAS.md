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
| Fontes de teste `tests/data/import/*.ttf/.otf` | **não** vão nos pacotes | geradas pelo projeto | — |
| Marca (logo, ícones, ilustrações das ferramentas) `branding/` | todos | desenhada para o projeto (`branding/fonte/desenhar.py`); ícones gerados por `flippad_marca` | segue a licença do FlipPad |

## Antes de publicar

1. Escolher e adicionar a licença do FlipPad (`LICENSE`). Ela decide a opção para o FFmpeg do Linux.
2. Resolver o FFmpeg GPL do AppImage (opção a ou b acima).
3. Incluir no pacote uma tela/arquivo "Sobre e licenças" com todos os textos (hoje só estão nas pastas `doc`).
4. Verificar o uso dos nomes "FlipPad" e da identidade inspirada no Flipnote (marcas de terceiros).
