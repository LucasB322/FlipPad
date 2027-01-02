# FlipPad 3D 4.0.0 — Mega Update (versão candidata)

> **Situação:** versão **candidata**, ainda **não lançada**. O código está pronto para os testes de produção nas
> plataformas, mas a publicação depende de itens que não se resolvem com código (veja "Antes de publicar"). Nada aqui
> declara compatibilidade com uma plataforma que não foi testada nela.

## O que há de novo

### Áudio, sons, vídeos e imagens (Parte 1)
- **Área de Áudio**: várias faixas e clipes, forma de onda, cortar, dividir, duplicar, fades, keyframes de volume.
- **Albums**: biblioteca de sons fora dos projetos, com 16 sons de fábrica sintetizados pelo próprio programa.
- **Camadas de imagem** e **de vídeo** (MP4/MOV no computador), com o arquivo original guardado no projeto;
  "Preparar rotoscopia".
- **Formato v6**: um arquivo só com o projeto e os arquivos originais, conferidos por SHA-1.

### Pincéis e efeitos (Parte 2)
- Motor de pincéis v3, biblioteca nova (busca, prévias, coleções), Blob, 35 pontas originais, balde com 3 tipos.
- **Linha viva** (line boil) no pincel, em desenhos prontos, em sequências de quadros e na camada; converte em desenhos
  editáveis.
- **24 efeitos** em 4 grupos, com **chaves de animação** e efeitos animados.

### Experiência definitiva (Parte 3)
- **Abertura nova**, feita a partir do vídeo de referência: o caderno da logo entra como recorte de papel, a estrela
  aparece e a tira mostra o progresso real; o final só começa quando o aplicativo está pronto.
- **Teatro** sobre papel laranja, projetos como caderninhos de espiral, favoritos como adesivos e **Lixeira** com
  restaurar e apagar de vez.
- **Editor** com ferramentas agrupadas pela finalidade, barra de cima em grupos, tipo de cada camada e efeitos
  ("fx") visíveis na timeline e no painel de camadas, ajustes avançados do pincel um grupo por vez.
- **Acessibilidade**: nome para leitores de tela em todos os botões só de ícone; contraste AA no botão principal;
  "Reduzir animações" vale para todas as animações da interface (também nos Ajustes).
- **Ajustes > Sobre**: versão, o que a compilação tem e o inventário de licenças.

