# Alterações

## V.3 (em preparação — ainda não lançada)

Situação: compila e passa em todos os testes no Linux. No GitHub, os workflows de Linux e Windows passaram com a V.3
(relato do usuário). No Android o código compila, mas o APK parou no manifesto; a correção está abaixo e falta
reexecutar. iOS ainda sem confirmação.
Detalhes e pendências: `docs/v3/11-fase9-lancamento.md`.

### Novidades
- **Teatro**: a central de projetos que aparece ao abrir o FlipPad — miniaturas do conteúdo real, busca, ordem, recentes,
  favoritos, pastas, renomear, duplicar, mover e excluir com lixeira e desfazer.
- **Criar Novo**: Wide Screen 16:9, Ultrawide 21:9, Social 9:16 e Square 1:1, com resolução, FPS, fundo e quadros iniciais.
- **Cinco aberturas** desenhadas à mão (sorteadas sem repetir), com o progresso real do carregamento.
- **Marca nova** (logo desenhada à mão, ícones para Windows, Linux, Android e iOS) e a interface como um **ateliê**:
  mesa de madeira, painéis de papel, Stage emoldurado, timeline como caderno, paleta de tinta, lápis, borracha e mistura
  ilustrados, instrumentos de tamanho e opacidade.
- **Mão dominante** (ferramentas do lado oposto), painel de camadas com largura ajustável e avisos de "salvo"/"criado".
- **Stage e Backstage**: área de desenho além do quadro, divisor arrastável, timecode, tela cheia.
- **Pintura**: pincéis com formato, pressão, inclinação e estabilização; mistura (smudge); borracha com o formato do
  pincel; biblioteca de pincéis `.flipbrush`; disco cromático, paletas, cores recentes e conta-gotas.
- **Timeline Flipbook**: linhas por camada, exposições (×1, ×2…), seleção de vários quadros, copiar/recortar/colar,
  espelhar, mover; onion skin configurável; One Shot, Loop e Ping Pong.
- **Seleção e transformação**: automática, laço, retângulo, elipse; mover, escalar, girar, espelhar, pivô, alinhar.
- **Filtros**: matiz/saturação/brilho, desfoque, ruído, nitidez, lente; efeitos não destrutivos por camada; máscaras.
- **Gestos**: dois dedos para mover/zoom/girar, toques para desfazer/refazer, rejeição de palma; modo Flipbook em
  tela cheia; atalhos configuráveis.
- **Importação, texto e áudio**: fotos com transparência, GIF animado em quadros, texto com fontes do sistema ou
  importadas (respeitando a licença da fonte), uma faixa de áudio com forma de onda e gravação.
- **Exportação**: vídeo MP4/MOV (H.264, HEVC, ProRes) com áudio, GIF próprio (2–256 cores), sequência de imagens,
  transparência real, prévia fiel antes de exportar.
- **Projetos**: extensão `.flipad`; salvamento automático; o projeto atual é salvo antes de abrir ou criar outro.

### Mudanças
- O antigo painel "Projetos" do editor deu lugar ao Teatro (botão de cortinas ou `Ctrl+O`).
- A janela aceita altura a partir de 360 px (celular deitado).
- Os ajustes de vista da timeline (zoom, ajustar, centralizar, altura das linhas) ficam num único botão.
- Projetos `.flippad.json` abrem normalmente; ao salvar, é criado um `.flipad` e o arquivo antigo fica intacto.

### Correções
- **Android:** o APK da V.3 não era gerado (`androiddeployqt`, código 12). O comentário no topo de
  `android/AndroidManifest.xml` tinha `--`, que o XML não aceita dentro de comentário. O manifesto agora é o modelo do
  Qt 6.5.3 com o ícone e o nome do pacote fixado em `org.qtproject.example.flippad` (o mesmo dos APKs anteriores). O
  `tst_brand` lê o manifesto do mesmo jeito que o `androiddeployqt` e confere que todo recurso citado do ícone existe.
- **Workflow Pacotes (v4):** o "RESUMO DOS ERROS" do Android passou a mostrar as mensagens do `androiddeployqt` e as
  últimas linhas do registro.

### Limitações conhecidas
- No celular deitado o Stage fica pequeno (o modo Flipbook em tela cheia funciona melhor).
- A lixeira do Teatro não se esvazia sozinha.
- Exportação de vídeo indisponível no Android e no iOS (FFmpeg desligado nessas plataformas).
- O histórico de desfazer não é salvo no projeto.
- Sem duração independente por camada e sem keyframes (fora do estilo flipbook).
