# FlipPad 3D V.3 · Fase 6 — Gestos e modo Flipbook

Ambiente onde tudo abaixo foi **executado**: Ubuntu 24.04, GCC 13.3, Qt 6.4.2, CMake 3.28, Ninja, 2 núcleos, Qt Quick
por software (offscreen). **Não havia aparelho real disponível**: tela de toque, caneta e trackpad foram testados com
eventos **sintéticos**, entregues pelo mesmo caminho do Qt (QTest para toque; `QWindowSystemInterface` para caneta e
gestos nativos de trackpad). Também não executado: Windows, macOS, Android, iOS e GPU real.

![Modo Flipbook](../img/v3-flipbook.png)

## 1. O que foi entregue

| Pedido | Como ficou | Onde |
|---|---|---|
| **Pan com dois dedos** | Arrastar com dois (ou mais) dedos move a vista. | `stage/CanvasGestures` |
| **Pinch-to-zoom** | Pinça em torno do ponto entre os dedos (o desenho sob eles não foge), com **sensibilidade** ajustável. | idem |
| **Rotação com dois dedos** | Girar os dedos gira a **vista** (o desenho não muda). Só começa depois de 15° (ajustável) para dar zoom sem girar sem querer; ao soltar perto de 0/90/180/270° encaixa. Ângulo aparece na barra do Stage; tocar nele, ou `R`, endireita. Alt + roda também gira. | `StageView` (rotação), canvas |
| **Ajustar à tela com gesto rápido** | **Pinça rápida para dentro** (menos de 60% em até 0,45 s) ajusta o Stage à tela e endireita. No trackpad, o toque duplo inteligente faz o mesmo. | idem |
| **Desfazer / refazer com gesto configurável** | Padrão: **toque com 2 dedos = desfazer**, **toque com 3 dedos = refazer**. Cada um pode ser: nenhum, 2 dedos, 3 dedos ou **toque duplo com 2 dedos** (o mesmo gesto não serve para os dois: escolher um troca o outro). Toques não mexem na vista nem desenham. | `GesturePreferences`, `StageController` |
| **Gestos não atrapalham a caneta** | **Rejeição de palma**: com a caneta encostada, nenhum toque faz nada; se a palma encostou antes e começou um traço, ele é **descartado** quando a caneta chega; até 0,6 s depois da caneta, um dedo sozinho não desenha (dois dedos ainda dão zoom). Um segundo dedo só vira gesto se chegar **junto** (≤ 250 ms) ou com o primeiro ainda parado; depois disso é ignorado e o traço continua (uma palma não apaga o que se desenhou). Opção **"Só a caneta desenha"**: um dedo move a vista. | `CanvasGestures` |
| **Trackpad e mouse** | Gestos nativos (macOS, Windows, Wayland/X11): zoom, rotação, pan e toque duplo inteligente. Mouse: roda = zoom, Alt + roda = girar, botão do meio = arrastar. | `DrawingCanvasItem::event` |
| **Timeline: arrastar o playhead** | Arrastar na régua (já existia). | `TimelinePanel.qml` |
| **Duplo toque amplia a região** | Duplo toque (régua ou células) dobra o zoom com o quadro tocado **parado sob o dedo**; no máximo, volta a ver todos os quadros. | `TimelineController::doubleTapZoom` |
| **Zoom temporal** | Pinça, Ctrl + roda (agora em torno do cursor) e botões, com sensibilidade ajustável. | `zoomAtX` |
| **Escala vertical das linhas** | Botões ▭− ▭+ e **A** (automática), pinça no cabeçalho das camadas ou Ctrl + Shift + roda (18 a 96 px). Linhas que não cabem **rolam** (roda no cabeçalho, Shift + roda nas células, arrastar o cabeçalho com o dedo) e a camada escolhida rola até ficar à vista. Preferência gravada. | `TimelineController::rowHeight` |
| **Navegação entre quadros** | **Tira de folhear** no lugar do contador "n / N": arrastar vira as páginas (sensibilidade ajustável), tocar na metade esquerda/direita = anterior/próximo, roda = um quadro. Também ◀ ▶ e as setas. | `qml/FlipStrip.qml`, `scrubIndex` |
| **Reprodução rápida do início** | Botão ▷ "tocar do início" e `Shift+Espaço`. | `playFromStart` |
| **Centralização do playhead** | Durante a reprodução, a timeline mantém o playhead no meio (preferência); parado, rola só o necessário (como antes: o que se toca não foge do dedo). | `TimelinePanel.qml` |
| **Modo Flipbook em tela cheia** | Ocultar a timeline (`F`, botão ⤢) esconde também a barra superior e os painéis: o **Stage ocupa a área principal** (inteiro, acima da barra). A **barra Flipbook** mantém: pincel, borracha, seleção, transformar, desfazer/refazer, ◀ tira de folhear ▶, novo quadro, tocar do início, tocar/pausar, onion skin, **camada atual** (toque = lista para escolher/mostrar/ocultar) e voltar. Em telas estreitas a barra quebra em linhas (nada fica escondido). Voltar (`F`, `Esc`, botão) devolve o editor completo com **o mesmo estado** (quadro, camada, ferramenta, seleção, zoom/rotação, onion, histórico). | `qml/FlipbookBar.qml`, `EditorView.qml` |
| **Atalhos configuráveis** | Tocar/pausar, **tocar do início**, novo quadro, próximo, anterior, desfazer, refazer, pincel, borracha, seleção, transformar, zoom + e −, ajustar à tela, **endireitar a vista**, tela cheia e **voltar ao Theater** (galeria de projetos). Tocar no atalho grava o próximo (Esc cancela); conflitos com outra ação ou com um atalho fixo são **recusados com o nome de quem usa**; limpar, voltar ao padrão e restaurar todos. | `app/Keymap`, `qml/InputPanel.qml` |
| **Preferências** | Ajustes → **Gestos e toque**: ligar/desligar pan, pinça, rotação, encaixe de 90°, pinça rápida; gesto de desfazer e de refazer; dedo desenha ou só a caneta; rejeição de palma; sensibilidade do zoom, giro mínimo, zoom da timeline e folhear; centralizar o playhead; **reduzir animações**. Ajustes → **Atalhos**. Tudo gravado no `.ini` da interface (valores inválidos voltam ao padrão). | `app/GesturePreferences` |
| **Acessibilidade** | Todo botão tem papel "botão", **nome falado** em português (rótulo, texto ou o nome do ícone) e ação de pressionar para leitores de tela (testado em 5 tamanhos de janela); a tira de folhear se anuncia como "Quadro n de N"; tudo o que os gestos fazem tem botão ou tecla; alvos de toque de 36–52 px; reduzir animações desliga o quique. | `FlipButton.qml` |
| **Sistemas** | Atalhos portáveis (no macOS o Qt troca Ctrl por ⌘; desfazer/refazer seguem o padrão de cada sistema, **com as variações**: Ctrl+Y e Ctrl+Shift+Z valem enquanto refazer estiver no padrão); nomes de tecla do sistema na lista; botão **Voltar do Android** sai do Flipbook, cancela a transformação/filtro ou fecha o painel. | `Keymap`, `EditorView.qml` |

