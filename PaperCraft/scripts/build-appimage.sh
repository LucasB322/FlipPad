#!/usr/bin/env bash
# Gera dist/FlipPad-PaperCraft-x86_64.AppImage: UM arquivo com a versão PaperCraft, o Qt, o QML, as fontes e as bibliotecas.
# É o mesmo caminho do scripts/build-appimage.sh do projeto (que continua gerando a versão atual, sem mudança), com o
# executável, a pasta e o nome desta versão.
# Requisitos de QUEM GERA (nunca de quem usa): Ubuntu/Debian com Qt 6 (dev), cmake, ninja, wget, squashfs-tools.
# O AppImage roda em sistemas com glibc igual ou mais nova que a de quem o gerou.
#   uso: bash PaperCraft/scripts/build-appimage.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DIST="$ROOT/dist"; APPDIR="$DIST/PaperCraft.AppDir"; BUILD="$ROOT/build-papercraft-appimage"; ARCH="${ARCH:-x86_64}"
SAIDA="$DIST/FlipPad-PaperCraft-$ARCH.AppImage"
QT_PLUGINS="$(qmake6 -query QT_INSTALL_PLUGINS)"; QT_QML="$(qmake6 -query QT_INSTALL_QML)"
TOOL="$DIST/tools/appimagetool"; RUNTIME="$DIST/tools/runtime-$ARCH"

mkdir -p "$DIST/tools"
[ -s "$RUNTIME" ] || wget -q "https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-$ARCH" -O "$RUNTIME"
if [ ! -x "$TOOL" ]; then
    wget -q "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-$ARCH.AppImage" -O "$TOOL"
    chmod +x "$TOOL"
fi

cmake -S "$ROOT/PaperCraft" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DPAPERCRAFT_BUILD_TESTS=OFF -DPAPERCRAFT_BUILD_TOOLS=OFF
cmake --build "$BUILD" --target flippad_papercraft

rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/lib" "$APPDIR/usr/plugins/platforms" "$APPDIR/usr/plugins/imageformats" "$APPDIR/usr/qml" \
         "$APPDIR/usr/share/fonts" "$APPDIR/usr/share/applications" "$APPDIR/usr/share/icons/hicolor" "$APPDIR/usr/share/doc"
install -m755 "$BUILD/flippad_papercraft" "$APPDIR/usr/bin/flippad_papercraft"
strip --strip-unneeded "$APPDIR/usr/bin/flippad_papercraft" || true

# --- plugins do Qt: janela real (xcb), modos sem tela (testes), imagens, áudio, teclado
for p in libqxcb.so libqoffscreen.so libqminimal.so; do cp -a "$QT_PLUGINS/platforms/$p" "$APPDIR/usr/plugins/platforms/"; done
cp -a "$QT_PLUGINS/xcbglintegrations" "$APPDIR/usr/plugins/"
for p in libqgif.so libqjpeg.so libqico.so libqtiff.so libqwebp.so libqtga.so libqheif.so libkimg_heif.so; do
    if [ -e "$QT_PLUGINS/imageformats/$p" ]; then cp -a "$QT_PLUGINS/imageformats/$p" "$APPDIR/usr/plugins/imageformats/"; fi
done
if [ -d "$QT_PLUGINS/multimedia" ]; then cp -a "$QT_PLUGINS/multimedia" "$APPDIR/usr/plugins/"; fi
cp -a "$QT_PLUGINS/platforminputcontexts" "$APPDIR/usr/plugins/"
# --- módulos QML usados pela interface
cp -a "$QT_QML/QtQml" "$QT_QML/QtQuick" "$APPDIR/usr/qml/"
if [ -d "$QT_QML/Qt/labs/folderlistmodel" ]; then # seletor de arquivos do Qt Quick
    mkdir -p "$APPDIR/usr/qml/Qt/labs"
    cp -a "$QT_QML/Qt/labs/folderlistmodel" "$APPDIR/usr/qml/Qt/labs/"
fi
find "$APPDIR/usr/qml" -name '*.qmltypes' -delete

# --- bibliotecas: tudo o que os binários precisam, EXCETO o que tem de vir do sistema (glibc, drivers de vídeo)
EXCLUDE='^(ld-linux.*|libc|libm|libdl|libpthread|librt|libutil|libresolv|libnsl|libanl|libmvec|libstdc\+\+|libgcc_s|libGL|libGLX|libGLdispatch|libEGL|libOpenGL|libGLESv2|libGLESv1_CM|libdrm|libgbm|libvulkan|libglapi|libudev|libxcb-dri2|libxcb-dri3|libxcb-present|libnvidia.*|libcuda.*)\.so'
mapfile -t BINARIES < <(find "$APPDIR/usr" -type f \( -name '*.so' -o -name '*.so.*' -o -name flippad_papercraft \))
for f in "${BINARIES[@]}"; do ldd "$f" 2>/dev/null | awk '/=> \//{print $3}'; done | sort -u | while read -r lib; do
    base="$(basename "$lib")"
    [[ "$base" =~ $EXCLUDE ]] && continue
    [ -e "$APPDIR/usr/lib/$base" ] || cp -L "$lib" "$APPDIR/usr/lib/$base"
