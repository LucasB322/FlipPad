# V.3.1 — Correções de renderização, importação e interface

Pedido: "Correção de bugs, ajustes de interface e restauração de funcionalidades" (dezembro de 2026), com a ordem
sugerida pelo usuário: primeiro **renderização** e **importação**, depois o **visual**. Este relatório registra o que foi
investigado, a causa de cada problema, a correção e como ela foi verificada. Nada aqui foi testado em Windows, Android
ou iOS de verdade: só no Linux (renderizador por software e OpenGL) e com verificações de compilação contra o Qt 6.5.3.

## 1. Rastros fantasmas ao dar zoom e no Backstage

![Antes e depois](../img/v3-1-rastro-antes-depois.png)

**Causa.** O desenho (`DrawingCanvasItem`) é um `QQuickPaintedItem` que repinta só a região suja quando pode. O Qt guarda
"repintar tudo" como um retângulo **nulo**, e um pedido parcial no mesmo quadro troca esse nulo pelo retângulo pequeno
(`qquickpainteditem.cpp`, igual no Qt 6.4 e no 6.5.3):

```
if (rect.isNull() && !d->dirtyRect.isNull())   // "tudo" depois de um parcial: vira tudo
    d->dirtyRect = contentsBoundingRect().toAlignedRect();
else
    d->dirtyRect |= (contentsBoundingRect() & rect).toAlignedRect();  // parcial depois de "tudo": vira parcial
```

O zoom, mover a vista, mudar o Backstage, trocar de quadro e redimensionar pedem "tudo". O contorno do pincel sob o mouse
pede um repinte parcial, e o Qt **reenvia o hover a cada quadro em que algo mudou** (`qquickdeliveryagent.cpp`,
"frame-sync hover"). Assim, com o mouse sobre o desenho, quase todo repinte inteiro virava parcial: só a região do
contorno era pintada e o resto da tela ficava com a imagem anterior. Ao redimensionar era pior: a imagem nova do item
começa transparente e só o retângulo pequeno era pintado.

**Correção (na origem, 1 arquivo).** Todo repinte inteiro do desenho passa por `repaintAll()`, que pede o **retângulo
inteiro** em vez do nulo: a união com qualquer pedido parcial continua sendo a vista toda. Mudar de tamanho também pede o
repinte inteiro. Os repintes parciais (traço ao vivo, contorno do pincel) continuam parciais, então desenhar não ficou mais
caro.

**Verificação.** Critério: depois de cada passo, com quadros de verdade no meio, a tela tem de ser igual à mesma vista
pintada do zero (diferenças de até 2 por canal são arredondamento do QPainter, não sobra).

| Situação (`tst_canvas`, mouse sobre o desenho) | Código antigo: pixels sobrando | Corrigido |
|---|---|---|
| zoom pela roda | 2 101 | 0 |
| girar a vista (Alt+roda) | 7 674 | 0 |
| mover a vista | 8 957 | 0 |
| Backstage: mudar a margem | 16 156 | 0 |
| redimensionar | 6 167 (61 276 no OpenGL) | 0 |
| trocar de quadro ("quadros anteriores visíveis") | 5 364 | 0 |
| desenhar e dar zoom | 0 (o parcial vem antes) | 0 |

- No editor inteiro (`tst_ui`, Backstage aberto e fechado pelos Ajustes 5 vezes, com zoom pela roda): o código antigo
  deixa 62 769 pixels de sobra no primeiro zoom; o corrigido, 0.
- Os mesmos testes passam no **OpenGL** (Mesa llvmpipe, Xvfb), além do renderizador por software. No OpenGL o código
  antigo falha do mesmo jeito: a causa não depende do renderizador. Windows usa D3D11 e Android OpenGL ES, ambos pelo
  mesmo QRhi, mas **não foram testados aqui**.
- Achado lateral: sem recorte, o QPainter rasteriza um anel girado com outro antisserrilhado (56 pixels num giro de 10°);
  por isso a referência dos testes é pintada pelo mesmo caminho do programa.

## 2. Importação de áudio (MP3)

**Causa.** Desde a fase 7 o MP3 era decodificado pelo `QAudioDecoder` do Qt Multimedia. O código do áudio quase não mudou
desde então; o problema está em como o Qt escolhe o "backend" (qtmultimedia v6.5.3, `qplatformmediaintegration.cpp`):

- no Windows, Linux e Android, o Qt 6.5 escolhe o plugin **ffmpeg** sempre que o **arquivo** dele existe;
- se o plugin não carrega (por exemplo, faltam as DLLs do FFmpeg que ele espera), o Qt passa a um backend **vazio**,
  sem tentar o nativo, só com um aviso no registro;