![Vista girada](../img/v3-vista-girada.png)
![Gestos](../img/v3-gestos.png)
![Atalhos](../img/v3-atalhos.png)

## 2. Gestos e teclas

| Ação | Toque | Caneta / mouse / trackpad | Teclado (padrão, configurável) |
|---|---|---|---|
| Mover / zoom / girar a vista | 2 dedos: arrastar / pinça / girar | botão do meio / roda / Alt + roda; trackpad: pinça e giro | `Ctrl+=` `Ctrl+-` |
| Ajustar à tela | pinça rápida para dentro | toque duplo inteligente (trackpad) | `0` |
| Endireitar a vista | tocar no ângulo | idem | `R` |
| Desfazer / refazer | toque com 2 / 3 dedos | botões | `Ctrl+Z` / padrão do sistema (`Ctrl+Y`, `Ctrl+Shift+Z`) |
| Folhear | arrastar a tira "n / N" | idem; roda sobre a tira | `←` `→` |
| Tocar / do início | botões | idem | `Espaço` / `Shift+Espaço` |
| Novo quadro | botão + | idem | `N` |
| Pincel / borracha / seleção / transformar | botões | idem | `B` / `E` / `M` / `Ctrl+T` |
| Modo Flipbook | ⤢ | idem | `F` (sair: `F` ou `Esc`) |
| Theater (projetos) | pasta | idem | `Ctrl+O` |
| Timeline: ampliar ali | duplo toque | duplo clique | — |
| Timeline: linhas | pinça no cabeçalho, arrastar o cabeçalho | Ctrl + Shift + roda; roda no cabeçalho; Shift + roda | — |

