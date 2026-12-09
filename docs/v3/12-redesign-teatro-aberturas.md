# FlipPad 3D V.3 · Redesign (ateliê), Teatro e aberturas

Três pedidos implementados no código real (sujeitos a alterações): redesign da UX e da identidade visual, o Teatro
(central de projetos) e cinco animações de abertura. Tudo funciona de verdade, nada é tela de demonstração. O motor de
desenho, a timeline, o salvamento e a exportação continuam os mesmos.

**Verificado:** compilação e testes no **Linux** (Debug **37/37**, AddressSanitizer **37/37**, `flippad --self-test`
**APROVADO**).
**Não verificado:** Windows, Android e iOS (precisam dos workflows do GitHub) e aparelhos reais (caneta, toque,
desempenho em celular).

## 1. Análise antes de mudar

- A interface já era QML, mas só de apresentação (a lógica fica em controladores C++, com um limite de 7 funções no
  QML). Ícones vetoriais (`FlipIcon`, Qt Quick Shapes), botões (`FlipButton`), painéis sobre `Theme`, e o Stage/Backstage
  pintado em C++ (`DrawingCanvasItem`).
- **Reaproveitado:** controladores, `FlipButton`/`FlipIcon` (agora desenhados à mão), todos os painéis e
  `objectName`s (os testes de interface antigos continuaram valendo), persistência (`ProjectSerializer`, `.flipad`, cópia
  `.bak`), renderização fora da tela (`OfflineRenderer`, agora também para as miniaturas do Teatro), proteção ao
  trocar de projeto (fase 9).
- **Novos módulos**, com regras no teste de arquitetura: `brand` (marca, texturas, aberturas; só depende do domínio) e
  `library` (o Teatro; depende de domínio, persistência, desenho e exportação). O `EditorController` não cresceu.

## 2. Identidade e logo (`branding/`)

![marca](../img/v3-marca.png)

- **Conceito:** um bloco de animação com espiral, folhas empilhadas e o canto virando (o *flip*). Na folha, uma estrela
  que ganhou vida (rosto, bochechas) e traços de movimento. O nome "FlipPad" é escrito em letras feitas à mão, e o "3D"
  fica num selo azul. Todos os traços têm um tremor de mão (determinístico).
- **Versões:** ícone do aplicativo (cantos arredondados para Windows e Linux; "cheio" para Android e iOS, que aplicam a
  própria máscara; simplificado para 16–32 px), tela inicial (logo vertical, também para fundos escuros) e interface
  (logo horizontal na barra; só o símbolo em telas estreitas).
- **Fonte única centralizada:** os SVGs de `branding/` são lidos pelo próprio aplicativo (`SvgArt`, um leitor próprio,
  sem dependência nova), então interface, aberturas e ícones nunca divergem. `branding/LEIAME.md` explica como mudar.
- **Plataformas:** `flippad_marca --icones` gera `branding/gerado/windows/flippad.ico` (7 tamanhos),
  `branding/gerado/linux/hicolor` (9 tamanhos + SVG), `android/res/mipmap-*` (ícone tradicional e adaptativo) e
  `ios/Assets.xcassets/AppIcon.appiconset` (1024 px sem alfa). O executável do Windows, o instalador portátil, o AppImage,
  o APK (manifesto próprio em `android/`) e o app de iOS (catálogo de recursos) passam a usar a marca nova.

## 3. A interface como ateliê

![editor](../img/v3-atelie-editor.png)