done
find "$APPDIR/usr/lib" -type f -name '*.so*' -exec strip --strip-unneeded {} + 2>/dev/null || true

# --- reserva: camada neutra de OpenGL/EGL (libglvnd). O AppRun só a usa se o sistema NÃO tiver essas bibliotecas.
mkdir -p "$APPDIR/usr/lib-fallback"
for L in libEGL.so.1 libGLX.so.0 libOpenGL.so.0 libGL.so.1 libGLdispatch.so.0; do
    src="$(ldconfig -p | awk -v l="$L" '$1==l && !f {print $NF; f=1}')"
    if [ -n "$src" ]; then cp -L "$src" "$APPDIR/usr/lib-fallback/$L"; fi
done

# --- fontes (o aplicativo não depende das fontes do sistema), dados de teclado e licenças
cp /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf /usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf "$APPDIR/usr/share/fonts/"
for d in /usr/share/doc/fonts-dejavu-core /usr/share/doc/libavcodec* /usr/share/doc/libavformat* /usr/share/doc/libx264* /usr/share/doc/libx265*; do
    if [ -f "$d/copyright" ]; then
        mkdir -p "$APPDIR/usr/share/doc/$(basename "$d")"
        cp "$d/copyright" "$APPDIR/usr/share/doc/$(basename "$d")/"
    fi
done
if [ -d /usr/share/X11/xkb ]; then mkdir -p "$APPDIR/usr/share/X11"; cp -aL /usr/share/X11/xkb "$APPDIR/usr/share/X11/"; fi

# --- qt.conf (caminhos relativos ao executável), AppRun, atalho e ícone
cat > "$APPDIR/usr/bin/qt.conf" <<'EOF'
[Paths]
Prefix = ..
Plugins = plugins
QmlImports = qml
Qml2Imports = qml
Libraries = lib
EOF
cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
# OpenGL/EGL vêm do sistema (driver de vídeo). Só se faltarem usamos as cópias de reserva embutidas.
have_lib() { for d in /usr/lib/"$(uname -m)"-linux-gnu /usr/lib64 /usr/lib /lib/"$(uname -m)"-linux-gnu /lib64; do [ -e "$d/$1" ] && return 0; done; return 1; }
for L in libEGL.so.1 libGLX.so.0 libOpenGL.so.0 libGL.so.1 libGLdispatch.so.0; do
    have_lib "$L" || { export LD_LIBRARY_PATH="$HERE/usr/lib-fallback:$LD_LIBRARY_PATH"; break; }
done
export QT_PLUGIN_PATH="$HERE/usr/plugins"
export QML_IMPORT_PATH="$HERE/usr/qml" QML2_IMPORT_PATH="$HERE/usr/qml"
[ -d /usr/share/X11/xkb ] || export XKB_CONFIG_ROOT="$HERE/usr/share/X11/xkb"
# fontes embutidas + fontes do sistema, com cache próprio (não depende de nada instalado)
CACHE="${XDG_CACHE_HOME:-${HOME:-/tmp}/.cache}/flippad-papercraft"; mkdir -p "$CACHE" 2>/dev/null || CACHE="${TMPDIR:-/tmp}"
cat > "$CACHE/fonts.conf" <<EOT
<?xml version="1.0"?><!DOCTYPE fontconfig SYSTEM "fonts.dtd">
<fontconfig><dir>$HERE/usr/share/fonts</dir><dir>/usr/share/fonts</dir><dir>/usr/local/share/fonts</dir>
<!-- sem as regras do sistema, uma fonte qualquer (até com serifa) viraria a padrão: na falta da pedida, a embutida -->
<match target="pattern"><edit name="family" mode="append_last"><string>DejaVu Sans</string></edit></match>
<cachedir>$CACHE/fc-cache</cachedir></fontconfig>
EOT
export FONTCONFIG_FILE="$CACHE/fonts.conf"
exec "$HERE/usr/bin/flippad_papercraft" "$@"
EOF
chmod +x "$APPDIR/AppRun"
cat > "$APPDIR/flippad-papercraft.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=FlipPad
Comment=Animação quadro a quadro
Exec=flippad_papercraft
Icon=flippad
Categories=Graphics;2DGraphics;
Terminal=false
EOF
cp "$APPDIR/flippad-papercraft.desktop" "$APPDIR/usr/share/applications/"
cp -r "$ROOT/branding/gerado/linux/hicolor/." "$APPDIR/usr/share/icons/hicolor/"
cp "$ROOT/branding/gerado/linux/hicolor/256x256/apps/flippad.png" "$APPDIR/flippad.png"
ln -sf flippad.png "$APPDIR/.DirIcon"

rm -f "$SAIDA"
ARCH="$ARCH" "$TOOL" --appimage-extract-and-run --no-appstream --runtime-file "$RUNTIME" "$APPDIR" "$SAIDA" 2>&1 | tail -3
ls -la "$SAIDA"