- com o backend vazio, `QAudioDecoder::start()` **não faz nada e não avisa**: o FlipPad ficava em "Lendo…" para sempre, a
  faixa nunca aparecia e qualquer importação seguinte era recusada. No Qt 6.4 o programa **fechava** (`qFatal`).

O pacote do Windows leva o plugin ffmpeg do Qt 6.5.3 (que espera o FFmpeg 6.0) e o FFmpeg 8.1 da exportação (outros nomes
de DLL). É o cenário provável no seu Windows, mas **não foi possível confirmar aqui**.

**Correções.**
- **MP3 decodificado pelo próprio FlipPad** (minimp3, CC0, em `third_party/minimp3`), numa thread de fundo, igual em toda
  plataforma: não depende do Qt Multimedia nem do FFmpeg. Desconta a etiqueta ID3 e o atraso/enchimento do codificador
  (cabeçalho LAME): a duração é a do áudio de verdade (1,500 s em vez de 1,54 s), e é isso que mantém a sincronia.
- **Escolha do backend conferida** (`MediaBackendChoice`): antes do primeiro uso, o FlipPad lê os plugins de áudio do Qt e
  tenta carregar o que o Qt escolheria. Se ele falha e outro carrega, pede o outro (`QT_MEDIA_BACKEND`); se nenhum carrega,
  o Qt Multimedia não é usado (o som fica indisponível com o motivo, sem travar nem fechar).
- O decodificador do sistema (FLAC, AAC, M4A) confere `isSupported()` e tem um **prazo de 20 s sem sinal de vida**: nunca
  mais fica "lendo" para sempre.
- A lista de formatos diz a verdade: "MP3, WAV, AIFF" sem o decodificador do sistema; com ele, também FLAC, AAC e M4A.
- O autoteste (`--self-test`) mostra qual backend de áudio carregou **no pacote**: `SELFTEST info : áudio do Qt: …`. No
  workflow do Windows, essa linha é a evidência que falta.

**Verificação.**
- `tst_media`: duração exata (0,25 s e 1,5 s), estéreo, amplitude de cada canal, a pausa no lugar certo, forma de onda,
  arquivo cortado (fica o que deu), lixo/vazio/WAV recusados, limite de duração antes de decodificar, cancelamento, e
  **sincronia** pelo mesmo mixer da reprodução e da exportação (início deslocado e trecho aproveitado).
- `tst_audio` (novo), registrado duas vezes no CTest: normal e **`tst_audio_sem_sistema`** (`QT_MEDIA_BACKEND=naoexiste`,
  o pacote em que o plugin do Qt não carrega). Nos dois: MP3 importado, salvo, aberto de novo, desfeito e refeito; sem o
  sistema: som indisponível com o motivo, FLAC recusado na hora, MP3 e WAV entram. Também a escolha do backend (o
  preferido falha e o nativo carrega, nenhum carrega, pedido explícito, plugins embutidos).
- `tst_ui`: MP3 pelo menu Adicionar → Áudio aparece na timeline, dentro do painel, com tom-pausa-tom, e volta ao reabrir.
- Injeção de falhas: com o MP3 de volta no decodificador do sistema, 2 testes falham; sem conferir o backend, 1 falha.
- ASan/UBSan sem erros. TSan com as opções do workflow de sanitizadores: 0 avisos (sem elas, os avisos são todos de dados
  passados pela fila de eventos do Qt, que não é instrumentado, inclusive no código antigo do GIF).
- Compilação conferida contra os cabeçalhos do Qt 6.5.3 (MinGW, como Windows) e com clang 14 + libc++ (como o NDK 25).

## 3. Importação de imagens

![Antes e depois](../img/v3-1-imagem-antes-depois.png)

**Causa: a mesma da seção 1.** A imagem entrava no quadro (a miniatura da camada e a da timeline mostravam), mas confirmar
com o mouse sobre o desenho (Enter, ou o mouse ainda ali) pedia um repinte inteiro que virava parcial: o desenho na tela
continuava sem a imagem. Com o código antigo, nem a pré-visualização aparecia enquanto ela era colocada.

**Verificação** (`tst_ui`, pelos botões de verdade: Adicionar → "Colocar" → Enter): a imagem aparece ao colocar e ao
confirmar; some no quadro 2 (vazio) e volta no quadro 1; continua lá depois de salvar, abrir outro projeto e reabrir; e
sem sobra na tela em nenhum passo. Com a renderização antiga, o teste falha já ao colocar. Os testes do modelo
(`tst_import`) já passavam: o problema era só o que a tela mostrava.

## 4. Parte visual

(em andamento: painel de camadas, paleta de cores, ícones, revisão geral)
