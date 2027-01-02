# Relatório da fase 3 — estabilidade e otimização do motor

Estado: **concluída**, com os limites declarados no fim (sem GPU, sem celular, sem execução dos testes no Windows/Android). Nenhuma
funcionalidade nova foi acrescentada (sem áudio, exportação avançada ou profundidade 3D).

## Ambiente de medição

`100 quadros x 4 camadas, 40 traços/quadro no personagem | canvas 960x540 | CPU: Intel(R) Xeon(R) Processor @ 2.10GHz | núcleos: 1 | Qt 6.4.2 | Release | offscreen/software`

Container Linux com **1 núcleo** virtualizado, 3,9 GiB de RAM, renderização por **software** (sem GPU). Os números servem para
comparar antes × depois no mesmo equipamento; **não valem para celulares nem para GPU**. Arquivos brutos em `docs/medicoes/`
(`antes-*`, `depois-*`, `depois2-*`, `ui-*`). Como repetir: `docs/medicoes/COMO-REPETIR.md`.

## Auditoria: o que foi achado

| # | Achado | Gravidade | Situação |
|---|---|---|---|
| 1 | Cada raster em cache ocupava o **canvas inteiro** (2 MiB a 960×540) mesmo para um traço pequeno; 100 quadros = 251 MiB | alta (memória) | **corrigido** (rasters esparsos) |
| 2 | Com 500+ quadros ou 20 camadas o cache estourava e a reprodução **refazia tudo a cada passada** (8,7–20,9 ms/quadro) | alta (desempenho) | **corrigido** |
| 3 | Cada versão do histórico copiava a lista de traços inteira e guardava um raster de 2 MiB: 3000 traços = +372 MiB | alta (memória) | **corrigido** |
| 4 | **Bug:** o gravador aceitava largura de traço que o leitor recusava → projeto salvo que **não reabre** | alta (perda de dados) | **corrigido** + 2 testes |
| 5 | Salvar/abrir projeto grande **bloqueava a interface** (517 ms / 290 ms com 1000 quadros) e o salvar pedia +94 MiB de pico | média | **corrigido** (segundo plano + gravação por fluxo) |
| 6 | Arquivo principal danificado (queda de energia, disco cheio) = projeto perdido | média | **corrigido** (cópia de segurança `.bak` + abertura automática) |
| 7 | Cena complexa (400 traços/quadro): 79 ms para exibir um quadro novo na thread da interface | média | **mitigado** (pré-carga em thread; ver limites) |
| 8 | Vazamento nos **testes** do canvas: o item criado com `new` e `setParentItem` não tinha dono (achado pelo LeakSanitizer) | baixa (só teste) | **corrigido** |
| 9 | A pré-carga com prioridade normal **piorava** a reprodução com 1 núcleo (9,4 contra 14,9 fps efetivos na interface completa) | média | **corrigido** (prioridade baixa + padrão só com ≥ 2 núcleos) |

O código de produção passou limpo no AddressSanitizer, UndefinedBehaviorSanitizer, LeakSanitizer e ThreadSanitizer (detalhes abaixo).

## O que mudou

- **Rasters esparsos:** cada célula guarda só a área que os traços tocam (`CelContent::bounds`, `CelRaster`).
- **Conteúdo em cadeia:** cada versão é um nó pequeno (ponteiro ao anterior + último traço); a lista completa só é montada sob
  demanda (thread-safe) e a cadeia é compactada a cada 64 versões, o que libera o passado.
- **Derivação incremental:** o raster e a miniatura de uma versão nova saem da anterior em cache (copia + desenha só o último
  traço). Resultado pixel a pixel idêntico ao de refazer do zero (testado).
- **Políticas de cache:** versões superadas ocupam no máximo `max(8 MiB, orçamento/16)`; orçamento ajustável
  (`FLIPPAD_CACHE_MB`, padrão 256 MiB); miniaturas de quadro limitadas a 4096 entradas; buffer de desenho ao vivo reaproveitado.
