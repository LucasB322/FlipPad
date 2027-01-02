# Os sons do aplicativo (versão PaperCraft)

São os sons da interface, não os da animação (esses ficam na Área de Áudio). Todos foram criados para o FlipPad e gerados por
código que está no projeto: não há gravação, amostra nem melodia de terceiros.

| Som | Arquivo | Quando toca |
|---|---|---|
| Música ambiente "Ateliê à tarde" | `PaperCraft/sons/bossa-nova.mp3` | só na folha **Criar Novo**; some em transição suave ao sair |
| Rascunho a lápis (4 versões que se alternam) | `rascunho-1.wav` a `rascunho-4.wav` | ao apertar um botão comum |
| Chocalho (2 versões) | `chocalho-1.wav` e `chocalho-2.wav` | depois de uma exclusão **confirmada** e concluída; nunca ao cancelar |

A música é uma bossa nova instrumental de violão, com ganzá e aro muito leves: 32 compassos a 112 por minuto, um laço de 68,571 s
que emenda sem falha. Quem quiser provar a origem ou mudar o arranjo tem o código que a compõe e toca:

```
python3 PaperCraft/sons/fonte/bossa_nova.py     # refaz o MP3 (numpy, scipy e ffmpeg com LAME)
python3 PaperCraft/sons/fonte/efeitos.py        # refaz os WAV (numpy e scipy)
```

Rodados de novo nesta versão, os dois geraram arquivos iguais, byte a byte, aos do pacote.

## Os controles

Em **Configurações > Áudio**: música ligada ou desligada, efeitos ligados ou desligados, um volume para cada e "Silenciar tudo".
São independentes e ficam salvos. A folha Criar Novo também tem um botão que liga e desliga só a música. Nenhuma função depende de
som: tudo o que toca também aparece na tela.

## Como funciona

`AtelierSounds` (`Sounds`, na QML) decodifica os arquivos ao abrir, com o mesmo decodificador dos áudios do projeto, e toca pela
mesma saída de áudio, em uma instância própria. Só existe uma música, e pedir duas vezes não cria outra. Durante uma gravação pelo
microfone os sons do aplicativo se calam. Sem dispositivo de som, o aplicativo segue mudo, sem erro.

## Acrescentar um efeito

1. Ponha `nome-1.wav` (e `-2`, `-3`..., se quiser variações) em `PaperCraft/sons`, em 16 bits.
2. Acrescente a linha dele na tabela `kEffects`, no começo de `PaperCraft/src/AtelierSounds.cpp`.
3. Toque com `Sounds.play("nome")` na QML.

Papel movido, folha virada, papelão encaixado, lápis desenhando e borracha apagando foram previstos assim e ainda não existem.