| Área | Como ficou |
|---|---|
| Fundo | mesa de madeira clara (textura gerada por código, sem emenda) |
| Painéis | folhas de papel com fibras leves, contorno a lápis levemente irregular e sombra curta |
| Botões | cartõezinhos de papel recortados à mão (cada um treme do seu jeito); o "quique" ao tocar continua |
| Ícones | todos ganharam traço de lápis: um tremor leve, sempre igual, mais uma segunda passada fraca |
| **Stage** | um quadro emoldurado (madeira clara, filetes escuros, sombra) sobre a folha de rascunho do **Backstage**, que fica sobre a mesa. A moldura e a sombra ficam **inteiramente do lado de fora** do quadro: o que se vê dentro é exatamente o que é exportado (teste `tst_canvas`, pixel a pixel na borda) |
| **Timeline** | caderno de animação: espiral na borda, cabeçalhos das camadas como abas, pauta azul-clara em cada linha, cada desenho é uma folhinha sobre a pauta, exposições como traços de lápis e o playhead como uma **fita marcadora de página**. Zoom, rolagem e edição precisa continuam iguais |
| **Paint** | Pintar = lápis amarelo, Misturar = pincelada de azul e amarelo virando verde, Apagar = borracha (ilustrações da marca). Ferramenta em uso fica marcada sem esconder as cores |
| **Cores** | uma **paleta de pintor** de madeira (com o furo do polegar) e as amostras como **gotas de tinta** com reflexo |
| **Tamanho/opacidade** | instrumentos: o tamanho é uma pincelada que engrossa; a opacidade, um tubo de vidro com a tinta atual sobre o xadrez da transparência. A alça mostra a ponta ou a tinta com a opacidade escolhida |

**Desempenho:** pintar o fundo do canvas (mesa + papel + sombra + moldura) custa o mesmo que o antigo (cor +
hachura). Em 1920×1080 foram 2,0 ms contra 2,2 ms; em 2560×1600, 2,2 ms contra 3,1 ms (`docs/medicoes/v3-redesign.txt`).
O desenho do traço não mudou.

## 4. UX multiplataforma

- **Computador:** o painel de camadas tem uma alça na borda virada para o Stage e pode ser alargado ou estreitado
  (200–420 px). A largura fica gravada. Os atalhos continuam, e "Teatro" (`Ctrl+O`) leva à central de projetos.
- **Mão dominante** (Ajustes > Mão que desenha): para quem desenha com a esquerda, as ferramentas e a paleta vão para
  a direita e as camadas para a esquerda. Assim a mão não cobre as ferramentas.

  ![canhoto](../img/v3-atelie-canhoto.png)
- **Celular:** controles grandes, ferramentas em faixas que rolam, Teatro em duas colunas com menus de dedo (folha que
  sobe de baixo). Gestos de zoom, pan e giro iguais aos de antes.
- **Retrato e paisagem:** a janela agora aceita altura a partir de 360 px. No celular deitado, a barra e os botões de
  reprodução ficam mais baixos e as alturas mínimas do Stage e da timeline diminuem. **Ainda fica apertado**: para
  desenhar deitado, o modo Flipbook (tela cheia) funciona melhor. Isso fica como pendência de UX.
- **Retorno visual e animações curtas:** "Projeto salvo" e "Projeto criado", lixeira do Teatro com **Desfazer**,
  cartões que encolhem ao toque. "Reduzir animações" (Gestos) desliga os quiques e mostra a abertura parada.

## 5. O Teatro (central de projetos)

![teatro](../img/v3-teatro.png)

- **Aparece ao abrir o aplicativo** (depois da abertura). Um arquivo passado ao abrir o aplicativo vai direto ao editor.
  No editor, o botão de cortinas (ou `Ctrl+O`) volta ao Teatro.
- **Do armazenamento real:** lê a pasta de projetos (`Documentos/FlipPad`) e as subpastas de um nível, que são as
  **pastas** do Teatro (pastas de verdade, visíveis no gerenciador de arquivos). A pasta `Pincéis` é ignorada.
- **Cada projeto mostra** nome, **miniatura do conteúdo real** (o quadro em que foi salvo, renderizado fora da tela numa
  thread de fundo, um projeto por vez), data da última edição, resolução, quantidade de quadros e FPS.
- **Organização:** busca pelo nome; ordem por última edição, criação ou nome (ordem de dicionário em português);
  Recentes (os 12 últimos abertos ou editados), Todos, Favoritos (estrela no cartão) e pastas (criar e remover a vazia).