## 3. Arquitetura (o que mudou)

```
stage ─────► StageView com rotação (mapas exatos nos dois sentidos, polígonos do Stage/área de trabalho, encaixe);
             CanvasGestures (NOVO: reconhecedor puro — papéis Tool/Pan/Gesture/Ignored, toques, pinça rápida, palma);
             StageViewport: rotação, preferências de gestos e o sinal gestureAction (desfazer/refazer)
rendering ─► DrawingCanvasItem: toque pelo reconhecedor; caneta avisa o reconhecedor (palma); gestos nativos;
             Alt + roda; pintura com a vista girada (Backstage, véu e moldura como polígonos); FrameRenderer usa a
             escala real da matriz (girada)
app ───────► GesturePreferences (NOVO, `gestures`), Keymap (NOVO, `keymap`), TimelineController + TimelineGestures.cpp
             (linhas, zoom em torno do dedo, duplo toque, folhear, tocar do início, nome da camada atual);
             StageController executa desfazer/refazer vindos de gestos; EditorController inalterado (683/700)
qml ───────► FlipbookBar, FlipStrip e InputPanel novos; EditorView com atalhos da Keymap e modo Flipbook ocupando a
             área; TimelinePanel com rolagem/escala das linhas e duplo toque; FlipButton com acessibilidade
```

- **Regras testadas** (`tst_architecture`): `stage` continua só com `domain`; o QML continua com **7 funções JS**
  (nenhuma nova: a gravação de teclas é uma expressão que repassa `event.key` ao C++).
- O reconhecedor não conhece Qt Quick: recebe ids, posições e tempos; por isso 17 casos o testam sem janela.

## 4. Decisões tomadas (validar se discordar)

1. **Gestos de desfazer/refazer**: toque com 2 e 3 dedos (padrão conhecido em apps de desenho), com alternativa de
   toque duplo de 2 dedos. Não usei deslizar com dois dedos: no fluxo flipbook ele colide com o pan.
2. **"Gesto rápido" de ajustar** = pinça rápida para dentro (e toque duplo inteligente no trackpad). Ajustar também
   endireita a rotação.
3. **Rotação gira a vista, não o desenho** (girar o desenho é a ferramenta Transformar). Limite de 15° para começar e
   encaixe em múltiplos de 90° ao soltar (os dois ajustáveis).
4. **Palma**: caneta encostada = toques ignorados; traço de dedo em andamento quando a caneta chega = descartado;
   0,6 s de guarda depois da caneta para um dedo sozinho. Segundo dedo só vira gesto se chegar em até 250 ms (ou com
   o primeiro parado); senão é ignorado. **Nenhum traço longo é apagado por um dedo extra.**
