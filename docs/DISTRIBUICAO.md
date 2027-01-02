# Distribuição: baixar, abrir e usar

Regra do projeto: o usuário **baixa um arquivo, abre e usa**. Nada de instalar linguagens, Qt, runtimes ou
dependências, nada de terminal, nada de configurar caminhos ou variáveis. Cada arquivo traz tudo o que precisa.

## PaperCraft 4.2.0: o que falta em cada caminho (conferido em 30/12/2026)

Não é parecer jurídico. As regras das lojas mudam: confira as páginas citadas antes de publicar.

**Antes de qualquer caminho**

1. **O nome.** Já existe na App Store o *DigiCel FlipPad Animation App* (DigiCel Inc.), também de animação quadro a quadro
   (<https://apps.apple.com/us/app/id639401327>). Decida se o nome fica ou muda antes de publicar e antes de escolher o
   identificador do aplicativo, que não muda depois. No Brasil, a busca de marcas é no INPI.
2. **A licença do FlipPad** (`docs/LICENCAS.md`). Sem ela ninguém sabe o que pode fazer com o programa, e o AppImage não pode ser
   distribuído como está: leva um FFmpeg com código GPL.
3. **Testar num aparelho de verdade de cada sistema.** Os testes automáticos rodam em computadores sem tela, sem placa de vídeo e
   sem som. O roteiro está em "Teste de aceitação", abaixo, e o dos leitores de tela em `docs/ACESSIBILIDADE.md`.

| Caminho | O que falta, além disso |
|---|---|
| **Windows, baixar de um site** | assinatura digital, ou conviver com o aviso do SmartScreen. Para projetos de código aberto com licença aprovada pela OSI, a SignPath Foundation assina de graça |
| **Microsoft Store** | um pacote MSIX, que ainda não existe aqui. A conta de pessoa física é gratuita e a loja assina o MSIX |
| **Linux, AppImage** | resolver o FFmpeg (item 2) |
| **Flathub** | licença aberta, declarar o que foi feito por IA e um manifesto escrito por uma pessoa |
| **Android, APK num site** | identificador e chave definitivos (abaixo) e a verificação de desenvolvedor do Google |
| **Google Play** | tudo do APK e mais: Qt 6.10 ou mais novo (a loja exige Android 16, API 36, e páginas de 16 KB; o Qt 6.5.3 dos workflows não atende), um pacote AAB, política de privacidade e, em conta pessoal nova, teste fechado com 12 pessoas por 14 dias |
| **iPhone e iPad** | conta Apple Developer (US$ 99 por ano), compilar com o Xcode 26 (num Mac ou na máquina macOS do GitHub) e com um Qt que o aceite, assinatura e a questão da LGPL na ligação estática. O workflow só confere se compila para o Simulador |

### Um beta no Windows, pelo GitHub

É o caminho mais curto, depois dos três itens acima.

1. *Actions > PaperCraft > Run workflow*, alvo `windows`. No fim da página da execução, baixe o artefato `PaperCraft-windows`.
2. Abra o `FlipPad-PaperCraft-windows-x64-portatil.exe` num Windows de verdade: crie um projeto, desenhe, toque, exporte um vídeo,
   feche e abra de novo.
3. *Releases > Draft a new release*. Crie a etiqueta `papercraft-4.2.0-beta`, anexe o `.exe`, marque *Set as a pre-release* e
   publique. **Não comece a etiqueta com `v`**: as `v*` disparam o workflow Pacotes, que publica a versão anterior na mesma página.
4. Conte no texto que é um beta e que o Windows vai mostrar um aviso, porque o programa ainda não é assinado. Só quem tem acesso
   ao repositório vê a página, a não ser que ele seja público.

### Android: o identificador, a chave e a verificação

O identificador e a chave **não mudam depois da primeira publicação**: com outro, o Android trata o aplicativo como novo e não
atualiza por cima.

1. Escolha um identificador seu, em minúsculas, como `br.com.seunome.nomedoapp` ou `io.github.seuusuario.nomedoapp`. No GitHub:
   *Settings > Secrets and variables > Actions > Variables*, crie `FLIPPAD_APP_ID` com ele.
2. Crie a chave uma vez só e guarde duas cópias fora do repositório. O apelido precisa ser `flippad` (o `keytool` vem com o Java):

   ```
   keytool -genkeypair -keystore flippad.jks -alias flippad -keyalg RSA -keysize 4096 -validity 10000
   base64 -w0 flippad.jks > flippad.txt                                                                   # Linux
   [Convert]::ToBase64String([IO.File]::ReadAllBytes("$PWD\flippad.jks")) | Set-Content flippad.txt       # Windows (PowerShell)
   ```

3. Em *Secrets*, crie `ANDROID_KEYSTORE_BASE64` (o conteúdo de `flippad.txt`) e `ANDROID_KEYSTORE_PASS` (a senha). Sem eles, cada
   execução cria uma chave descartável, e nenhuma versão atualiza a anterior.
4. **Verificação de desenvolvedor.** Desde 30/09/2026 o Google exige, no Brasil, desenvolvedor verificado nas lojas participantes, e
   anunciou que a partir de janeiro de 2027 a regra se estende, ao longo de meses, a todas as formas de instalar, inclusive o APK
   baixado de um site. Sem registro, quem instala passa por um caminho com reinício e 24 horas de espera. Há duas contas no Android
   Developer Console: distribuição limitada, gratuita e sem documento, para até 50 aparelhos autorizados; e completa, com documento
   e taxa única de US$ 25. As duas pedem o APK assinado com a chave definitiva
   (<https://developer.android.com/developer-verification/guides>).

A cada versão publicada, aumente `PAPERCRAFT_BUILD_NUMBER` em `PaperCraft/cmake/Platforms.cmake`: a Play Store recusa um número
repetido, e o Android não instala um menor por cima de um maior.

## Situação real de cada plataforma

(Esta parte e as seguintes falam da versão anterior, da raiz do repositório, até onde não se diz outra coisa.)

| Plataforma | Arquivo entregue | Situação | Evidência |
|---|---|---|---|
| **Linux** | `FlipPad-x86_64.AppImage` (≈ 32 MB) | **Gerado e testado** (também pelo GitHub Actions: o job `linux` do Release passou, incluindo o autoteste em container Ubuntu 22.04 limpo) | Compilado no Ubuntu 22.04 (Qt 6.2.4, glibc 2.35). Autoteste 16/16 em **Ubuntu 22.04 limpo** e em **Ubuntu 24.04 limpo** (sem Qt nem ferramentas; servidor X11 real + OpenGL por software; só as fontes embutidas). Capturas: `docs/img/appimage-ubuntu2204-limpo.png`, `docs/img/appimage-ambiente-limpo.png` |
| **Windows** | `FlipPad-windows-x64-portatil.exe` | **Workflow passou no GitHub com a V.3 (relato do usuário, dez/2026); falta o teste "baixar → abrir → usar"** | O empacotador de arquivo único (NSIS) foi verificado no Wine. Antes, a 1ª execução não achava o `flippad.exe`; o workflow passou a procurar o `.exe` onde estiver. Sem acesso aos registros do GitHub aqui, o resultado é o informado pelo usuário |
| **Android** | `FlipPad-android.apk` | **V.3: o C++ compila e liga no GitHub; o APK parou no manifesto (corrigido, a reexecutar)** | O `androiddeployqt` saiu com o código 12 porque o comentário do `android/AndroidManifest.xml` tinha `--`. A falha foi reproduzida com o código do Qt 6.5.3, e a correção passou no mesmo teste (ver "Manifesto do Android" abaixo). Antes disso, o workflow já fixava SDK 33, build-tools 33.0.2 e NDK 25.2, porque o Gradle do Qt 6.5.3 não lê o `android.jar` da API 36 |
| **iOS** | TestFlight / App Store | **NÃO gerado** | Exige macOS/Xcode e conta Apple Developer (US$ 99/ano). `ios.yml` é um modelo; sem os segredos da Apple só compila para o Simulador |

Pela regra do projeto, a entrega só está **concluída** numa plataforma quando o teste "baixar → abrir → usar" passa
nela. Hoje isso vale **somente para o Linux (x86-64)**. As outras três dependem de executar o pipeline (Windows e
Android: só uma conta no GitHub; iOS: conta Apple) e de repetir o teste de aceitação abaixo.

## O que o usuário final faz

| Sistema | Passos |
|---|---|
| Windows | Baixar `FlipPad-windows-x64-portatil.exe` → dar dois cliques. (Na 1ª vez aparece uma barra por alguns segundos enquanto o programa é preparado.) Se o Windows mostrar "O Windows protegeu o computador", clicar em *Mais informações → Executar assim mesmo* (o arquivo ainda não é assinado digitalmente). |
| Linux | Baixar `FlipPad-x86_64.AppImage` → botão direito → Propriedades → *Permitir executar como programa* (ou `chmod +x`) → dois cliques. |
| Android | Baixar `FlipPad-android.apk` → tocar no arquivo → permitir "instalar apps desconhecidos" para o navegador, quando o Android perguntar → *Instalar* → *Abrir*. |
| iOS | Abrir o convite do TestFlight (ou a página da App Store) → *Instalar* → *Abrir*. |

A página `docs/site/index.html` mostra só o botão do sistema do visitante (detecta Windows/Linux/Android/iOS).

## O que quem distribui faz (uma vez por versão)

1. Subir o repositório para o GitHub e editar `REPO` em `docs/site/index.html` (ex.: `meu-usuario/FlipPad`).
2. `git tag v0.2.0 && git push origin v0.2.0` (ou *Actions → Pacotes → Run workflow*).
3. O workflow `Pacotes` compila Linux, Windows e Android, **roda o autoteste de cada pacote** e publica os arquivos na
   página de Releases. Os links `…/releases/latest/download/<arquivo>` ficam estáveis.
4. (Opcional) Publicar `docs/site` no GitHub Pages para ter a página de download.
5. Android: guardar a chave de assinatura nos segredos `ANDROID_KEYSTORE_BASE64`/`ANDROID_KEYSTORE_PASS`; sem ela cada
   versão sai com uma chave nova e o Android não deixa atualizar por cima da anterior.
6. iOS: rodar o workflow `iOS` depois de cadastrar os segredos da Apple (lista no topo de `ios.yml`).

## Teste de aceitação (o mesmo em todas as plataformas)

O programa tem um autoteste embutido: `flippad --self-test captura.png`. Ele usa a interface de verdade: cria o
projeto, desenha um traço, adiciona camada e quadro, desfaz/refaz, salva e reabre o projeto, reproduz e confere os
pixels da janela (traço vermelho e fundo creme da interface). Sai com código 0 se tudo passou.

Como foi feito no Linux (reproduzível):

```
# 1. Sistema limpo: Ubuntu 24.04 mínimo (debootstrap --variant=minbase), sem Qt nem compiladores
# 2. Só a "tela" e a "placa de vídeo" do PC simulado: Xvfb + Mesa (nada do FlipPad)
# 3. Sem FUSE e sem variáveis de ambiente herdadas (env -i):
env -i HOME=/root APPIMAGE_EXTRACT_AND_RUN=1 DISPLAY=:99 ./FlipPad-x86_64.AppImage --self-test captura.png
```

Resultado: 16 verificações "ok" e `RESULTADO: APROVADO` em Ubuntu 22.04 limpo e em Ubuntu 24.04 limpo (X11 real).
Observação: com o Qt 6.2 (pacote gerado no Ubuntu 22.04) a captura da janela **não funciona** na plataforma `offscreen`
(falha do próprio Qt 6.2, sem efeito no uso normal); por isso o teste de aceitação usa uma tela X11 virtual (Xvfb),
que é o que o workflow `Pacotes` também faz. Com Qt 6.4 o modo `offscreen` funciona.

Um problema real foi achado e corrigido por esse teste: o AppImage dependia das bibliotecas OpenGL/EGL do sistema,
que não existem em Linux sem driver de vídeo. Agora há cópias de reserva embutidas, usadas só se o sistema não as tiver.

## Limitações conhecidas (sem rodeios)

- **Linux:** o AppImage roda em sistemas com glibc ≥ 2.35 (Ubuntu 22.04+, Debian 12+, Fedora 36+, Linux Mint 21+).
  Em sistemas mais antigos (Ubuntu 20.04, Debian 11) não abre. Só x86-64 (não ARM). Em sessões somente-Wayland é
  preciso XWayland (vem por padrão nas distribuições comuns). OpenGL e driver de vídeo vêm do sistema (qualquer
  desktop os tem; sem eles há cópias de reserva embutidas).
- **Windows:** sem certificado de assinatura (OV/EV) o SmartScreen avisa na primeira vez; o `.exe` de arquivo único é um
  empacotador (NSIS) que extrai para `%LOCALAPPDATA%\FlipPad` — não instala nada, não pede administrador.
- **Android:** exige permitir "apps desconhecidos" (autorização normal do sistema). Projetos ficam na área privada do app.
- **iOS:** não existe jeito legítimo de entregar um app instalável sem conta Apple Developer.
- **Não foi medido em GPU real nem em celular:** todas as medições e o autoteste usaram renderização por software.

## Ícones e marca (V.3)

Os ícones de todas as plataformas saem dos SVGs de `branding/` (ver `branding/LEIAME.md`) e já estão no repositório:
Windows `branding/gerado/windows/flippad.ico` (executável e instalador portátil), Linux `branding/gerado/linux/hicolor`
(AppImage), Android `android/res` com o manifesto `android/AndroidManifest.xml` (ligado pelo CMake com
`QT_ANDROID_PACKAGE_SOURCE_DIR`) e iOS `ios/Assets.xcassets` (catálogo de recursos, ícone `AppIcon`). Depois de mudar a
marca: `flippad_marca --icones .` e conferir no aparelho/sistema.

### Manifesto do Android

`android/AndroidManifest.xml` é o modelo do Qt 6.5.3 (`qtbase/src/android/templates`) com duas mudanças: o
`android:icon` e o `package` fixado em `org.qtproject.example.flippad`. Cuidados:

- **Nome do pacote.** Com um manifesto próprio, o Qt 6.5 usa o `package` escrito nele. Sem manifesto, o Qt gerava
  `org.qtproject.example.flippad`, e é esse o nome que os APKs anteriores usavam. Trocar o nome (por exemplo, por um
  domínio próprio antes de publicar na Play Store) faz o Android tratar o app como **outro aplicativo**: não atualiza
  por cima do anterior. Por isso a troca é uma decisão de publicação, não um ajuste.
- **Comentários.** O XML não aceita `--` dentro de comentário. O `androiddeployqt` relê o arquivo e para com o código 12.
- **Marcadores.** Os `-- %%INSERT_...%% --` e `<!-- %%INSERT_PERMISSIONS -->`/`<!-- %%INSERT_FEATURES -->` precisam
  ficar: é por eles que entram o nome da biblioteca, a versão e as permissões (microfone).
- **Ao trocar a versão do Qt:** copiar o modelo da versão nova e repetir só as duas mudanças.
- O `tst_brand` confere tudo isso sem Android instalado: aplica os mesmos marcadores, lê o resultado como o
  `androiddeployqt` e confere cada `@mipmap`/`@color` citado e o tamanho de cada PNG por densidade.