- **Menu de cada projeto** (toque longo, botão direito ou "…"): Abrir, Renomear, Duplicar, Favoritar, Mover para pasta,
  Excluir. Excluir **pede confirmação** e manda o arquivo (e a cópia `.bak`) para `.teatro/lixeira/`, com **Desfazer**.
- **Metadados** em `.teatro/biblioteca.json`: favorito, criação, última abertura e o cache de resolução/quadros/FPS e da
  miniatura, com a "assinatura" do arquivo (tamanho + data). Mudou o arquivo, refaz.
- **Segurança:**
  - O Teatro nunca reescreve, migra nem recria um projeto: renomear, mover e duplicar mexem no arquivo inteiro.
  - Ao voltar do editor, o projeto é salvo e fechado antes; se não der para salvar, fica no editor e avisa.
  - Projeto danificado continua na lista, marcado, com o motivo; abrir tenta a cópia de segurança.
  - Metadados estragados são guardados de lado (`biblioteca.json.danificado`) e nenhum projeto some.
  - Projetos antigos (`.flippad.json`) aparecem uma vez só e o arquivo antigo fica intacto.
- **SQLite:** o FlipPad continua sem SQLite (o `.flipad` é JSON v5, ver fase 9). O Teatro usa os arquivos e um JSON de
  metadados. Se o recipiente SQLite vier, o Teatro só precisa ler as dimensões e a miniatura por ele.

### Criar Novo

| Formato | Proporção | Resoluções (a destacada é a padrão) |
|---|---|---|
| Wide Screen | 16:9 | 960×540 · **1280×720** · 1920×1080 · 3840×2160 |
| Ultrawide Screen | 21:9 | 1260×540 · **1680×720** · 2520×1080 · 3360×1440 |
| Social | 9:16 | 540×960 · **720×1280** · 1080×1920 · 2160×3840 |
| Square | 1:1 | 540×540 · **720×720** · 1080×1080 · 2048×2048 |

Fluxo: Teatro > **Criar Novo** > formato > nome, resolução, FPS (6, 8, 12, 15, 24, 30), fundo e quadros iniciais
(1–240) > **Criar**. O arquivo é gravado e abre no editor com as 4 camadas, pronto para desenhar. O fundo não é uma
configuração escondida: é desenho de verdade na camada "Fundo", o mesmo conteúdo em todos os quadros iniciais, e dá para
apagar ou repintar com as ferramentas de sempre. As dimensões valem para o Stage e para a exportação (teste exporta um
quadro e confere 1080×1920 e a cor). "Papel FlipPad" deixa o fundo sem pintura.

![criar novo](../img/v3-criar-novo-ajustes.png)

## 6. As cinco aberturas

![aberturas](../img/v3-aberturas.png)

| # | Cena | Duração | Indicador de progresso |
|---|---|---|---|
| 1 | **A estrela desenhada**: a mão desenha a estrela a lápis; ela ganha cor e rosto, pisca, pula e vai para o lugar dela enquanto o símbolo é desenhado | 3 s | traço de lápis |
| 2 | **Flipbook mágico**: o caderno abre, as páginas viram e um bonequinho corre; ele pula para fora e vira a logo | 4 s | tira de quadros |
| 3 | **A estrela no espaço**: a estrela atravessa o céu azul-escuro com rastro de lápis colorido, gira e para acima da logo | 4 s | trilha de estrelas |
| 4 | **A paleta de tinta**: as gotas pulam da paleta, se juntam e formam a logo | 3 s | pincelada colorida |
| 5 | **Pixel art retrô**: o personagem anda até o cavalete, pinta uma estrela pixel a pixel e ela vira a logo | 5 s | blocos de pixel |

- **Todas** usam a logo oficial (os SVGs de `branding/`) e o nome embaixo, que aparece em 0,3 s e fica legível até o
  fim. O teste confere a tinta do nome em vários instantes e proporções, e que nenhum rastro passa por cima dele.
