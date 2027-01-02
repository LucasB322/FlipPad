# Pincéis Papercraft

Dezesseis pincéis que desenham peças de papel, papelão, cartolina e papel amassado no Stage. O desenho continua sendo um
traço 2D comum: entra na camada e no quadro atuais, tem desfazer, borracha, seleção, onion skin, linha viva e exportação.

Ficam em **Biblioteca de pincéis → Papercraft**, em quatro prateleiras. A coleção aparece na versão PaperCraft; a versão
anterior abre e mostra os desenhos feitos com ela, sem oferecer os pincéis.

| Prateleira | Pincel | Nome no pedido | O que imita |
|---|---|---|---|
| Papel | Papel | Paper | folha de desenho, com fibras e grão leves |
| | Papel rústico | Rough Paper | papel artesanal, irregular, com ciscos |
| | Papel fino | Fine Paper | textura fina, um pouco transparente |
| | Papel rasgado | Torn Paper | bordas rasgadas, com o miolo claro à mostra |
| Papelão | Papelão | Cardboard | papelão pardo, com a onda na lateral |
| | Papelão ondulado | Corrugated Cardboard | o miolo à mostra, em ondas |
| | Papelão bruto | Rough Cardboard | grosso e gasto, com a capa arrancada em pontos |
| | Borda de papelão | Cardboard Edge | a lateral cortada: capa, onda e capa ao longo do traço |
| Cartolina | Cartolina | Cardstock | lisa e firme, com recorte limpo |
| | Cartolina colorida | Colored Cardstock | cor viva e o miolo mais claro na quina |
| | Cartolina em camadas | Layered Cardstock | de 1 a 5 cartolinas empilhadas |
| | Recorte | Cutout | desenhe o contorno: a forma fechada vira peça |
| Papel amassado | Papel amassado | Crumpled Paper | faces planas e quinas |
| | Papel enrugado | Wrinkled Paper | vincos finos e rugas |
| | Papel dobrado | Folded Paper | dobras em partes iguais |
| | Papel vincado | Creased Paper | linhas de pressão |

## Como se comportam

- **Cor.** A cor natural do material entra só se você ainda estiver com a tinta de fábrica; uma cor escolhida por você nunca
  é trocada. Ao voltar para um pincel de tinta, a tinta volta.
- **Quadros.** Cada peça sai de um pedaço da folha decidido pela camada e pela ordem dela entre as peças de papel do quadro.
  Redesenhar o personagem quadro a quadro, **na mesma ordem**, mantém a textura de cada parte; riscos de tinta e de borracha
  no meio não atrapalham. Quadro copiado é idêntico.
- **Mover, girar e ampliar** levam a textura junto, e a luz continua vindo do alto à esquerda. Ao espelhar, a orientação da
  textura vira, mas as manchas da folha mudam. Peças deformadas viram imagem, como nos outros pincéis.
- **Recorte.** Qualquer material pode recortar: ligue "Recortar a forma fechada" nos ajustes do pincel.
- **Borracha.** Ligada a um pincel de papel, apaga com a borda dele (com o Papel rasgado, rasga).

## Receitas

| Para parecer | Faça |
|---|---|
| Lápis sobre papel | a peça com **Papel** e, numa camada acima, **Grafite HB** ou **Lápis macio** |
| Cartolina recortada | **Recorte**, desenhando só o contorno |
| Papelão pintado | **Papelão** com a cor escolhida, ou **Guache** por cima dele |
| Papel rasgado | **Papel rasgado**; para uma forma inteira, ligue "Recortar a forma fechada" |
| Folha amassada | **Papel amassado** com "Recortar a forma fechada" |
| Papéis sobrepostos | **Cartolina em camadas**, ou peças em várias camadas do projeto: cada uma faz sombra na de baixo |

## Ajustes

Tamanho e opacidade ficam no painel do pincel. Os demais, na biblioteca, e **cada material mostra só os que usa**:

| Pedido | Ajuste | Onde aparece |
|---|---|---|
| Textura, Granulação, Densidade das fibras | mesmos nomes | todos |
| Relevo visual | Relevo e espessura; Sombra | todos |
| Rugosidade das bordas | Rugosidade da borda | todos |
| Intensidade dos vincos | Intensidade dos vincos | papéis amassados |
| Orientação da textura | Orientação da textura | papelões (menos a Borda) e papéis amassados |
| Espaçamento, Rotação, Pressão | mesmos nomes | todos |
| Variação aleatória | Variação de tom, de tamanho, de rotação; Dispersão | todos |
| Camadas | Camadas (1 a 5) | Cartolina em camadas |

