# Guia de uso do FlipPad

## O Teatro (seus projetos)

Ao abrir o FlipPad aparece uma animação curta (toque para pular) e depois o **Teatro**, com todos os seus projetos.

- **Criar Novo:** escolha o formato (Wide Screen 16:9, Ultrawide 21:9, Social 9:16 ou Square 1:1), depois o nome, a
  resolução, os quadros por segundo, o fundo e quantos quadros começar. O projeto abre pronto para desenhar.
- **Abrir:** toque no cartão. **Menu** (toque e segure, botão direito ou "…"): renomear, duplicar, favoritar, mover para
  uma pasta, excluir (pede confirmação e dá para desfazer logo depois).
- **Achar:** busca pelo nome; Recentes, Todos, Favoritos e as suas pastas; ordem por edição, criação ou nome.
- No editor, o botão de **cortinas** (ou `Ctrl+O`) volta ao Teatro (o projeto é salvo antes).

## A tela

- **Esquerda:** ferramentas (lápis, borracha, mistura, conta-gotas, seleção, transformar, texto, mover, mão, filtros,
  limpar) e, ao lado, tamanho, opacidade e cores.
- **Centro:** o quadro (Stage). Fora dele fica o Backstage, onde dá para rascunhar sem aparecer na animação.
- **Direita:** camadas (olho = mostrar, cadeado = travar).
- **Embaixo:** reprodução e a timeline (linhas = camadas, colunas = quadros).
- **Topo:** adicionar, Teatro, salvar, grade, onion skin, exportar, configurações, camadas. No celular, grade e onion ficam nas
  configurações.
- **Mão que desenha** (Configurações > Acessibilidade > Mobilidade): com a esquerda, as ferramentas passam para a direita (a mão não as cobre). No
  computador, arraste a borda do painel de camadas para alargá-lo.

Os projetos ficam em `Documentos/FlipPad` com a extensão `.flipad` e são **salvos sozinhos** (45 s depois da última
mudança, ao sair e ao abrir outro projeto).

## Configurações (versão PaperCraft)

A engrenagem, na tela inicial ou no editor, abre cinco categorias. Tudo vale na hora e fica salvo.

- **Idioma:** dez idiomas. Só os textos do aplicativo mudam; os nomes que você deu ficam como estão.
- **Áudio:** a música da folha Criar Novo e os efeitos, cada um com liga e desliga e volume, e "Silenciar tudo". Os áudios dos
  seus projetos não são afetados.
- **Acessibilidade:** tamanho da interface e dos textos, temas de alto contraste, controles maiores, uso com uma mão, leitores de
  tela, teclado e movimento. Tudo em [ACESSIBILIDADE.md](ACESSIBILIDADE.md).
- **Preferências gerais:** a abertura, a mão que desenha, gestos, atalhos e o que mais havia em Ajustes.
- **Tutorial:** seis módulos com ilustrações, para ver na ordem que quiser; o aplicativo lembra onde você parou. As lições
  práticas usam um projeto de exercício, que some no fim, e nunca o seu.

No editor, os botões **?** explicam a área em que estão. Dá para escondê-los em Acessibilidade > Geral.

## Tutorial 1 — primeira animação (5 minutos)

1. No Teatro, toque em **Criar Novo**, escolha **Wide Screen** e toque em **Criar**.
2. Com o lápis, desenhe uma bola no canto de cima.
3. Na timeline, toque em **+** (quadro novo). Ligue o **onion skin** para ver o quadro anterior em transparência.
4. Desenhe a bola um pouco mais para baixo. Repita até ela chegar ao chão.
5. Toque em **▶**. Ajuste a velocidade com **−/+ fps**.

Abra `examples/02-bola-quicando.flipad` para ver o mesmo exercício pronto.

## Tutorial 2 — camadas

1. No painel de camadas, toque em **+** para criar uma camada.
2. Desenhe o cenário numa camada de baixo e o personagem numa de cima; o personagem pode mudar a cada quadro e o
   cenário continua igual.
3. Trave (cadeado) o cenário para não riscar por engano.

Exemplo: `examples/01-personagem-e-camadas.flipad`.

## Tutorial 3 — segurar um desenho por vários quadros

Selecione o quadro e use **−/+** ao lado de "×1" na timeline: ×2 mostra o mesmo desenho por 2 quadros, como no
desenho animado clássico ("animar em 2").

## Pincéis Papercraft (versão PaperCraft)

Na biblioteca de pincéis, a aba **Papercraft** desenha com papel, papelão, cartolina e papel amassado.

1. Escolha **Papelão** e desenhe: o traço vira uma peça com textura, lateral e sombra.
2. Com o **Recorte**, desenhe só o contorno. Ao soltar, a forma fechada vira uma peça cheia.
3. Troque a cor como em qualquer pincel. Na biblioteca, embaixo, ficam os ajustes de cada material.
4. Para animar, redesenhe as peças **na mesma ordem** em cada quadro: a textura de cada uma se mantém.

Todos os pincéis e ajustes: `docs/PINCEIS-PAPERCRAFT.md`.

## Tutorial 4 — exportar

Toque no ícone de **exportar** (seta para cima). Escolha GIF, vídeo ou imagens, veja a prévia e confirme.
No Android e no iOS, por enquanto, só GIF e imagens.

## Gestos e atalhos

| Ação | Toque | Teclado/mouse |
|---|---|---|
| Mover / zoom / girar a vista | dois dedos: arrastar / pinça / girar | botão do meio / roda / Alt + roda; `Ctrl+=` `Ctrl+-` |
| Ajustar à tela | pinça rápida | — |
| Desfazer / refazer | toque com 2 / 3 dedos | `Ctrl+Z` / `Ctrl+Y` ou `Ctrl+Shift+Z` |
| Tocar / tocar do início | botões | `Espaço` / `Shift+Espaço` |
| Pincel / borracha / seleção / transformar | botões | `B` / `E` / `M` / `Ctrl+T` |
| Endireitar a vista | tocar no ângulo | `R` |

Os atalhos podem ser mudados em Configurações > Preferências gerais > Editor > Atalhos.

## Exemplos incluídos

| Arquivo | Mostra |
|---|---|
| `01-personagem-e-camadas.flipad` | 4 camadas (fundo, cenário, personagem, efeitos) em 4 quadros |
| `02-bola-quicando.flipad` | bola quicando em 8 quadros com exposições diferentes |
| `03-pinceis.flipad` | uma linha de cada pincel, mistura e preenchimento |
| `04-texto.flipad` | textos na animação |
