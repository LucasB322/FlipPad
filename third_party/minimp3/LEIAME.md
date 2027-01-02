# minimp3 (decodificador de MP3)

- Origem: https://github.com/lieff/minimp3, commit `6a249cb828393d08e23d2e560b6128ee41acbdec`.
- Licença: **CC0 1.0** (domínio público), texto em `LICENSE`.
- Arquivos copiados sem alteração: `minimp3.h` e `minimp3_ex.h`.

O FlipPad decodifica MP3 com este código em todas as plataformas. Antes, o MP3 dependia do Qt Multimedia, que pode
ficar sem decodificador sem avisar (ver `docs/v3/13-correcoes-renderizacao-importacao-interface.md`). A implementação é
compilada uma vez, em `src/media/Mp3Decoder.cpp`, com `MINIMP3_ONLY_MP3` e `MINIMP3_NO_STDIO` (só MP3, só da memória).
Para atualizar: copie os dois arquivos de uma versão nova e rode o `tst_media`.
