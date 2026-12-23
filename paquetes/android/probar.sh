#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Instala el APK de depuración en un emulador, corre la autoprueba y abre la app:
#   probar.sh <compilación>
set -euo pipefail
apk=$(find "$1" -name '*debug.apk' | head -1)
[ -n "$apk" ]
salida=prueba-android
mkdir -p $salida
herramientas=$ANDROID_HOME/cmdline-tools/latest/bin
export PATH=$ANDROID_HOME/platform-tools:$ANDROID_HOME/emulator:$PATH
imagen="system-images;android-34;google_apis;x86_64"

sudo chmod 666 /dev/kvm
"$herramientas/sdkmanager" "$imagen" emulator platform-tools > /dev/null
export ANDROID_AVD_HOME=$HOME/.android/avd
mkdir -p "$ANDROID_AVD_HOME"
echo no | "$herramientas/avdmanager" create avd -n prueba -k "$imagen" -d pixel_6 --force
emulator -avd prueba -no-window -no-audio -no-boot-anim -no-snapshot -gpu swiftshader_indirect -memory 4096 \
    > $salida/emulador.txt 2>&1 &
timeout 300 adb wait-for-device
timeout 300 adb shell 'while [ "$(getprop sys.boot_completed)" != 1 ]; do sleep 2; done'
adb install -r "$apk"

paquete=mx.manejafotos.app
actividad=$paquete/org.qtproject.qt.android.bindings.QtActivity
adb logcat -c
adb shell am start -n $actividad -e applicationArguments "--autoprueba"
bien=1
for _ in $(seq 100); do
    adb logcat -d > $salida/logcat.txt
    grep -q 'AUTOPRUEBA TERMINADA' $salida/logcat.txt && { bien=0; break; }
    grep -qE "Fatal signal|FATAL EXCEPTION" $salida/logcat.txt && break
    sleep 3
done
grep -E 'AUTOPRUEBA' $salida/logcat.txt || true
if [ $bien != 0 ] || ! grep -q 'TERMINADA SIN FALLAS' $salida/logcat.txt; then
    grep -E "Fatal|FATAL|DEBUG  |AndroidRuntime|$paquete|libmaneja" $salida/logcat.txt | tail -80
    exit 1
fi

adb shell am force-stop $paquete
adb logcat -c
adb shell am start -n $actividad
sleep 20
adb exec-out screencap -p > $salida/pantalla.png
adb logcat -d > $salida/logcat-app.txt
adb shell pidof $paquete || { grep -E "Fatal|FATAL|AndroidRuntime|qml|Qt" $salida/logcat-app.txt | tail -60; echo "La app se cerró sola"; exit 1; }
grep -iE 'qml|qt\.' $salida/logcat-app.txt | tail -20 || true