- **Sorteio:** uma das cinco, nunca a mesma da última vez (gravada nas preferências).
- **Progresso real:** **indeterminado** enquanto a interface é montada, porque não há o que medir. Depois mostra a
  **fração das miniaturas do Teatro já prontas**, quando há miniaturas a preparar. O teste confere que o indicador
  determinado não anda sozinho e que o indeterminado se mexe.
- **Não bloqueia:** o editor e o Teatro carregam de forma assíncrona por trás. A abertura fica até a animação acabar e
  a interface estar pronta. Tocar pula assim que der. Pode ser desligada em Ajustes, e "Reduzir animações" mostra só o
  quadro final.
- **Leves:** desenhadas por código, sem vídeo nem imagens pesadas. Nesta máquina, cada quadro em 1080×1920 levou de
  2 a 8 ms (p50), até ~13 ms (p95). Tudo funciona em qualquer proporção de tela.

## 7. Testes (Linux)

| Suíte | O que confere | Resultado |
|---|---|---|
| `tst_brand` (nova, 12) | leitor de SVG (todos os comandos, arcos, estilos, herança, transformações, avisos), todos os arquivos da marca, "desenhar à mão", texturas sem emenda, aberturas (≤ 5 s, nome legível, logo pronta antes do fim, progresso medido x indeterminado, sorteio sem repetir) | 12/12 |
| `tst_library` (nova, 12) | os 4 formatos × 4 resoluções, fundo compartilhado, escolhas inválidas recusadas, renomear/duplicar/mover/pastas/excluir/desfazer **nos arquivos** (hash igual), busca/ordem/favoritos/recentes, miniatura do conteúdo real, cache após reinício, **ler a biblioteca nunca muda um projeto** (hash e data), danificado e antigo, catálogo estragado | 12/12 |
| `tst_ui` (+6, −1 do painel antigo) | Criar Novo pelo fluxo completo, menu do Teatro inteiro (com confirmação e desfazer), abertura (sem repetir, progresso, pular, desligada), projeto ao iniciar, voltar ao Teatro sem perder trabalho, mão dominante e painel redimensionável | 82/82 |
| `tst_canvas` (atualizado) | moldura por fora do quadro; nenhum pixel do Stage coberto | ok |
| Injeção de falhas | 4 defeitos plantados (moldura cobrindo o Stage, excluir apagando de vez, abertura repetindo, Criar Novo ignorando o FPS) | **4/4 detectados** |
| Todas | Debug **37/37**; AddressSanitizer + UBSan + LeakSanitizer **37/37**; `flippad --self-test` **APROVADO** (agora confere também a marca no pacote, a abertura, o Teatro) | — |

## 8. Pendências e limitações (honestas)

- **Windows, Android, iOS:** no GitHub, os workflows de Linux e Windows passaram com esta versão (relato do usuário).
  O Android compilou e ligou, mas o APK parou no **manifesto próprio**; a correção está na seção 9 e falta reexecutar.
  O **catálogo de recursos** do iOS ainda não passou por nenhum workflow.
- **Aparelhos reais:** desempenho das aberturas, toque, caneta e "mão dominante" não foram testados em celular ou tablet.
- **Celular deitado:** funciona, mas o Stage fica pequeno (ver 4).
- **Lixeira do Teatro:** não se esvazia sozinha (fica em `.teatro/lixeira/`, na pasta de projetos).
- **Pastas:** um nível só (sem pastas dentro de pastas).
- **Miniatura de projeto enorme:** leva o mesmo tempo de abrir o projeto (~0,8 s no projeto de 3000 quadros da fase 9),
  em segundo plano.
- **Marca:** verificar se "FlipPad" e a inspiração no Flipnote não conflitam com marcas de terceiros (já anotado na
  fase 9) antes de publicar.

## 9. Correção depois da primeira execução no GitHub (APK, código 12)

