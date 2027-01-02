# FlipPad, versão PaperCraft

O mesmo FlipPad, com o mesmo motor, numa interface construída como uma bancada de papelão: peças com espessura, paredes e
sombra, a moldura de madeira do Stage, o caderno de espiral da timeline, a abertura 3D, a montagem do ateliê ao entrar no
editor e a coleção de pincéis Papercraft; em dez idiomas, com sons próprios, opções de acessibilidade e um tutorial. Versão 4.2.0;
o que mudou está no `CHANGELOG.md` da raiz.

É um projeto **separado**: tudo o que é novo está nesta pasta (mais `.github/workflows/papercraft.yml`), e a versão atual
continua funcionando por conta própria.

**Esta pasta não compila sozinha.** O motor é o do projeto, usado sem cópia: desenho, camadas, timeline, pincéis, áudio,
projetos e exportação são exatamente os mesmos. No computador e no GitHub, o resto do FlipPad precisa estar ao lado dela:

```
FlipPad/
  CMakeLists.txt  src/  qml/  tests/  third_party/  branding/  docs/  tools/  android/  ios/  .github/ ...
  PaperCraft/     <- esta pasta
```

## Compilar e abrir

As dependências são as do projeto: Qt 6, CMake 3.21 e C++20. Uma é opcional, o módulo Qt TextToSpeech, que lê o tutorial em
voz alta; sem ele tudo compila igual e o botão Ouvir não aparece. Compilada e testada em Linux com o Qt 6.4.2,
o 6.5.3 (o dos workflows do projeto) e o 6.7.3, e como programa do Windows (Qt 6.5.3, compilador MinGW, executado no Wine).
Com o Visual Studio, no Android e no iOS, quem compila é o workflow.

```bash
# a partir da raiz do repositório
cmake -S PaperCraft -B build-papercraft -DCMAKE_BUILD_TYPE=Release
cmake --build build-papercraft
./build-papercraft/flippad_papercraft
```

A versão atual continua igual: `cmake -S . -B build`. As duas podem ser compiladas e instaladas lado a lado.

| Sistema | Como gerar | Resultado |
|---|---|---|
| Linux | `bash PaperCraft/scripts/build-appimage.sh` | `dist/FlipPad-PaperCraft-x86_64.AppImage` |
| Windows, Android | aba **Actions → PaperCraft → Run workflow**, e escolha o alvo | artefato da execução |
| iOS | o mesmo workflow, alvo `ios` | só confere se compila para o Simulador; instalar num iPhone exige conta Apple Developer |

No Windows, com o Qt 6.5.3 (MSVC 2019 64) e o Visual Studio 2022 instalados, os três comandos acima também funcionam no
*x64 Native Tools Command Prompt*. No Android, o alvo é `flippad_papercraft_make_apk`; os passos completos estão no workflow.

## O que há em cada pasta

| Pasta | Conteúdo |
|---|---|
| `qml/components/` | as peças: placas, botões, réguas, etiquetas, o caderno, o divisor, a barra de apoio |
| `qml/animations/` | janelas, painéis, a bandeja de abas e o encaixe da montagem |
| `qml/views/` | as telas: abertura, editor, Stage, ferramentas, pincel, biblioteca, camadas, timeline |
| `qml/settings/` | o painel Configurações, uma página por categoria |
| `qml/tutorial/` | o livro do Tutorial, as lições guiadas e a ajuda dos botões "?" |
| `src/` | o pintor das peças, as cores (`Theme`), a abertura 3D (`Diorama*`), a montagem, os estados das janelas, a divisa, os serviços (idioma, sons, acessibilidade, tutorial, voz) e o `main.cpp` |
| `i18n/` | as traduções: um `.ts` por idioma e o `.qm` gerado dele |
| `fontes/`, `sons/`, `arte/` | as letras de japonês, coreano e chinês, a música e os efeitos, as ilustrações; cada pasta traz o código que gera os arquivos ou a licença |
| `android/`, `cmake/`, `scripts/` | o que cada sistema pede, com nome próprio |
| `tests/`, `tools/` | os testes e a ferramenta que grava imagens e vídeo |

Papelão, cartolina, papel e madeira não são imagens: são pintados na densidade da tela. A marca vem de `branding/`.

