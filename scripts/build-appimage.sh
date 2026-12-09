#!/usr/bin/env bash
# Gera dist/FlipPad-x86_64.AppImage: UM arquivo que já traz Qt, QML, fontes e bibliotecas.
# Requisitos de QUEM GERA (nunca de quem usa): Ubuntu/Debian com Qt 6 (dev), cmake, ninja, wget, squashfs-tools.
# Compatibilidade: o AppImage roda em sistemas com glibc >= à de quem o gerou (Ubuntu 24.04 = glibc 2.39).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIST="$ROOT/dist"; APPDIR="$DIST/FlipPad.AppDir"; BUILD="$ROOT/build-appimage"; ARCH="${ARCH:-x86_64}"
QT_PLUGINS="$(qmake6 -query QT_INSTALL_PLUGINS)"; QT_QML="$(qmake6 -query QT_INSTALL_QML)"
TOOL="$DIST/tools/appimagetool"

mkdir -p "$DIST/tools"
RUNTIME="$DIST/tools/runtime-$ARCH"
if [ ! -s "$RUNTIME" ]; then
    wget -q "https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-$ARCH" -O "$RUNTIME"
fi
if [ ! -x "$TOOL" ]; then
    wget -q "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-$ARCH.AppImage" -O "$TOOL"
    chmod +x "$TOOL"
fi

cmake -S "$ROOT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DFLIPPAD_BUILD_TESTS=OFF -DFLIPPAD_BUILD_TOOLS=OFF
cmake --build "$BUILD" --target flippad

rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/lib" "$APPDIR/usr/plugins" "$APPDIR/usr/qml" "$APPDIR/usr/share/fonts" \
         "$APPDIR/usr/share/applications" "$APPDIR/usr/share/icons/hicolor/256x256/apps" "$APPDIR/usr/share/doc"
install -m755 "$BUILD/src/app/flippad" "$APPDIR/usr/bin/flippad"
strip --strip-unneeded "$APPDIR/usr/bin/flippad" || true

# --- plugins do Qt: janela real (xcb), modos sem tela (offscreen/minimal, usados nos testes), imagens, teclado
mkdir -p "$APPDIR/usr/plugins/platforms" "$APPDIR/usr/plugins/imageformats"
for p in libqxcb.so libqoffscreen.so libqminimal.so; do cp -a "$QT_PLUGINS/platforms/$p" "$APPDIR/usr/plugins/platforms/"; done
cp -a "$QT_PLUGINS/xcbglintegrations" "$APPDIR/usr/plugins/"
for p in libqgif.so libqjpeg.so libqico.so; do cp -a "$QT_PLUGINS/imageformats/$p" "$APPDIR/usr/plugins/imageformats/"; done
# V.3 fase 7: TIFF, WebP (e HEIC/TGA, se houver) para importar imagens; Qt Multimedia (tocar, gravar, decodificar áudio)
for p in libqtiff.so libqwebp.so libqtga.so libqheif.so libkimg_heif.so; do
    [ -e "$QT_PLUGINS/imageformats/$p" ] && cp -a "$QT_PLUGINS/imageformats/$p" "$APPDIR/usr/plugins/imageformats/"
done
[ -d "$QT_PLUGINS/multimedia" ] && cp -a "$QT_PLUGINS/multimedia" "$APPDIR/usr/plugins/"
cp -a "$QT_PLUGINS/platforminputcontexts" "$APPDIR/usr/plugins/"
# --- módulos QML usados pela interface (QtQuick, Window, Layouts, Shapes, QtQml)
cp -a "$QT_QML/QtQml" "$QT_QML/QtQuick" "$APPDIR/usr/qml/"
[ -d "$QT_QML/Qt/labs/folderlistmodel" ] && mkdir -p "$APPDIR/usr/qml/Qt/labs" && cp -a "$QT_QML/Qt/labs/folderlistmodel" "$APPDIR/usr/qml/Qt/labs/" # seletor de arquivos do Qt Quick
find "$APPDIR/usr/qml" -name '*.qmltypes' -delete

