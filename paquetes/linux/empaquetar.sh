#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Crea el AppImage y el .deb: empaquetar.sh <compilación> <carpeta de Qt> <salida>
set -euo pipefail
raiz=$(cd "$(dirname "$0")/../.." && pwd)
compilado=$(cd "$1" && pwd)
qt=$2
mkdir -p "$3"
salida=$(cd "$3" && pwd)
version=$(sed -n 's/^project(.* VERSION \([0-9.]*\) .*/\1/p' "$raiz/CMakeLists.txt")
trabajo=$(mktemp -d)
cd "$trabajo"

DESTDIR=$trabajo/AppDir cmake --install "$compilado" --prefix /usr
licencias=AppDir/usr/share/doc/maneja-fotos-mx
mkdir -p "$licencias"
cp -r "$raiz/LICENSE" "$raiz/TERCEROS.md" "$raiz/ffmpeg/licencias" "$licencias/"

base=https://github.com/linuxdeploy
curl -fsSLO $base/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
curl -fsSLO $base/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage
chmod +x ./*.AppImage
export APPIMAGE_EXTRACT_AND_RUN=1 QMAKE=$qt/bin/qmake QML_SOURCES_PATHS=$raiz/app/qml
export EXTRA_PLATFORM_PLUGINS="libqwayland.so;libqoffscreen.so" LD_LIBRARY_PATH=$qt/lib
[ -e "$qt/plugins/platforms/libqwayland.so" ] || EXTRA_PLATFORM_PLUGINS="libqoffscreen.so"
export LDAI_OUTPUT=$salida/Maneja-Fotos-MX-$version-x86_64.AppImage
./linuxdeploy-x86_64.AppImage --appdir AppDir --plugin qt --output appimage \
    -d AppDir/usr/share/applications/mx.manejafotos.app.desktop \
    -i AppDir/usr/share/icons/hicolor/256x256/apps/mx.manejafotos.app.png

# El .deb lleva las mismas bibliotecas en /opt: ninguna distribución trae todavía este Qt.
deb=$trabajo/deb
mkdir -p "$deb/DEBIAN" "$deb/opt/maneja-fotos-mx" "$deb/usr/bin" "$deb/usr/share"
cp -a AppDir/usr/{bin,lib,plugins,qml,translations} "$deb/opt/maneja-fotos-mx/" 2>/dev/null || true
[ -x "$deb/opt/maneja-fotos-mx/bin/maneja-fotos-mx" ]
cp -a AppDir/usr/share/{applications,icons,mime} "$deb/usr/share/"
mkdir -p "$deb/usr/share/doc/maneja-fotos-mx"
cp -r "$licencias/." "$deb/usr/share/doc/maneja-fotos-mx/"
ln -s /opt/maneja-fotos-mx/bin/maneja-fotos-mx "$deb/usr/bin/maneja-fotos-mx"
cat > "$deb/DEBIAN/control" <<FIN
Package: maneja-fotos-mx
Version: $version
Architecture: amd64
Maintainer: Proyecto Maneja-Fotos-MX <noreply@github.com>
Installed-Size: $(du -sk "$deb/opt" | cut -f1)
Depends: libc6 (>= 2.35), libgl1, libegl1, libfontconfig1, libxkbcommon0, libasound2 | libasound2t64 | libpulse0
Section: video
Priority: optional
Homepage: https://github.com/chago2850-blip/Maneja-Fotos-MX
Description: Pases de diapositivas con fotos, video, música y títulos
 Crea pases con capas, movimiento y transiciones, y los exporta a MP4.
FIN
dpkg-deb --root-owner-group --build "$deb" "$salida/maneja-fotos-mx_${version}_amd64.deb"
ls -la "$salida"