Na compilação, as 65 telas e componentes daqui se juntam às 18 telas da versão atual que não mudam de estrutura (Teatro,
exportação, sons, efeitos, áudio...), numa pasta dentro de `build-papercraft/`. Essas 18 são **copiadas** para lá, e só
na cópia quatro coisas mudam (`cmake/MergeQml.cmake`): o cartão de papel vira o cartão com volume, as curvas com quique viram
curvas calmas, o conteúdo rolável deixa de ser pintado numa camada à parte (ela ficava preta quando a janela crescia sem
placa de vídeo) e os tamanhos passam a seguir as opções de acessibilidade.

## A abertura 3D

Uma maquete de papelão montada peça por peça: a base com espessura, a caixa que se dobra a partir de um molde plano, o céu e
os morros que levantam pela dobra, o caderno, a estrela facetada, as argolas e as sete letras do nome. No fim, o caderno e as
letras voam para o cabeçalho do Teatro, que já está pronto por baixo, e viram a logo de sempre.

- É 3D de verdade: cada peça tem lugar, giro e espessura num espaço com câmera em perspectiva e uma luz só; as laterais e as
  sombras saem da posição das peças (`Diorama.cpp`). Não usa o Qt Quick 3D nem nenhuma dependência nova.
- As poses andam a 20 por segundo, para parecer stop motion; a câmera anda lisa.
- **O carregamento continua à vista e nunca espera a animação além da conta.** As peças são pintadas em segundo plano; a régua
  da frente mostra o progresso real; demora e erro aparecem com os avisos e botões de sempre. Se uma peça atrasa, a cena
  espera no máximo 1,2 s e segue. Um toque pula para o Teatro assim que o aplicativo está pronto.
- Dura cerca de 3,9 s (a anterior, 2,8 s). Em **Configurações > Preferências gerais** dá para vê-la de novo ou voltar às quatro
  aberturas anteriores.
- O registro diz como foi em cada aparelho: `[abertura 3D] N quadros em M ms, maior intervalo…`.

## Os pincéis Papercraft

Dezesseis pincéis que desenham peças de papel, papelão, cartolina e papel amassado, no mesmo motor, quadro a quadro. Lista,
ajustes, medições e como acrescentar outros materiais: [docs/PINCEIS-PAPERCRAFT.md](../docs/PINCEIS-PAPERCRAFT.md).

## Animações do editor

Dois movimentos, bem separados:

- **A montagem do ateliê** acontece uma vez, na primeira entrada no editor, em 1,08 s: base, Stage com a moldura, ferramentas,
  camadas, caderno e, por último, a barra e os acessórios. Um relógio só (`AssemblyClock`) posiciona todas as peças. Qualquer
  toque, clique ou tecla a termina **antes** de chegar à interface, então ela nunca atrasa ninguém.
- **O uso** é quase instantâneo: abrir uma janela leva 210 ms e fechar, 180 ms. O caderno da timeline e as camadas encaixadas
  deslizam inteiros em até 230 ms, com o Stage acompanhando. Apertar um botão, 90 ms. Sem quique, giro ou escala.

Cada janela tem cinco estados (`PanelMotion`): fechada, abrindo, aberta, movendo e fechando. Um número só anima a abertura, e
posição e opacidade são contas em cima dele: duas animações nunca disputam a mesma propriedade, e mudar de ideia no meio
continua de onde está. Arrastar uma janela ou a divisa segue o dedo no mesmo evento.

As janelas são **sólidas** (`SolidPiece`): um toque nelas não passa para o desenho nem para a timeline embaixo. Assim que uma
janela começa a fechar é o contrário: o toque já vale para o que está atrás dela, e o teclado volta para o editor.

Em **Configurações > Preferências gerais** e em **Acessibilidade**: ligar e desligar a montagem, vê-la de novo e "Reduzir
animações", que deixa tudo imediato.

## Configurações, idiomas, sons, acessibilidade e tutorial

O mesmo painel abre pela engrenagem da tela inicial e pela do editor, com cinco categorias. Nada nele depende de som ou de
internet, e tudo fica em `papercraft.ini`.