# --- bibliotecas: tudo o que os binários precisam, EXCETO o que tem de vir do sistema (glibc, drivers de vídeo)
EXCLUDE='^(ld-linux.*|libc|libm|libdl|libpthread|librt|libutil|libresolv|libnsl|libanl|libmvec|libstdc\+\+|libgcc_s|libGL|libGLX|libGLdispatch|libEGL|libOpenGL|libGLESv2|libGLESv1_CM|libdrm|libgbm|libvulkan|libglapi|libudev|libxcb-dri2|libxcb-dri3|libxcb-present|libnvidia.*|libcuda.*)\.so'
mapfile -t BINARIES < <(find "$APPDIR/usr" -type f \( -name '*.so' -o -name '*.so.*' -o -name flippad \))
for f in "${BINARIES[@]}"; do ldd "$f" 2>/dev/null | awk '/=> \//{print $3}'; done | sort -u | while read -r lib; do
    base="$(basename "$lib")"
    [[ "$base" =~ $EXCLUDE ]] && continue
    [ -e "$APPDIR/usr/lib/$base" ] || cp -L "$lib" "$APPDIR/usr/lib/$base"
done
find "$APPDIR/usr/lib" -type f -name '*.so*' -exec strip --strip-unneeded {} + 2>/dev/null || true

# --- reserva: camada neutra de OpenGL/EGL (libglvnd). O AppRun só a usa se o sistema NÃO tiver essas
# bibliotecas (ex.: Linux sem driver de vídeo instalado); onde existirem, vale sempre a do sistema.
mkdir -p "$APPDIR/usr/lib-fallback"
for L in libEGL.so.1 libGLX.so.0 libOpenGL.so.0 libGL.so.1 libGLdispatch.so.0; do
    src="$(ldconfig -p | awk -v l="$L" '$1==l && !f {print $NF; f=1}')"
    [ -n "$src" ] && cp -L "$src" "$APPDIR/usr/lib-fallback/$L"
done

# --- fontes (o aplicativo não depende das fontes do sistema), dados de teclado e licenças
cp /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf /usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf "$APPDIR/usr/share/fonts/"
mkdir -p "$APPDIR/usr/share/doc/fonts-dejavu-core"; cp /usr/share/doc/fonts-dejavu-core/copyright "$APPDIR/usr/share/doc/fonts-dejavu-core/" 2>/dev/null || true
# FFmpeg (V.3 fase 8): as bibliotecas vêm pelo ldd acima; as licenças delas (e das dependências, como x264/x265) junto
for d in /usr/share/doc/libavcodec* /usr/share/doc/libavformat* /usr/share/doc/libx264* /usr/share/doc/libx265*; do
    [ -f "$d/copyright" ] && mkdir -p "$APPDIR/usr/share/doc/$(basename "$d")" && cp "$d/copyright" "$APPDIR/usr/share/doc/$(basename "$d")/"
done
[ -d /usr/share/X11/xkb ] && mkdir -p "$APPDIR/usr/share/X11" && cp -aL /usr/share/X11/xkb "$APPDIR/usr/share/X11/" || true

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
CACHE="${XDG_CACHE_HOME:-${HOME:-/tmp}/.cache}/flippad"; mkdir -p "$CACHE" 2>/dev/null || CACHE="${TMPDIR:-/tmp}"
cat > "$CACHE/fonts.conf" <<EOT
<?xml version="1.0"?><!DOCTYPE fontconfig SYSTEM "fonts.dtd">
<fontconfig><dir>$HERE/usr/share/fonts</dir><dir>/usr/share/fonts</dir><dir>/usr/local/share/fonts</dir>
<cachedir>$CACHE/fc-cache</cachedir></fontconfig>
EOT
export FONTCONFIG_FILE="$CACHE/fonts.conf"
exec "$HERE/usr/bin/flippad" "$@"
EOF
chmod +x "$APPDIR/AppRun"
cat > "$APPDIR/flippad.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=FlipPad 3D
Comment=Animação quadro a quadro
Exec=flippad
Icon=flippad
Categories=Graphics;2DGraphics;
Terminal=false
EOF
cp "$APPDIR/flippad.desktop" "$APPDIR/usr/share/applications/"
# ícones da marca (gerados de branding/ pela ferramenta flippad_marca): todos os tamanhos do tema hicolor
cp -r "$ROOT/branding/gerado/linux/hicolor/." "$APPDIR/usr/share/icons/hicolor/"
cp "$ROOT/branding/gerado/linux/hicolor/256x256/apps/flippad.png" "$APPDIR/flippad.png"
ln -sf flippad.png "$APPDIR/.DirIcon"

rm -f "$DIST/FlipPad-$ARCH.AppImage"
ARCH="$ARCH" "$TOOL" --appimage-extract-and-run --no-appstream --runtime-file "$RUNTIME" "$APPDIR" "$DIST/FlipPad-$ARCH.AppImage" 2>&1 | tail -3
ls -la "$DIST/FlipPad-$ARCH.AppImage"