### Correção do carregamento no Android e ateliê de papel (dez/2026)
- **"Montando o ateliê…" sem fim no Android**: a interface monta por trás da abertura num ritmo próprio, que não
  depende de quantos quadros a tela desenha (a causa medida está em `docs/v4/ABERTURA-ANDROID.md`). Se a montagem
  falhar, a abertura mostra o erro em vez de ficar parada; cada abertura deixa um registro (Ajustes > Sobre > "Copiar
  registro da abertura"; no Android também vai para o logcat).
- **Abertura nova em papel**, a partir dos vídeos de referência: o caderno de capa escura cai e abre, triângulos de
  papel montam a estrela, o caderno vira um flipbook enquanto espera e, quando tudo está pronto, a logo se completa, o
  confete estoura e a abertura vira como uma página. É desenhada na GPU, sem repintar nada a cada quadro.
- **Movimento de papel na interface inteira**: painéis, janelas, menus, diálogos e avisos desdobram ao abrir e dobram ao
  fechar (sempre do mesmo jeito); trocar entre Teatro e editor assenta a folha nova; botões levantam a sombra ao apontar,
  quicam ao tocar e levam um "carimbo" ao ligar (ferramenta, aba); camadas escolhidas dão um pulinho; avisos viram
  bilhetes de papel; "trabalhando" é a estrela pulando.

### Ateliê de papel 3D (dez/2026, experimental)
- **Janelas de papel**: os painéis flutuantes (pincéis, cores, ajustes, efeitos, gestos, camadas no celular, mídia)
  ganham uma aba para mover, um canto dobrado para mudar o tamanho, vêm para a frente ao toque, recolhem numa aba
  colorida no divisor e voltam ao mesmo lugar; a organização fica guardada e "Restaurar organização" volta ao início.
- **Modos**: Completo, Desenho, Animação e Tela limpa (botão Ateliê ou Ctrl+1…4), sem perder nada do trabalho.
- **Timeline recolhível** (arrastar além do fim, a dobra do divisor ou Ctrl+J) que volta na mesma altura.
- **Ferramentas e pincel em janelas**, bibliotecas com abas de cores próprias e cartões de papelão; escolher um pincel
  dobra a biblioteca (fixada, ela fica).
- **Material 3D** nos botões e painéis (espessura, luz, a face que afunda) e uma **abertura** mais ousada (caderno com
  espessura caindo em perspectiva, estrela de origami girando em 3D, sol de tiras de papel no final).
- **Segunda leva — papel de verdade** (as imagens de referência): sem contorno de tinta; papel cortado com espessura,
  sombra macia e fibras sobre papelão kraft; a timeline num caderno de espiral de arame; ícones coloridos por função.
- **Quatro aberturas em papel**: Brilho (o vídeo de referência, a de fábrica), Folheando, Capa e Dobradura; Ajustes
  escolhe uma ou alterna a cada abertura, e "Ver" mostra a escolhida.

## Compatibilidade de projetos
- Abre projetos de todas as versões anteriores (formatos v1 a v5) e o v6. As fixtures de cada formato ficam congeladas
  nos testes (`tests/data/v1` … `v6`).
- Ao salvar por cima de um projeto antigo, o original fica guardado ao lado (`<arquivo>.v5`).
- Um FlipPad anterior à 4.0 não abre o v6 (recusa com mensagem clara, sem perder dados).

## O que foi testado (nesta máquina: Ubuntu 24.04, GCC 13.3, Qt 6.4.2, FFmpeg 6.1, sem GPU)
- Todos os testes automáticos (ctest), incluindo a interface completa e o teste de produção (`tst_production`): um
  projeto realista com 9 camadas, pincéis v3, linha viva, imagem, vídeo, áudio e efeitos com chaves. Desfazer tudo e
  refazer tudo dá os mesmos quadros pixel a pixel, salvar e reabrir também, e as exportações GIF, PNG e MP4 com áudio
  saem com o número certo de quadros.
- A interface também com a fonte do CI (DejaVu Sans, mais larga): nenhum botão fica cortado nos painéis em 5 tamanhos
  de janela (`tests/fonts/fontconfig-dejavu.conf`).
- AddressSanitizer + UBSan + LeakSanitizer nos testes das partes novas; sintaxe para Windows (mingw) e para a libc++
  (a biblioteca do Android); compilação sem FFmpeg.
- Medições: `docs/medicoes/` (vídeo, efeitos, pincéis).

- Abertura (dez/2026): a inicialização de verdade (`flippad --startup-check`) com o laço de desenho básico e com o de
  linha separada (o do Android), também sob AddressSanitizer; a vigia da abertura e os sons em segundo plano sob
  ThreadSanitizer; uma interface com defeito mostra o erro na abertura (teste).

## O que NÃO foi testado aqui
- **Nenhum aparelho Android de verdade** (e nenhum emulador: esta máquina não tem o SDK/NDK). Para conferir no Android:
  o workflow **Android (emulador)** abre o APK num Android 13 e só passa se a abertura chegar ao Teatro; no aparelho,
  instale o APK do workflow Pacotes e, se ainda travar, copie o registro (Ajustes > Sobre) ou o logcat (`[abertura]`).
- Rodar com o Qt 6.5.3 (o do Android, do Windows e do iOS no CI): aqui só há o Qt 6.4.2 do Ubuntu.
- Compilar e rodar no **Windows, macOS, Android e iOS** (o CI do repositório faz isso: `docs/COMO-RODAR-O-WORKFLOW.md`).
- Toque, caneta e gestos em aparelhos de verdade; leitores de tela (TalkBack, VoiceOver, Narrator, Orca).
- GPU real; desempenho em celulares; vídeos 4K, HEVC e de taxa variável.
- Ateliê de papel (dez/2026): arrastar janelas, o canto dobrado e a aba da timeline com o DEDO num aparelho de verdade
  (aqui só mouse e toque simulados pelo Qt); a fluidez das janelas e da abertura nova numa GPU de celular.
- As quatro aberturas de papel num celular de verdade: o tempo de pintar as peças (medido só nesta máquina) e a
  fluidez na GPU do aparelho; a aparência com a densidade de tela de cada aparelho.
- O protótipo 3D do editor (Ajustes): é só para aprovar a linguagem visual; o editor de verdade ainda não usa esse
  sistema. Não foi aberto num celular nem no Windows.

## Limitações conhecidas
- Efeitos rodam na CPU: os mais pesados levam 90–270 ms na primeira vez que um quadro 1920×1080 aparece (depois, cache).
  Um efeito animado pesado deixa a primeira passada da reprodução lenta.
- Vídeo no celular ainda não funciona (sem FFmpeg); FLAC/AAC/M4A/AC3 no celular dependem do decodificador do sistema.
- Arrastar a agulha num vídeo com quadros-chave raros engasga (até ~0,5 s por quadro novo, medido).
- "União" do Blob é visual; as chaves dos efeitos ficam no painel de efeitos (a timeline ainda não mostra os losangos).

## Antes de publicar (pendências que não são código)
1. **Licença do FlipPad** (`LICENSE`): sem ela não dá para redistribuir. Ela decide também o FFmpeg GPL do AppImage
   (`docs/LICENCAS.md`).
2. **Assinaturas**: Windows (Authenticode), macOS/iOS (Apple Developer + notarização), Android (chave da Play Store).
3. **Testes de produção nas plataformas** (CI verde + aparelhos) e revisão com leitores de tela.
4. Uso do nome "FlipPad" e da inspiração no Flipnote (marcas de terceiros).

## Como gerar os pacotes
Os workflows do repositório (`.github/workflows`: CI, Pacotes, Windows (testes), iOS, Sanitizers) compilam, testam e
empacotam cada plataforma; o passo a passo está em `docs/COMO-RODAR-O-WORKFLOW.md` e `docs/DISTRIBUICAO.md`. Localmente
(Linux): `cmake -S . -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build-rel && ctest --test-dir build-rel`
e depois `build-rel/src/app/flippad --self-test captura.png` (o teste de aceitação embutido).