- **Pré-carga em thread própria** (`std::thread` + fila protegida por mutex): os próximos 6 quadros (e 1 anterior, para o onion
  skin) são renderizados em segundo plano com **prioridade baixa** (nice 10 no Linux/Android, abaixo do normal no Windows, QoS
  *utility* no macOS/iOS); quem precisa de um raster que já está sendo montado espera em vez de duplicar o trabalho; um salto
  na timeline cancela a fila; não pré-carrega com o cache quase cheio. **Padrão: liga com 2 ou mais núcleos**
  (`FLIPPAD_PREFETCH=0/1` força).
- **Salvar/abrir em segundo plano:** salvar tira uma "foto" do projeto (só ponteiros) e grava em outra thread; abrir lê e valida em
  outra thread e **só troca a sessão quando tudo deu certo** (se falhar, o projeto atual continua exatamente como estava). Enquanto
  isso a edição fica bloqueada, a interface mostra "Salvando…/Abrindo…" e o laço de eventos continua vivo. Fechar o aplicativo
  durante uma gravação espera ela terminar.
- **Gravação por fluxo** (sem montar a árvore JSON) e **atômica**; antes de substituir um arquivo íntegro, guarda a cópia
  `<arquivo>.bak` (nunca copia por cima uma versão visivelmente truncada). Ao abrir, se o arquivo principal existe mas está
  inválido e a cópia é válida, abre a cópia e **avisa o usuário**. Um arquivo que sumiu não é "recuperado" em silêncio.
- **Limites compartilhados** de largura de traço entre gravador e leitor; `save` confere os limites do leitor *antes* de gravar
  (nunca salva o que não reabre) e recusa com mensagem clara, deixando o arquivo anterior intacto.
- Tempo de reprodução: o relógio já era **monotônico e independente dos ticks do timer** (quadros atrasados são pulados e contados);
  verificado com relógio falso em `tst_playback` e na interface completa (abaixo).

## Resultados antes × depois (mesmo equipamento e programa de medição, Release)

| Cenário | Métrica | Antes | Depois |
|---|---|---|---|
| 100 quadros × 4 camadas | memória do cache de rasters | 251,1 MiB | **27,8 MiB** |
| | RSS ao percorrer | +260,9 MiB | **+37,4 MiB** |
| | salto aleatório (onion ligado) | 1,23 ms | 0,60 ms |
| 500 quadros | 2ª passada de reprodução | 8,75 ms (cache estoura) | **0,42 ms** |
| | salto aleatório (média / p95) | 19,7 / 28,4 ms | **0,57 / 0,68 ms** |
| 1000 quadros | salto aleatório (média / p95) | 22,8 / 29,9 ms | **0,56 / 0,66 ms** |
| | RSS | +307,7 MiB | +312,0 MiB (o cache enche até o teto de 256 MiB e guarda os 1252 rasters; reduza com `FLIPPAD_CACHE_MB`) |
| 3000 traços numa célula, histórico de 500 | RSS | +372,0 MiB | **+41,4 MiB** |
| Cena complexa, 400 traços/quadro | 1ª exibição de um quadro | 78,7 ms | 83,2 ms (igual: é refazer 400 traços) |
| | RSS | +299,2 MiB | **+85,1 MiB** |
| 20 camadas × 100 quadros | 2ª passada de reprodução | 20,90 ms | **0,65 ms** |
| | salto aleatório | 31,8 ms | **0,75 ms** |
| **Salvar** 1000 quadros (arquivo de 27,8 MiB) | tempo que a **thread da interface** fica bloqueada | 517 ms | **≈ 0 ms** (a "foto" custa < 5 µs) |
| | gravação em si (agora em outra thread) | 517 ms, pico +94 MiB | **94 ms**, pico de RSS +0 MiB (método anterior medido no mesmo programa: 387 ms, +92 MiB) |
| **Abrir** 1000 quadros | tempo que a **thread da interface** fica bloqueada | 290 ms | **0,9 ms** (montar o documento) |
| | ler + validar (agora em outra thread) | 290 ms | 272 ms, pico +28 MiB |
| 100 e 500 quadros | salvar em outra thread / abrir (ler+validar) | — | 7 ms / 27 ms e 46 ms / 134 ms |
| Reprodução fria simulada a 24 fps, 150 traços/quadro | custo do tick na thread da interface | 25,2 ms | **3,5 ms** (pré-carga) |
| Reprodução fria simulada a 12 fps, 400 traços/quadro | custo do tick; quadros fora do prazo | 62,0 ms; 4 de 120 | **4,5 ms; 0 de 120** (pré-carga) |