Dureza, fluxo, ponta de imagem e textura de tinta não aparecem: não existem numa peça de papel. Os ajustes ficam no pincel;
duplicar, renomear, exportar (`.flipbrush`), favoritar e restaurar funcionam como nos outros.

## Por dentro

```
src/domain/MaterialSettings.h   os números de cada traço (vão para o projeto)
src/materials/                  o registro de materiais, as superfícies e o pintor
src/drawing/MaterialStroke      o traço de material no motor: ao vivo e ao refazer
src/brushes/BrushCollections    coleções de pincéis que um módulo acrescenta à biblioteca
```

O caminho de carimbos é o dos outros pincéis. Cada carimbo grava a **distância até a borda** em vez de tinta; dela saem a
superfície, a borda, a lateral e a sombra. Por isso o desenho ao vivo e o refeito (reabrir, exportar, desfazer) têm os
mesmos pixels: `tst_materials` confere os 16 materiais em três tamanhos e mais 80 pincéis e caminhos sorteados.

**Projeto.** Um projeto com peças de papel é gravado no formato v7; sem elas, continua no v6
(`COMPATIBILIDADE-DE-PROJETOS.md`). Um material desconhecido, de uma versão mais nova, aparece em cor lisa e continua guardado.

## Acrescentar um material (tecido, madeira, couro, argila...)

O motor, os projetos, a interface e a exportação não mudam. Uma ficha e uma linha:

```cpp
materials::Material madeira;
madeira.id = "minha.mat.madeira@1";          // o "@1" é a versão do desenho
madeira.name = "Madeira";
madeira.family = "Madeira";                  // a prateleira
madeira.description = "Tábua com veios compridos.";
madeira.natural = QColor(0xA8, 0x74, 0x45);
madeira.controls = materials::ControlTexture | materials::ControlAngle | materials::ControlRelief;
madeira.thickness = 6;                       // px, até 10
madeira.build = [](materials::TileBuilder& b) {   // a superfície, num ladrilho que se repete sem emenda
    b.noise(b.tone, 160, 6, 0.8);            // veios
    b.noise(b.height, 120, 5, 0.6);          // relevo deles
    b.speckle(b.grain, 0.2);
};
materials::add(madeira);
brushcollections::add(brushcollections::fromMaterials("marcenaria", "Marcenaria", {madeira.id}));
```

Isso vai antes de a biblioteca de pincéis ser criada (na PaperCraft, em `PaperCraft/src/PaperCraftTypes.cpp`). O teste
`aNewMaterialNeedsOnlyItsCard` faz exatamente isto e desenha, salva e reabre.

**Nunca mude o desenho de um material já publicado:** os projetos guardam o nome dele, não a imagem. Crie o `@2` e deixe o
`@1` registrado. `theSurfacesOfSavedProjectsNeverChange` falha se uma superfície mudar.

## Medições

`papercraft_pinceis --medir`, em 30/12/2026, numa máquina virtual com 2 núcleos (Xeon), projeto de 1920×1080, sem placa de
vídeo. **Não são números de celular.**

| O quê | Resultado |
|---|---|
| Desenhar, por quadro mostrado (~34 px de traço) | 0,4 a 1,7 ms na mediana; 2,6 ms no pior |
| Refazer um traço de 1500 px | 13 a 38 ms (a Borda de papelão é a mais cara) |
| Miniatura depois de um traço, num quadro com 12 peças | 0,8 ms (era 114 ms: agora sai do desenho pronto) |
| Refazer um quadro com 12 peças de 380 px | cerca de 60 ms; com tinta de carimbo, 23 ms |

Quadros com muitas peças custam mais do que com tinta. Ao abrir um projeto, as miniaturas desses quadros são preparadas em
segundo plano e aparecem aos poucos, para a interface não parar.

## Limites conhecidos

- O balde preenche com cor lisa. Para uma área de papel, use o Recorte ou ligue "Recortar a forma fechada".
- A seleção automática por cor pega só pedaços de uma peça, porque a superfície tem muitos tons. O laço e o retângulo
  selecionam a peça inteira.
- A sombra de uma peça cai sobre o que está na mesma camada e, na composição, sobre as de baixo; ela não sabe a altura da
  outra peça.
- As contas da superfície podem variar 1 ou 2 níveis de cor entre processadores diferentes. Não aparece no desenho.
- O desempenho em celulares ainda não foi medido.
