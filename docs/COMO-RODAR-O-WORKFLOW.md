# Como gerar o Windows (.exe) e o Android (.apk) — 10 minutos, sem instalar nada no seu PC

O GitHub compila para você em máquinas dele (Windows e Linux com Android SDK). Precisa só de uma conta grátis.

## 1. Criar o repositório
Em github.com → **New repository** → nome `FlipPad` → deixe **vazio** (sem README) → *Create*. Pode ser privado.
(Repositório público não gasta minutos; privado tem 2.000 min/mês grátis e o Windows conta em dobro — o build usa ~60 min.)

## 2. Enviar o código
Descompacte `FlipPad-fase3.zip`. Escolha um jeito:

- **Sem terminal:** instale o *GitHub Desktop* → *File → Add local repository* → escolha a pasta `FlipPad` (aceite
  "create a repository") → *Commit to main* → *Publish repository*. (A pasta oculta `.github` vai junto.)
- **Com terminal:** dentro da pasta `FlipPad`:
  ```
  git init -b main && git add -A && git commit -m "FlipPad" 
  git remote add origin https://github.com/SEU_USUARIO/FlipPad.git && git push -u origin main
  ```

## 3. Rodar
(Se você já tinha o arquivo antigo `release.yml`: abra-o no GitHub, clique na lixeira e dê *Commit* — o novo é o `pacotes.yml`.
Use sempre **Run workflow**, nunca "Re-run jobs": o "Re-run" repete o arquivo antigo daquele commit.
Para conferir que é a versão certa, o título da execução deve começar com **"Pacotes v3"**.)

Aba **Actions** → à esquerda **Pacotes** → botão **Run workflow** → escolha em *Qual pacote gerar* (`todos`, `windows`,
`android` ou `linux`) → *Run workflow*. Leva uns 25–40 minutos para todos. Para repetir só o que falhou, escolha só ele.

## 4. Baixar
Na página da execução, role até **Artifacts**:
- `FlipPad-windows` → zip com `FlipPad-windows-x64-portatil.exe` (arquivo único) e `FlipPad-windows-x64-pasta.zip` (reserva).
- `FlipPad-android` → zip com `FlipPad-android.apk`.
- `FlipPad-linux` → o AppImage.

Para publicar numa página de download com botões: `git tag v0.2.0 && git push origin v0.2.0` (ou crie uma *Release*
pelo site). Os arquivos aparecem em *Releases* e a página `docs/site/index.html` passa a funcionar
(troque `SEU_USUARIO/FlipPad` pelo seu repositório, dentro dela).

## 5. Se alguma coisa falhar (é esperado na 1ª vez)
O workflow abre sozinho uma **Issue** chamada "Falha nos Pacotes (execução …)" (e o diagnóstico fica no fim do log do job) com o final do log do passo que falhou.
**Copie o texto dessa Issue e cole aqui**: eu corrijo e você roda de novo.

## 6. Teste de aceitação (o seu "baixar → abrir → usar")
- **Windows limpo:** ative o *Windows Sandbox* (Windows 10/11 Pro: "Ativar ou desativar recursos do Windows"), copie o
  `.exe` para dentro dele e dê dois cliques. É um Windows novo, sem nada instalado. Aparece o aviso azul do SmartScreen
  (o arquivo ainda não é assinado): *Mais informações → Executar assim mesmo*.
- **Android:** passe o `.apk` para o celular (ou baixe da Release), toque nele, permita "instalar apps desconhecidos"
  se o Android pedir, instale e abra. Desenhe um traço, adicione um quadro, reproduza.
- Em ambos, o programa deve abrir direto, sem pedir nada. Se pedir (DLL, erro de runtime), me mande o erro.
- **Android sem celular (dez/2026):** aba Actions → **Android (emulador)** → *Run workflow*. Ele compila o FlipPad para
  um Android 13 de emulador, abre o aplicativo e só passa se a abertura chegar ao Teatro. No artefato
  `abertura-android` ficam o logcat, as linhas `[abertura]` e capturas de tela (leva ~20–30 min).
- **Se no celular ficar em "Montando o ateliê…":** a abertura agora mostra um bilhete com o erro (ou avisa quando
  passa de 20 s). Toque em "Copiar registro" (ou Ajustes > Sobre > "Copiar registro da abertura") e me mande o texto.
  Detalhes: `docs/v4/ABERTURA-ANDROID.md`.

## Opcional: eu mesmo rodar e corrigir por aqui
Se preferir, eu envio o código, disparo o workflow, leio a Issue de falha, corrijo e repito até passar. Para isso: crie
o repositório vazio e um **token fine-grained** (GitHub → Settings → Developer settings → Fine-grained tokens) só para ele,
com validade de 7 dias e permissões *Contents*, *Actions*, *Issues* e *Workflows* = Read and write. Cole o token aqui e
**revogue-o no fim**. Não é obrigatório: o caminho manual acima funciona igual, só é mais lento.

## Assinatura do Android (para poder atualizar o app depois)
Sem configurar nada, cada execução gera uma chave nova (o app instala, mas não atualiza por cima do anterior). Para
manter a mesma chave: gere um keystore, e cadastre em *Settings → Secrets → Actions* os segredos
`ANDROID_KEYSTORE_BASE64` (o arquivo em base64) e `ANDROID_KEYSTORE_PASS`.
