#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Crea el .dmg: empaquetar.sh <compilación> <carpeta de Qt> <salida> <arquitectura>
set -euo pipefail
raiz=$(cd "$(dirname "$0")/../.." && pwd)
version=$(sed -n 's/^project(.* VERSION \([0-9.]*\) .*/\1/p' "$raiz/CMakeLists.txt")
mkdir -p "$3"
carpeta=$(mktemp -d)
app=$carpeta/Maneja-Fotos-MX.app
cp -R "$1/app/Maneja-Fotos-MX.app" "$app"
"$2/bin/macdeployqt" "$app" -qmldir="$raiz/app/qml" -verbose=1
mkdir -p "$app/Contents/Resources/licencias"
cp -R "$raiz/LICENSE" "$raiz/TERCEROS.md" "$raiz/ffmpeg/licencias/." "$app/Contents/Resources/licencias/"
# Firma local, sin cuenta de Apple: Apple Silicon no ejecuta nada que no esté firmado.
codesign --force --deep --sign - "$app"
ln -s /Applications "$carpeta/Aplicaciones"
hdiutil create -volname "Maneja-Fotos-MX" -srcfolder "$carpeta" -ov -format UDZO \
    "$3/Maneja-Fotos-MX-$version-$4.dmg"
