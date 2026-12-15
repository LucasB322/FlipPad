#!/usr/bin/env bash
# Abre o FlipPad num Android (emulador do workflow "Android (emulador)" ou um aparelho ligado por USB) e confere a
# ABERTURA de verdade: espera, no logcat, o registro da abertura ("flippad.startup") chegar ao Teatro. Sai com 0 se
# chegou, 1 se a interface não montou (o erro aparece no registro), 2 se o tempo acabou e 3 se o aplicativo fechou.
# Guarda em ./abertura-android/: logcat completo, só as linhas da abertura e capturas de tela.
#   uso: scripts/android-emulador-abertura.sh FlipPad.apk [segundos=180]
set -u
APK="${1:?informe o APK}"
LIMITE="${2:-180}"
PACOTE="org.qtproject.example.flippad"
ATIVIDADE="$PACOTE/org.qtproject.qt.android.bindings.QtActivity"
OUT="abertura-android"
mkdir -p "$OUT"

adb wait-for-device
adb shell getprop ro.build.version.release | sed 's/^/Android /'
adb shell getprop ro.product.cpu.abi | sed 's/^/ABI: /'
adb install -r "$APK" || { echo "não instalou"; exit 3; }
adb logcat -c
adb shell am start -W -n "$ATIVIDADE" | sed 's/^/am: /'

captura() { adb exec-out screencap -p > "$OUT/$1.png" 2>/dev/null || true; }
resultado=2
inicio=$(date +%s)
proximaCaptura=5
while true; do
  agora=$(( $(date +%s) - inicio ))
  # as linhas do registro da abertura têm o marcador "[abertura]" (a etiqueta do logcat é a categoria flippad.startup)
  adb logcat -d 2>/dev/null | grep -F "[abertura]" > "$OUT/abertura.txt" || true
  if grep -q "abertura concluída" "$OUT/abertura.txt"; then resultado=0; break; fi
  if grep -q "ERRO: a interface não montou" "$OUT/abertura.txt"; then resultado=1; break; fi
  if ! adb shell pidof "$PACOTE" > /dev/null 2>&1 && [ "$agora" -gt 8 ]; then resultado=3; break; fi
  if [ "$agora" -ge "$proximaCaptura" ]; then captura "abertura-${agora}s"; proximaCaptura=$(( proximaCaptura + 10 )); fi
  if [ "$agora" -ge "$LIMITE" ]; then resultado=2; break; fi
  sleep 1
done
sleep 2
captura "final"
adb logcat -d > "$OUT/logcat-completo.txt" 2>/dev/null || true
echo "===== registro da abertura (logcat, [abertura]) ====="
cat "$OUT/abertura.txt"
case $resultado in
  0) echo "OK: a abertura chegou ao Teatro" ;;
  1) echo "FALHOU: a interface não montou (veja o erro do QML acima)" ;;
  2) echo "FALHOU: a abertura não terminou em ${LIMITE} s" ;;
  3) echo "FALHOU: o aplicativo fechou (veja $OUT/logcat-completo.txt)"; grep -iE "FATAL|crash|signal|libflippad" "$OUT/logcat-completo.txt" | head -n 40 ;;
esac
exit $resultado