5. **"Theater" = a galeria de projetos** (o painel de projetos; o FlipPad não tem outra "tela inicial"). O atalho sai
   do modo Flipbook e abre a lista.
6. **Modo Flipbook = a tela cheia existente, ampliada**: além da timeline, somem a barra superior e os painéis de
   ferramentas, pincel e camadas; a barra Flipbook concentra o essencial. O tamanho do pincel e as cores ficam fora
   (voltar ao editor completo é um toque).
7. **Centralizar o playhead só durante a reprodução** (parado, centralizar a cada toque tiraria o quadro de baixo do
   dedo).
8. **Atalhos fixos continuam fixos** (copiar/colar quadros, salvar, setas na transformação...), e as ações
   configuráveis não podem usar essas teclas. Desfazer/refazer no padrão aceitam todas as variações do sistema.
9. **Preferências da interface**, não do projeto: gestos e atalhos valem para qualquer projeto; a altura das linhas
   fica com as preferências da timeline.
10. A barra de ferramentas da timeline ganhou 3 botões (linhas) no fim; em janelas de ~1200 px eles ficam depois da
    rolagem horizontal dessa barra (a pinça e Ctrl + Shift + roda fazem o mesmo).

## 5. Testes executados

| Suíte | Casos | O que cobre |
|---|---|---|
| `tst_gestures` (nova) | 17 | um dedo usa a ferramenta na hora; "só caneta" = um dedo arrasta (com folga); 2 dedos juntos descartam o traço e viram gesto; dedo tardio ignorado (traço continua) e o que sobra não faz nada; primeiro dedo parado ainda junta; pan, pinça e rotação (limite, sem salto, encaixe); sensibilidade e partes desligadas; tudo desligado = 2 dedos não viram gesto; entrar/sair dedo sem salto; toques de 2/3 dedos (também chegando um a um), demorado ou com movimento não conta, configurável; duplo toque adiado e resolvido pelo tempo; pinça rápida (e devagar não); palma (antes da caneta, com a caneta, guarda depois, 2 dedos ainda dão zoom, rejeição desligada); caneta durante gesto; cancelamento; **vista girada**: ida e volta exata, pivô parado, pan/zoom no referencial da tela, retângulo visível, ajustar endireita, encaixe, normalização |
| `tst_input` (nova) | 8 | atalhos padrão (do sistema) cobrem as ações pedidas, sem colisões; variações de refazer; atribuir normaliza, recusa outra ação, fixo, sequência dupla, lixo e ação inexistente; persistência só das mudanças; restaurar (inclusive quando o padrão foi tomado), restaurar todos; gravação de teclas (modificador sozinho espera, Keypad ignorado, Shift de símbolos, Esc cancela); nomes em português; **arquivo editado à mão** (duplicado, lixo, fixo, faixa, gestos iguais, booleano inválido); preferências trocam gestos e chegam à vista; contas da timeline (folhear, zoom em torno do dedo, limites, duplo toque, linhas, tocar do início) |
| `tst_ui` (ampliada) | 65 (eram 48) | **no canvas real**: toques de 2/3 dedos desfazem/refazem sem mexer na vista, reconfigurar e desligar; pan + pinça + rotação com dois dedos e pinça rápida ajustando; rotação desligada; segundo dedo cancela só um traço recém-começado (palma tardia não apaga); só caneta = dedo move a vista; **palma + caneta pela plataforma** (traço da palma descartado, guarda depois da caneta); **gestos nativos de trackpad pela janela** (zoom, limite do giro, giro, toque duplo = ajustar); Alt + roda e `R`; **desenhar com a vista girada cai no lugar certo**; timeline: duplo toque amplia com o quadro sob o ponteiro, linhas maiores rolam, tocar na linha certa com a timeline rolada, linhas automáticas, preferência gravada; tira de folhear (arrastar e tocar), tocar do início e playhead centralizado na reprodução; **modo Flipbook** (o que some, Stage acima da barra, ferramentas, quadros, camada pela lista, onion, tocar, desenhar e desfazer, voltar com o mesmo estado); **atalhos** gravados pelo painel (Espaço não toca durante a gravação, modificador sozinho, conflito com ação e com fixo, Esc, novo atalho funciona e o antigo não, persistência, restaurar, N/M/B/zoom/ajustar/Theater); preferências de gestos (chegam ao canvas, persistem, restaurar, reduzir animações); **todo botão visível tem nome falado** (5 tamanhos) |
| demais 26 suítes | 472 | sem regressão |
| **Total** | **562 + 4 pulados** | **29/29 suítes** (contagem com `initTestCase`/`cleanupTestCase`) |

