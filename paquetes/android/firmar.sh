#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Alinea y firma el APK: firmar.sh <compilación> <build-tools> <salida> <abi>
#
# Con las variables LLAVE (almacén en base64) y CLAVE usa la llave del proyecto.
# Sin ellas crea una llave desechable: el APK se instala, pero no podrá
# actualizar a otro firmado con una llave distinta.
set -euo pipefail
raiz=$(cd "$(dirname "$0")/../.." && pwd)
version=$(sed -n 's/^project(.* VERSION \([0-9.]*\) .*/\1/p' "$raiz/CMakeLists.txt")
apk=$(find "$1" -name '*release-unsigned.apk' | head -1)
[ -n "$apk" ]
mkdir -p "$3"
llave=$(mktemp -d)/llave.p12
if [ -n "${LLAVE:-}" ]; then
    printf %s "$LLAVE" | base64 -d > "$llave"
    sufijo=
else
    CLAVE=$(head -c 24 /dev/urandom | base64 | tr -d '/+=')
    keytool -genkeypair -keystore "$llave" -storetype PKCS12 -storepass "$CLAVE" -alias mfmx \
        -keyalg RSA -keysize 3072 -validity 10000 -dname "CN=Maneja-Fotos-MX prueba"
    sufijo=-prueba
fi
export CLAVE
salida=$3/Maneja-Fotos-MX-$version-android-$4$sufijo.apk
"$2/zipalign" -f -P 16 4 "$apk" "$salida"
"$2/apksigner" sign --ks "$llave" --ks-pass env:CLAVE "$salida"
"$2/apksigner" verify --verbose "$salida"
rm -f "$llave" "$salida.idsig"