**O que aconteceu.** No workflow Pacotes, o C++ do Android compilou e ligou, e o passo `flippad_make_apk` falhou com o
código 12. No `androiddeployqt` do Qt 6.5.3, esse código é `CannotUpdateAndroidFiles`: o passo que troca os marcadores
do `AndroidManifest.xml` e relê o arquivo. O "RESUMO DOS ERROS" só mostrou a linha `FAILED:`, porque o filtro diferenciava
maiúsculas e a mensagem do `androiddeployqt` começa com "Error in".

**Causa.** O comentário que abria o `android/AndroidManifest.xml` citava os marcadores `-- %%INSERT_...%% --`. O XML não
aceita `--` dentro de comentário. O leitor do Qt (QXmlStreamReader) para com "Expected '>', but got ' '".

**Como foi confirmado (sem Android aqui).** Foram baixados do repositório do Qt (`qtbase`, tag `v6.5.3`) o
`androiddeployqt/main.cpp` e o modelo `src/android/templates`. As funções `updateFile`, `updateAndroidManifest`,
`packageNameFromAndroidManifest` e `cleanPackageName` foram copiadas sem mudança para um programa de teste, que repete
o que o CI faz: copia o modelo, copia `android/` por cima, troca os marcadores e relê o arquivo.

| Manifesto | Resultado |
|---|---|
| Modelo oficial, sem `android/` | aceito; pacote `org.qtproject.example.flippad` |
| Versão entregue (commit `a0ec9ba`) | **código 12**: "Expected '>', but got ' '" (a mesma falha do CI) |
| Corrigido | aceito; pacote `org.qtproject.example.flippad`; nenhum marcador sobrando |
| Corrigido, mas com `package="org.qtproject.example"` | aceito, porém o pacote vira `org.qtproject.example` |

A última linha mostrou um segundo problema, escondido pelo primeiro. Com um manifesto próprio, o Qt 6.5 usa o `package`
escrito nele. O modelo traz `org.qtproject.example`, então o APK mudaria de nome e o Android o trataria como outro app.
No manifesto quebrado isso não aparecia, porque a leitura parava no comentário, antes do `<manifest>`.

**Correção.**
- `android/AndroidManifest.xml` agora é o modelo do Qt 6.5.3 com duas mudanças: o `android:icon` e o `package` fixado em
  `org.qtproject.example.flippad`. O comentário não tem `--`. Voltou também o `allowNativeHeapPointerTagging` do modelo,
  que tinha ficado de fora.
- `tst_brand` ganhou dois testes, que rodam em qualquer sistema e sem Android:
  - o manifesto passa pela mesma troca de marcadores e pela mesma leitura do `androiddeployqt` (exige os marcadores, o
    pacote, o ícone e o nome da biblioteca sem espaços);
  - todo `@mipmap`/`@color` citado existe, os nomes de arquivo seguem a regra do `aapt2`, e os 10 PNGs abrem e têm o tamanho
    de cada densidade (48 dp para o ícone e 108 dp para a frente do adaptativo).
- O XML final também foi lido pelo expat, o mesmo leitor do `aapt2`.
- Workflow Pacotes **v4**: o resumo do Android não diferencia maiúsculas, procura também "cannot", "invalid" etc. e
  mostra as 30 últimas linhas do registro.

**Injeção de falhas (5/5 detectadas):**
- manifesto da versão entregue (o teste mostra a mesma mensagem do CI);
- `package` sem `.flippad`;
- marcador do nome da biblioteca removido;
- frente do ícone faltando em uma densidade;
- cor do fundo do ícone com outro nome.

**Ainda não verificado:**
- o passo seguinte do APK (Gradle/`aapt2`), que depende do SDK do Android. Aqui ele não foi executado;
- a instalação no aparelho.

Os recursos são os mesmos de um ícone adaptativo padrão. Os PNGs foram conferidos byte a byte (assinatura e CRC).
