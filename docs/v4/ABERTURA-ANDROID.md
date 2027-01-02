# "Montando o ateliê…" sem fim no Android (dez/2026)

## O que acontecia
A interface pesada (Teatro + editor) é montada por trás da abertura, num `Loader` assíncrono do `Main.qml`. Quem decide
quanto tempo essa montagem ganha é o controlador de incubação do Qt Quick. No Qt 6.5.3 (o do APK), enquanto há animação
na tela, ele monta durante `(1000 / taxa da tela) / 3` milissegundos **por quadro desenhado**
(`qsgthreadedrenderloop.cpp`: `incubateFor(m_incubation_time)` depois de cada sincronização): 5 ms a 60 Hz, 2 ms a 120 Hz.

A abertura antiga era um único item que repintava a tela inteira com QPainter a cada quadro. Na sincronização (com a
linha principal parada) isso custava 13 ms por quadro em 1080×2400 num processador de computador (medido) e mais num
celular, além do envio da imagem para a GPU. Resultado: poucos quadros por segundo × poucos milissegundos por quadro =
a interface ganhava algumas dezenas de milissegundos de montagem por segundo. No celular, "Montando o ateliê…" não saía.

Medido nesta máquina, simulando um aparelho (1 núcleo, escala 2,2, laço de desenho com linha separada, a mesma abertura
antiga): a interface ficava pronta **5,5 s** depois do primeiro quadro com o controlador do Qt e **2,5 s** com o novo.

## O que mudou
- `IncubationDriver` (src/app): monta em fatias de tempo em toda volta do laço de eventos, intercaladas com os quadros
  (10 ms durante a abertura, 4 ms depois). Não depende de quantos quadros a tela desenha.
- Abertura nova (`SplashSceneItem` + `brand/SplashScenes`): cada peça de papel é pintada uma vez; a cada quadro só
  mudam matrizes e opacidade na GPU. A linha principal fica livre para montar.
- Falhas não ficam mudas: `Loader.Error` vira um bilhete na abertura (erro do QML, "Tentar de novo", "Copiar registro");
  passando de 20 s, a abertura avisa que está demorando (sem esconder nada: a montagem continua).
- Os sons iniciais dos Albums são sintetizados em segundo plano (antes seguravam a janela na primeira abertura).

## Como conferir num Android
1. **Emulador (CI)**: aba Actions → **Android (emulador)** → Run workflow. Compila para x86_64 com o mesmo Qt 6.5.3,
   abre num Android 13 e só passa se o logcat disser "abertura concluída". O artefato `abertura-android` traz o logcat,
   as linhas da abertura e capturas de tela.
2. **Aparelho**: instale o `FlipPad-android.apk` do workflow Pacotes. Se a abertura não terminar, o bilhete de erro
   (ou o aviso de demora) aparece na própria tela; o registro sai por Ajustes > Sobre > "Copiar registro da abertura",
   ou pelo logcat: `adb logcat | grep "\[abertura\]"`. O script `scripts/android-emulador-abertura.sh` faz a mesma
   conferência num aparelho ligado por USB.

## O registro da abertura
Cada linha tem o tempo desde o início do processo: "controladores e bibliotecas prontos", "Main.qml carregado",
"primeiro quadro desenhado" (com a API gráfica, a escala e a taxa da tela), "interface montada" (e quanto tempo de
montagem levou), "abertura concluída". Erros do QML entram no meio. Se a linha principal passar 3 s sem responder
durante a abertura, uma linha de vigia anota isso com a última etapa alcançada. O arquivo fica em
`<dados do aplicativo>/diagnostico/abertura.txt`; o da abertura anterior, em `abertura-anterior.txt`.
