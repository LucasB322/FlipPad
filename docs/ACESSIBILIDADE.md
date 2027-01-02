# Acessibilidade na versão PaperCraft

O que existe, o que foi testado de verdade e o que ainda não foi. As opções ficam em **Configurações > Acessibilidade**, na tela
inicial (engrenagem) ou dentro do editor, e valem em todas as telas.

## Situação dos leitores de tela

| Leitor | Situação em 31/12/2026 |
|---|---|
| Orca (Linux) | **Testado** com o Orca 46.1 e o aplicativo de verdade, pelo teclado, em português e em inglês (abaixo) |
| Narrador e NVDA (Windows) | Preparado, **não testado**: falta um Windows com o leitor ligado |
| TalkBack (Android) | Preparado, **não testado**: falta um aparelho |
| VoiceOver (iPhone e iPad) | Preparado, **não testado**: falta um aparelho e um pacote assinado |

"Preparado" quer dizer que cada controle tem nome, papel, estado e ação, e que os avisos usam o recurso de cada sistema. Não quer
dizer compatível: no Linux tudo isso já existia, e mesmo assim o teste com o Orca mostrou os defeitos listados adiante.

### O teste com o Orca

O FlipPad (Qt 6.4.2, X11 virtual) foi aberto com o Orca ligado e usado só pelo teclado. Esta máquina não tem saída de som, então o
que o Orca falaria foi gravado em texto. Percurso: Teatro, Criar Novo (as duas folhas), editor, biblioteca de pincéis, ferramentas,
camadas, trocar, criar e excluir quadros, desfazer, descrições (F2, F3 e F4), ajuda (F1), exportar, voltar ao Teatro, menu do
projeto, excluir com confirmação, Configurações, Tutorial e os três primeiros passos de uma lição.

Exemplos do que ele disse: "Stage. Quadro 1 de 8, sem desenho nesta camada"; "Desfeito: Novo quadro. Agora são 8 quadros";
"Camada Personagem, 2 de 4"; "Excluir "Projeto 8"? O projeto sai do Teatro e vai para a lixeira…"; "Passo 2 de 7. Toque no pincel
para abrir a biblioteca e escolha um brush de que você goste."

Defeitos que só apareceram assim, já corrigidos (quase todos têm hoje um teste automático):

- ao abrir um diálogo ou mudar de folha, o foco ficava no que já não estava à vista, e o leitor calava até o próximo Tab;
- fechar uma janela não devolvia o foco ao botão que a abriu, e Esc não fechava as janelas do editor;
- a lista de camadas rolava para fora da vista quando se andava por ela com o teclado;
- a pergunta antes de excluir um projeto não era lida, só os botões;
- avisos fora de hora ao abrir o aplicativo e ao sair do editor;
- os quadros por segundo eram lidos como "6", "8" e "12", sem dizer do quê, e os botões que abrem painéis, como caixas de seleção.

Não foi percorrido com o Orca: gravação de áudio, texto, transformação, efeitos, importação e o resto das lições (elas pedem
desenhar; o botão Avançar deixa passar de um passo sem fazê-lo).

## O que há para cada necessidade

**Baixa visão.** Tamanho da interface e tamanho dos textos, separados; quatro temas (Papel, Papel claro, Alto contraste e Alto
contraste escuro); contornos mais visíveis; papel liso, sem textura atrás das letras; nomes nos ícones; anel em volta do que está em
foco. Os testes medem o contraste das cores de texto de cada tema sobre os papéis dele: no mínimo 4,5:1 nos dois primeiros e 7:1 nos
de alto contraste (avisos de perigo, 4,5:1; o ícone verde, 3:1).

**Leitores de tela.** Avisos falados do que muda no editor (quadro, camada, ferramenta, painel, desfazer), que podem ser desligados;
descrição do quadro, da timeline e da ferramenta em palavras; e, onde houver, leitura do Tutorial com a voz do aparelho.

**Mãos e braços.** Controles maiores, mais espaço entre eles, ignorar toques repetidos, botões no lugar de arrastar (altura da
timeline, janelas, listas), barra de apoio para usar com uma mão e sem gestos de dois dedos, mão que desenha e atalhos que se podem
trocar. Teclados externos e acionadores que se comportam como teclado (Tab, Espaço, Enter) usam a mesma navegação.