## Interface completa (QML + cena gráfica; `bench_ui`, offscreen + Qt Quick por software)

`== FlipPad interface completa | 100 quadros, 20 traços/célula | janela 1180x720 | canvas 960x540 | CPU: Intel(R) Xeon(R) Processor @ 2.10GHz | núcleos: 1 | Qt 6.4.2 | plataforma offscreen | backend Qt Quick: software | pré-carga ligada ==`

| Medida (100 quadros, 20 traços/célula) | Resultado |
|---|---|
| Latência **evento de caneta → imagem desenhada** | média **5,3 ms** (p95 5,4; máx 5,7), 237 amostras, nenhuma sem quadro |
| Latência evento → motor (despacho + `addSample`, sem desenhar) | média 0,11 ms (p95 0,16) |
| Soltar a caneta (fechar o traço: conteúdo novo, histórico, raster) | 1,3 ms |
| Reprodução a **12 fps** | 11,9 fps efetivos; intervalo entre quadros 83,3 ms (p95 86,7); 0 ticks pulados |
| Reprodução a **24 fps** | 23,9 fps efetivos; intervalo 41,7 ms (p95 42,6); 0 ticks pulados |
| Memória | +60 MiB com a interface carregada; +340 MiB ao final (cache de rasters cheio com 300 células densas) |

Com cena **muito pesada** (90 traços por célula × 3 camadas, 100 quadros) este equipamento **não sustenta 24 fps** em software: ~19
fps efetivos, com ticks pulados pelo relógio (os quadros atrasados são descartados em vez de acumular atraso). Aqui a pré-carga
com prioridade baixa fica em paridade (19,3 contra 18,7 fps), e por isso ela só liga por padrão com 2 ou mais núcleos.
A latência medida inclui o laço de renderização por software; em GPU o resultado será outro e precisa ser medido no aparelho.

## Testes e auditorias

- **272 casos em 15 suítes**, todas passando em Qt 6.4.2 (Linux). Novos nesta fase: `tst_content` (8), `tst_prefetch` (10),
  `tst_stress` (10), +5 em `tst_cache`, +11 em `tst_persistence`, +7 em `tst_editor`.
- `tst_stress` (sementes fixas, tudo conferido após **cada** operação): 700+ operações aleatórias (quadros, camadas, desenho,
  visibilidade, opacidade, desfazer/refazer, seleção) com `QAbstractItemModelTester` na timeline de 100 quadros, **desfazer tudo →
  estrutura inicial exata; refazer tudo → estado final com os mesmos conteúdos**; troca rápida entre 300 quadros comparando o que
  é exibido com uma renderização do zero (pixel a pixel) enquanto a pré-carga roda; 120 ciclos de play/pause; 1500 traços rápidos
  com desfazer/refazer; ciclos de criar/remover/mover camadas; projeto de 150 quadros salvo e reaberto pelos dois caminhos;
  orçamento de cache minúsculo sob acesso aleatório (nunca excede e nunca erra pixels); e **liberação de memória** (fechar o
  projeto libera documento e conteúdos; o limite do histórico solta versões antigas; apagar quadro + limpar histórico libera).
