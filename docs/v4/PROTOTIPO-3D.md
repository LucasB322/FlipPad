# Protótipo 3D do editor (dez/2026) — para aprovar antes de aplicar

O pedido: "uma interface com aparência de objetos reais de papercraft 3D", não "uma interface 2D com aparência de papel".
Antes de refazer o aplicativo inteiro, uma tela só — o editor, com Stage, estojo de ferramentas e o caderno da timeline
(mais o topo, o pincel e as camadas, para a composição ficar igual às referências) — construída com um sistema de
materiais novo. Depois de aprovado, o mesmo sistema vai para o resto.

![antes e depois](../img/prototipo-3d.jpg)

## Como ver

- **No aplicativo** (computador ou celular): Ajustes > "Ver o protótipo 3D do editor". A demonstração toca ao abrir; o
  botão ▶ do topo toca de novo; "Caneta" abre a gaveta; o X das Camadas dobra a janela; as ferramentas sobem do estojo
  quando tocadas; o X do topo volta ao editor. O conteúdo é de exemplo: nada mexe no projeto aberto.
- **Ferramenta de desenvolvimento**: `flippad_prototipo` (abre a janela), `--out quadro.png --at 4.5` (um quadro da
  demonstração) e `--video pasta --fps 30` (todos os quadros, para o ffmpeg).

## O sistema (C++: `src/app/CraftItems.*`; QML: `CraftBox`, `CraftButton`, `CraftLift`)

Uma só câmera e uma só luz para todas as peças, para o volume ser coerente:

- **Câmera oblíqua**: olhando a mesa de cima, um pouco da frente e da direita. De cada peça se vê a face e as paredes
  da FRENTE e da DIREITA: 1 px de espessura aparece como (0,3; 0,85) px. Apertar uma peça encolhe as paredes e a face
  anda para baixo e para a direita (afunda de verdade).
- **Luz do alto à esquerda**: a face clareia em cima; a parede da frente é mais escura que a face e a da direita, mais
  ainda; a sombra é jogada para baixo e à direita, tão longe e macia quanto a peça está alta (`elevation`).
- **Materiais**, cada um com corte próprio: *papelão ondulado* (parede com os dois forros e a onda, bordas amassadas,
  recorte irregular), *cartolina* (lisa, colorida), *folhas empilhadas* (as bordas das folhas, uma a uma), *madeira
  clara* (veios; moldura em meia-esquadria) e *arame* (a espiral, redonda, com brilho e sombra na folha).
- **Bandejas** (`recess`): o fundo rebaixado, as paredes de dentro que olham para a câmera (a de cima e a da esquerda) e
  a sombra da borda no fundo. Fundo transparente = moldura (o Stage: a folha de desenho aparece pelo vão).
- **Ícones recortados** (`CraftIcon`): o ícone de linha vira uma tira de papel com espessura, colada no botão.

| Peça | Como é feita |
|---|---|
| Topo | régua de papelão grosso; logo oficial; o nome do projeto numa etiqueta de folhas; botões de cartolina |
| Estojo de ferramentas | bandeja de papelão; as ferramentas deitadas no fundo; a escolhida SOBE |
| Pincel | base de papelão com um cartão creme colado; réguas = trilhos de madeira com botão de madeira; cores = discos de cartolina numa pasta de papelão; a biblioteca é uma gaveta de papelão que desliza |
| Stage | base de papelão grosso, a folha de desenho apoiada nela e a moldura de madeira por cima (o vão faz sombra só na beirada do desenho); régua de zoom suspensa; etiquetas coladas com fita |
| Camadas | bandeja de papelão com cartões de cartolina (miniatura numa folhinha colada; cadeado cor de couro) |
| Timeline | capa de papelão por baixo, folhas empilhadas, espiral de arame passando pelos furos, divisórias de cartolina; células = folhinhas; o quadro atual = peça de cartolina azul levantada com a bandeirinha; a reprodução em suportes de papelão |

## A demonstração (15,6 s, a mesma no vídeo e ao vivo)

| Tempo | O que mostra |
|---|---|
| 0 – 1,5 s | as peças pousam na mesa (cada grupo desce, a sombra se aproxima e fica nítida); os botões brotam |
| 1,9 – 2,6 s | botões afundando (novo, salvar) |
| 2,8 – 3,4 s | outra ferramenta sobe do estojo |
| 3,7 – 6,0 s | a gaveta de pincéis desliza para fora e volta |
| 6,2 – 8,2 s | a janela das camadas dobra pela borda, em perspectiva, e desdobra com mola |
| 8,4 – 9,9 s | um cartão de camada levanta, troca de lugar e pousa |
| 10,1 – 11,2 s | a folha de cima do caderno levanta e vira pela espiral, em perspectiva |
| 11,5 – 12,1 s | a peça do quadro atual sobe, anda para o próximo quadro e pousa |
| 12,6 – 15,0 s | o caderno deita para longe e desce (o Stage cresce) e depois volta |

## Medidas (nesta máquina, sem GPU)

- Quadro da demonstração no computador (1344×756): 24 ms em média, pintura + captura no renderizador de software; o
  primeiro quadro, com todas as peças pintadas, 1,1 s. No celular (390×693): 6 ms em média.
- Não medido: um celular de verdade (GPU) e o Windows/macOS.

## O que ainda falta (se for aprovado)

- Aplicar o sistema às telas de verdade (editor, Teatro, janelas, bibliotecas) mantendo todas as funções e os testes.
- As peças grandes que mudam de tamanho numa animação (o Stage crescendo quando o caderno fecha) são repintadas na CPU
  a cada quadro; na versão final elas vão crescer por transformação (GPU) e repintar só no fim.
- A moldura do Stage de verdade é pintada pelo canvas (acompanha zoom e posição); ela precisa do mesmo material.
