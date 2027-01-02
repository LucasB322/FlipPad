#!/usr/bin/env bash
# Abre a versão PaperCraft num Android (o emulador do workflow "PaperCraft" ou um aparelho ligado por USB) e confere:
#   1. a ABERTURA de verdade: o registro no logcat ("[abertura]") chega ao Teatro;
#   2. o EDITOR: abre direto no editor, espera a montagem do ateliê, guarda capturas dela e confere que ele continua aberto
#      (a medição da montagem é só informativa).
# Sai com 0 se deu tudo certo, 1 se a interface não montou, 2 se o tempo acabou, 3 se o aplicativo fechou na abertura e 4 se
# fechou no editor.
# Guarda em ./abertura-papercraft/: logcat completo, as linhas da abertura, as medições da abertura 3D e da montagem do
# ateliê e capturas de tela.
#   uso: bash PaperCraft/scripts/android-emulador-abertura.sh FlipPad-PaperCraft.apk [segundos=180]
set -u
APK="${1:?informe o APK}"
LIMITE="${2:-180}"
PACOTE="org.qtproject.example.flippad_papercraft"
ATIVIDADE="$PACOTE/org.qtproject.qt.android.bindings.QtActivity"
OUT="abertura-papercraft"
mkdir -p "$OUT"

adb wait-for-device
adb shell getprop ro.build.version.release | sed 's/^/Android /'
adb shell getprop ro.product.cpu.abi | sed 's/^/ABI: /'
adb install -r "$APK" || { echo "não instalou"; exit 3; }

captura() { adb exec-out screencap -p > "$OUT/$1.png" 2>/dev/null || true; }

# O que o aplicativo expõe a um leitor de tela (só informativo; não substitui ouvir o TalkBack): o uiautomator se liga como um
# serviço de acessibilidade e guarda a árvore. Na primeira vez o Qt ainda está ligando a dele, então são duas tentativas.
arvore() {
  for _ in 1 2; do
    timeout 40 adb shell uiautomator dump "/sdcard/$1.xml" > /dev/null 2>&1 || true
    sleep 2
  done
  adb pull "/sdcard/$1.xml" "$OUT/acessibilidade-$1.xml" > /dev/null 2>&1 || true
  if [ -s "$OUT/acessibilidade-$1.xml" ]; then
    echo "acessibilidade ($1): $(grep -oE '(text|content-desc)="[^"]+"' "$OUT/acessibilidade-$1.xml" | sort -u | wc -l) nomes expostos ao leitor de tela"
  else
    echo "acessibilidade ($1): o uiautomator não conseguiu ler a tela"
  fi
}

# O que interessa de uma queda, curto o bastante para copiar: onde a abertura estava e a pilha inteira, com as funções do Qt
# (só as linhas do FlipPad não bastam: a queda costuma estar mais acima). Quedas de outros programas do aparelho ficam de fora.
resumo_da_queda() {
  echo "===== RESUMO DA QUEDA (copie daqui) ====="
  grep -F "[abertura]" "$1" | sed 's/^.*\[abertura\]/[abertura]/' | tail -n 4
  awk -v desteApp=">>> $PACOTE <<<" '
    / E AndroidRuntime: /           { print; next }   # queda no lado Java
    / F libc +: Fatal signal /      { print; next }
    / F DEBUG .*[*][*][*] [*][*][*]/ { deste = 0 }    # começa o relato de outra queda
    index($0, desteApp)             { deste = 1 }
    deste && / F DEBUG .*(signal |Cause: |Abort message|#[0-9]+ pc )/ { print }
  ' "$1" | sed -E 's/^.* [EF] (libc|DEBUG|AndroidRuntime) *: *//; s# /data/app/[^ ]*/# #; s/ \(BuildId: [0-9a-f]+\)//' | head -n 90
}

echo "===== 1. abertura até o Teatro ====="
adb logcat -c
adb shell am start -W -n "$ATIVIDADE" | sed 's/^/am: /'
resultado=2
inicio=$(date +%s)
proximaCaptura=0 # as primeiras seguidas: a maquete 3D sendo montada
while true; do
  agora=$(( $(date +%s) - inicio ))
  adb logcat -d 2>/dev/null | grep -F "[abertura]" > "$OUT/abertura.txt" || true
  if grep -q "abertura concluída" "$OUT/abertura.txt"; then resultado=0; break; fi
  if grep -q "ERRO: a interface não montou" "$OUT/abertura.txt"; then resultado=1; break; fi
  if ! adb shell pidof "$PACOTE" > /dev/null 2>&1 && [ "$agora" -gt 8 ]; then resultado=3; break; fi
  if [ "$agora" -ge "$proximaCaptura" ]; then captura "abertura-${agora}s"; if [ "$agora" -lt 12 ]; then proximaCaptura=$(( agora + 1 )); else proximaCaptura=$(( agora + 10 )); fi; fi
  if [ "$agora" -ge "$LIMITE" ]; then resultado=2; break; fi
  sleep 1
done
sleep 2
captura "teatro"
[ "$resultado" -eq 0 ] && arvore "teatro"
# a abertura não pode pedir nada à pessoa (o microfone é pedido só quando ela toca em Gravar)
if adb shell dumpsys window 2>/dev/null | grep "mCurrentFocus" | grep -qi "permission"; then
  echo "::warning title=Pedido de permissão na abertura::o Android está mostrando um pedido de permissão por cima do ateliê (veja teatro.png)"
fi
adb logcat -d > "$OUT/logcat-abertura.txt" 2>/dev/null || true
cat "$OUT/abertura.txt"
# quantos quadros a abertura 3D teve e o maior intervalo entre eles (só informativo: o emulador desenha sem placa de vídeo)
grep -F "[abertura 3D]" "$OUT/logcat-abertura.txt" | sed 's/^.*\[abertura 3D\]/[abertura 3D]/' | tee "$OUT/abertura-3d.txt" || true

echo "===== 2. o editor e a montagem ====="
if [ "$resultado" -eq 0 ]; then
  adb shell am force-stop "$PACOTE"
  adb logcat -c
  adb shell am start -W -n "$ATIVIDADE" -e applicationArguments "--editor" | sed 's/^/am: /'
  for i in 1 2 3 4 5 6; do captura "editor-$i"; done
  for i in $(seq 1 40); do
    adb logcat -d 2>/dev/null | grep -F "[montagem]" > "$OUT/montagem.txt" || true
    [ -s "$OUT/montagem.txt" ] && break
    sleep 1
  done
  captura "editor-pronto"
  arvore "editor"
  adb logcat -d > "$OUT/logcat-editor.txt" 2>/dev/null || true
  if [ -s "$OUT/montagem.txt" ]; then cat "$OUT/montagem.txt"; else echo "sem medição da montagem (o argumento --editor pode não ter chegado ao aplicativo)"; fi
  adb shell pidof "$PACOTE" > /dev/null 2>&1 || resultado=4
fi

case $resultado in
  0) echo "OK: a abertura chegou ao Teatro e o editor abriu" ;;
  1) echo "FALHOU: a interface não montou (veja o erro do QML acima)" ;;
  2) echo "FALHOU: a abertura não terminou em ${LIMITE} s" ;;
  3) resumo_da_queda "$OUT/logcat-abertura.txt"; echo "FALHOU: o aplicativo fechou na abertura (registro completo em $OUT/logcat-abertura.txt)" ;;
  4) resumo_da_queda "$OUT/logcat-editor.txt"; echo "FALHOU: a abertura chegou ao Teatro, mas o aplicativo fechou no editor (registro completo em $OUT/logcat-editor.txt)" ;;
esac
exit $resultado