**Movimento e segurança.** Reduzir animações, desligar a abertura e a montagem do ateliê, botões de ajuda e confirmação antes de
excluir.

## Pelo teclado

| Tecla | O que faz |
|---|---|
| Tab / Shift+Tab | próximo controle / anterior |
| F6 / Shift+F6 | próxima área da tela / anterior |
| Espaço ou Enter | aperta o que está em foco |
| Setas | ajustam a régua em foco; fora dela, trocam de quadro |
| Esc | fecha o que está na frente, uma coisa por vez |
| F1 | ajuda da área em que se está |
| F2 / F3 / F4 | descreve o quadro / a timeline / a ferramenta |
| Alt+↑ / Alt+↓ | camada de cima / de baixo |
| Ctrl+↑ / Ctrl+↓ | timeline mais alta / mais baixa |

Os demais atalhos estão em Configurações > Acessibilidade > Mobilidade > Atalhos do teclado, e os principais podem ser trocados ali.

## Limites conhecidos

- **Desenhar pede um ponteiro** (mouse, caneta ou dedo). Pelo teclado dá para organizar, tocar, consultar e exportar, não para
  traçar. A descrição do desenho diz quantos traços há, onde estão e de que cor, não o que eles representam.
- O seletor de arquivos é o do sistema e segue a acessibilidade dele.
- A leitura do Tutorial em voz alta depende do módulo de voz do Qt no pacote e de uma voz instalada no aparelho para o idioma
  escolhido. Sem isso, o botão Ouvir não aparece e o texto continua na tela. O pacote para Linux sai sem ela.
- Com todas as ajudas ligadas num celular pequeno, a área de desenho fica pequena; a tela cheia resolve.

## Roteiro para testar num aparelho

Ligue o leitor antes de abrir o FlipPad. Em cada passo, anote o que foi dito e se deu para continuar sem olhar.

1. **Teatro.** Percorra a tela. Cada botão diz o que faz? A engrenagem é "Configurações"?
2. **Criar Novo.** Escolha um formato, dê um nome e crie. O leitor avisa que a folha abriu e que o projeto foi criado?
3. **Editor.** Chegue ao Stage. Ele diz o quadro? Crie dois quadros, volte um, desfaça: cada mudança é dita uma vez só?
4. **Camadas.** Troque de camada, esconda e mostre uma.
5. **Painéis.** Abra e feche os pincéis e exportar. O foco entra na janela e volta ao botão?
6. **Excluir.** No Teatro, exclua um projeto. A pergunta é lida? Cancele uma vez e confirme na outra.
7. **Configurações.** Troque o idioma: o leitor passa a falar o novo? Mexa nos volumes: o valor é dito?
8. **Tutorial.** Abra um capítulo, vire a folha e faça uma lição.

| Sistema | Ligar o leitor | Repare também |
|---|---|---|
| Android | Configurações > Acessibilidade > TalkBack | tocar duas vezes aciona o controle; "voltar" fecha o que está aberto |
| Windows | Ctrl+Windows+Enter (Narrador) ou abrir o NVDA | os avisos falados pedem Windows 10 versão 1709 ou mais novo |
| iPhone e iPad | Ajustes > Acessibilidade > VoiceOver | precisa do aplicativo assinado (docs/DISTRIBUICAO.md) |
| Linux | Alt+Super+S | |

## Para quem mexe no código

| Peça | Papel |
|---|---|
| `AccessService` (`Access`) | as opções, salvas no arquivo de configurações |
| `FocusGuide` (`Guide`) | foco pelo teclado, áreas, diálogos (`keyboardScope`), janelas soltas (`enter`) e o anel |
| `Announcer` (`Announce`) | os avisos: AT-SPI, UI Automation, Android e iOS, ou o aviso próprio do Qt a partir do 6.8 |
| `SceneReader` (`Reader`) | o quadro, a timeline e a ferramenta em palavras |
| `EditorVoice.qml` | o que se diz enquanto se trabalha |
| `Theme` | as cores dos quatro temas |

Marcas na QML: `keyboardScope` (diálogo), `keyboardRegion` (área do F6), `keyboardStart` (por onde o foco começa) e `keyboardAside`
(não começa por aqui). Os testes estão em `PaperCraft/tests/tst_configuracoes.cpp`.