- **ASan + UBSan + LSan:** as 29 suítes, **0 relatos**. (Com os sanitizadores, um teste de atalhos clicava antes de a
  lista terminar de se arrumar; passou a esperar a lista — não era defeito do app.)
- **Autoteste do aplicativo** (`flippad --self-test`): **APROVADO**.
- **Prova de que os testes detectam defeitos** (9 falhas injetadas e revertidas; todas pegas):
  segundo dedo nunca vira gesto; dedo tardio vira gesto e apaga o traço; caneta não descarta o traço da palma; vista
  mexendo já no toque; rotação sem limite; girar em torno do centro e não dos dedos; atalho aceitando tecla de outra
  ação; timeline ignorando a rolagem vertical ao tocar; modo Flipbook sem a barra.
- **Achados durante a fase:** (a) no tema "genérico" do Qt (Linux sem ambiente gráfico, usado nos testes) o padrão de
  refazer é Ctrl+Y, e o atalho Ctrl+Shift+Z parou de funcionar — corrigido aceitando todas as variações do sistema;
  (b) ícones do cabeçalho das linhas vazavam para fora ao rolar (o renderizador por software não recorta formas
  vetoriais) — corrigido; (c) os controles de reprodução passavam da janela de 360 px com o botão novo — corrigido.

## 6. Medições (Release, 2 núcleos)

`bench_stress --frames 1 --gesture-probe` — dados brutos em `docs/medicoes/v3-fase6-gesture-probe.txt`.

| Medida | Valor |
|---|---|
| Reconhecedor de gestos, por evento de toque (2 dedos, pan + pinça + giro) | 0,47 µs |
| Pintar a vista inteira 1280×800 (quadro 1920×1080, 300 traços), ajustada: reta / girada 30° | 0,97 / 1,51 ms (p50) |
| Idem com zoom 200%: reta / girada 30° | 0,81 / 1,24 ms (p50) |

A vista girada custa ~1,5× a reta (amostragem suave), longe de ser gargalo.

## 7. Compilar e testar

Igual às fases anteriores. Além disso:

```bash
./build-rel/tests/bench_stress --frames 1 --gesture-probe
./build/tools/flippad_shot --fullscreen [--flipbook-layers] | --rotate -20 | --input gestures|shortcuts | --rows 44 --out x.png
```

## 8. Limitações conhecidas

- **Nada foi testado em aparelho real** (tela de toque, caneta, trackpad, Android/iOS): os tempos (250 ms para juntar
  dedos, 300 ms de toque, 0,6 s de guarda da caneta) são padrões razoáveis, mas precisam de ajuste com uso real. A
  proximidade da caneta (pairando) não é usada: a palma só é rejeitada depois que a caneta encosta.
- O sinal de rotação dos gestos nativos segue a documentação do Qt (positivo = horário); não foi conferido num macOS.
- Atalhos têm uma combinação cada (mais as variações do sistema para desfazer/refazer).
- O botão Voltar do Android foi ligado mas não testado num aparelho.
- No modo Flipbook não há tamanho de pincel nem cores (é preciso voltar ao editor completo).

![Flipbook no celular](../img/v3-flipbook-celular.png)