- **Idiomas.** O texto de origem é o português, no próprio código: `qsTr("...")` na QML e `say("...")` no C++
  (`src/domain/Language.h`). Depois de criar ou mudar um texto, `python3 scripts/traducoes.py` diz o que falta em cada idioma.
  O japonês, o coreano e o chinês usam recortes de fonte com as letras que os textos pedem: `python3 scripts/fontes_cjk.py`
  refaz os recortes quando um texto novo traz uma letra nova.
- **Sons:** [docs/SONS-DO-APLICATIVO.md](../docs/SONS-DO-APLICATIVO.md).
- **Acessibilidade:** [docs/ACESSIBILIDADE.md](../docs/ACESSIBILIDADE.md), com o que foi testado e o roteiro para testar num
  aparelho.
- **Tutorial.** As páginas estão em `qml/tutorial/TutorialBook.qml`. As lições acompanham o que a pessoa faz de verdade num
  projeto só delas: antes, o projeto aberto é salvo e fechado; se não der para salvar, a lição não começa.

## Testes

```bash
ctest --test-dir build-papercraft --output-on-failure
```

- `tst_ui`: os **mesmos** testes de interface da versão atual (`tests/tst_ui.cpp`, sem mudança), rodando com as telas novas. Dois
  não se aplicam e estão explicados em `tests/BLACKLIST`: o do protótipo 3D, que esta versão substitui, e um que arrasta uma
  borda através da janela de Ajustes (aqui as janelas são sólidas; o mesmo roteiro, com a janela fechada, está no próximo).
- `tst_papercraft`: peças, estados das janelas, montagem, divisa, Onion Skin, toques, espaço do desenho em cada tamanho de tela.
- `tst_abertura`: a abertura 3D, com o desenho por software e com a cena da placa de vídeo (QRhi nulo): geometria, sombras,
  ordem das peças, espera, erro, demora, toque, memória devolvida no fim.
- `tst_materials` e `tst_pinceis`: os pincéis Papercraft no motor e na interface.
- `tst_configuracoes`: o painel, os sons, os temas (com o contraste medido), os tamanhos, o teclado, os avisos falados e o tutorial.
- `tst_idiomas`: os dez idiomas, em todas as telas: nada em português fora do português, plurais, números, datas e letras.
- `tst_startup`: a abertura de verdade, pelo executável. `autoteste`: `flippad_papercraft --self-test captura.png`.

No Windows, rode sempre pelo `ctest`, que prepara duas coisas que faltam a um teste sem tela: a fonte do sistema (sem a Segoe UI,
cada letra vira um quadrado largo e as medidas falham sem motivo) e o estilo dos controles do Qt (o nativo pede o tema a uma
janela de verdade e enche o registro de avisos). O programa aberto numa tela não precisa de nada disso.

Para conferir num aparelho: `--startup-check` (sai com 0 quando chega ao Teatro) e `--editor` (abre direto no editor; o registro
`[montagem]` diz quantos quadros a montagem teve e o maior intervalo entre eles). `FLIPPAD_SEM_MONTAGEM=1` entra sem a montagem.

Imagens e vídeo da interface, sem abrir janela (`--abertura 2.5` captura a abertura nesse segundo; `papercraft_pinceis` faz a
folha de amostras dos pincéis e, com `--medir`, os tempos):

```bash
FLIPPAD_SEM_MONTAGEM=1 QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
  ./build-papercraft/tools/papercraft_shot --out editor.png --size 1366x768
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
  ./build-papercraft/tools/papercraft_filme --out quadros --cena tudo
ffmpeg -framerate 60 -i quadros/%05d.png -pix_fmt yuv420p filme.mp4
```

## Microfone no Android

A interface pergunta "há microfone?" ao ser criada. No Qt 6.5 para Android essa pergunta também **pede a permissão** de gravar,
com o aplicativo parado, e o derruba se o pedido terminar sem resposta. Aqui (`src/Microphone.h`) quem responde é o sistema, sem
pedir nada: a permissão aparece só quando a pessoa toca em Gravar. Nos outros sistemas nada muda.

## O que as duas versões dividem

- **Windows e Linux:** os mesmos projetos, pincéis, sons e fontes. A organização das janelas fica em `papercraft.ini`, separada.
- **Android e iOS:** são dois aplicativos diferentes para o sistema, então cada um guarda os próprios projetos. Os arquivos
  `.flipad` abrem nos dois.
