# Marca do FlipPad

Tudo o que forma a identidade visual mora aqui. Os SVGs desta pasta são a **fonte única**: o aplicativo lê esses
arquivos (embutidos no executável como `:/branding/...`) para desenhar a logo na interface, no Teatro e nas aberturas,
e a ferramenta `flippad_marca` gera deles os ícones de cada plataforma. Mudou um SVG, mudou em todo lugar.

## Arquivos

| Arquivo | Uso |
|---|---|
| `logo-simbolo.svg` | o símbolo: bloco de animação com espiral, canto virando (o *flip*) e a estrela que ganhou vida. Grupos (`class`) usados pelas aberturas: `paginas`, `folha`, `linhas`, `espiral`, `movimento`, `estrela`, `rosto` |
| `logo-nome.svg` / `logo-nome-fundo-escuro.svg` | o nome "FlipPad" em letras feitas à mão (tinta / papel claro) |
| `logo-horizontal.svg` | símbolo + nome lado a lado: barra do editor e do Teatro |
| `logo-horizontal-fundo-escuro.svg` | a mesma, com o nome em papel claro: o tema de alto contraste escuro |
| `logo-vertical.svg` / `logo-vertical-fundo-escuro.svg` | símbolo em cima, nome embaixo: telas de abertura e apresentações |
| `icone-app.svg` | ícone com cantos arredondados (Windows, Linux) |
| `icone-app-cheio.svg` | ícone até a borda, para Android e iOS (que aplicam a própria máscara) |
| `icone-app-pequeno.svg` | versão simplificada para 16–32 px |
| `ferramentas/*.svg` | ilustrações das ferramentas: lápis (Pintar), mistura de tinta (Misturar), borracha (Apagar), paleta (Cores), conta-gotas |
| `fonte/desenhar.py` | o "lápis" que gerou os SVGs (formas simples + tremor determinístico de mão) |
| `gerado/` | ícones prontos de Windows (`windows/flippad.ico`) e Linux (`linux/hicolor/...`) |

Fora desta pasta, gerados a partir dela: `android/res/mipmap-*` (ícone tradicional e adaptativo) e
`ios/Assets.xcassets/AppIcon.appiconset` (1024 px, sem transparência).

Paleta: tinta `#2A2F45`, laranja `#FF9F1C`, papel `#FFF9EC`, estrela `#FFD23F`, azul `#3C8DFF`.

## Como mudar a marca

1. Edite `fonte/desenhar.py` e rode `python3 branding/fonte/desenhar.py` — ou edite os SVGs num editor vetorial.
   O leitor do FlipPad entende caminhos, retângulos, círculos, elipses, linhas e polígonos, com `fill`, `stroke`,
   `stroke-width`, `stroke-linecap/linejoin`, opacidades, `transform` e estilos em `style="..."`. **Converta textos e
   objetos em caminhos** (no Inkscape: *Caminho > Objeto para caminho*); gradientes e filtros são ignorados com aviso.
2. Compile e regenere os ícones das plataformas:

   ```
   cmake --build build --target flippad_marca
   build/tools/flippad_marca --icones .          # regrava branding/gerado, android/res e ios/Assets.xcassets
   build/tools/flippad_marca --prova prova.png   # folha de prova: ícones em todos os tamanhos, logos, ferramentas
   build/tools/flippad_marca --aberturas a.png   # as 5 aberturas em vários instantes
   ```
3. Rode os testes (`tst_brand` confere que todos os SVGs carregam sem avisos e que os grupos das aberturas existem).