- `tst_persistence`: escrita por fluxo = árvore JSON (valor a valor); foto independente de edições posteriores; cópia de segurança
  e recuperação (principal cortado, os dois inválidos, principal ausente, principal truncado nunca sobrescreve cópia boa); entradas
  ilegíveis (vazio, pasta, bytes inválidos); **600 arquivos adulterados aleatoriamente** (589 rejeitados com mensagem, 11 inofensivos).
- `tst_editor`: gravar não trava o laço de eventos (22 batidas de 2 ms durante a gravação), bloqueia a edição até terminar,
  abrir mantém a sessão antiga até o novo estar pronto, arquivo quebrado deixa o projeto intacto, fechar durante a gravação espera.
- **AddressSanitizer + UndefinedBehaviorSanitizer + LeakSanitizer:** as 15 suítes limpas (achado: 2 vazamentos só dos testes).
- **ThreadSanitizer** (`-fsanitize=thread`, `TSAN_OPTIONS=ignore_noninstrumented_modules=1`): `tst_content`, `tst_cache`,
  `tst_prefetch` (inclui 2,5 s de edição concorrente com a pré-carga), `tst_drawing`, `tst_rendering`, `tst_editor` (E/S em segundo
  plano) e `tst_stress`: **0 avisos**. Ressalvas honestas: o Qt do sistema não é instrumentado, então o TSan não enxerga a
  sincronização interna do Qt; a pré-carga usa `std::thread` + mutex (visível por inteiro) e a E/S usa `QThreadPool`/`QPromise`
  com anotações de entrega (`domain/TsanAnnotations.h`; um job por vez). As outras suítes (GUI, uma thread só) não foram
  rodadas sob TSan.
- **Qt 6.2.4 (Ubuntu 22.04, o Qt do pacote Linux):** as 15 suítes passam (13 em `offscreen`; `tst_canvas` 11/11 e `tst_ui` 19/19 sob X11 real,
  porque o modo `offscreen` do Qt 6.2 não captura janelas). O AppImage foi regerado com o código final e passou o autoteste (16/16) em
  Ubuntu 22.04 e 24.04 limpos.

## Decisões documentadas (avaliadas, não adotadas)

- **Cache de composição de camadas:** compor 20 camadas com os rasters em cache custa 0,65 ms por quadro; um cache de quadros
  compostos economizaria menos que isso ao custo de 2 MiB por quadro. Não adotado. As miniaturas (de célula e de quadro
  composto) têm cache próprio.
- **Migração para o renderizador do Scene Graph:** não feita. O caminho atual (`QQuickPaintedItem` com região suja) não apareceu
  como gargalo (latência de 5,3 ms; reprodução sustentando 24 fps com cena moderada); o custo de upload de textura só é
  mensurável com GPU. Critério para reavaliar: ≥ 2× de ganho medido em dispositivo real.
- **Mapa id→índice de quadros:** desnecessário; operações de quadro custam ~0,4 ms com 1000 quadros.

## Limites e o que não foi feito

1. **Sem GPU e sem celular:** todos os números são de renderização por software em 1 núcleo. Latência e FPS em aparelho real
   precisam ser medidos lá (`bench_ui`, instruções em `docs/medicoes/COMO-REPETIR.md`).
2. **Abrir** ainda lê o arquivo inteiro e monta a árvore JSON do Qt (pico ≈ 1× o tamanho do arquivo no teste de 27,8 MiB); um leitor
   em fluxo só se justifica para projetos de centenas de MiB.
3. Os testes automatizados **não foram executados no Windows nem no Android** (o pacote do Windows foi testado à mão pelo usuário).
4. O modo `offscreen` do Qt 6.2 não captura janelas (`tst_canvas` e `tst_ui` passam no Qt 6.2 sob X11 real).
5. A cena muito pesada (centenas de traços por quadro) continua sendo limitada pela CPU na primeira exibição de cada quadro; a
   pré-carga ajuda onde há núcleos sobrando.
