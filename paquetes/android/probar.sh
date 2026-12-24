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
bien=1
# Recién encendido, Android puede cerrar la app antes de que empiece; eso se repite, una falla de la prueba no.
for intento in 1 2 3; do
    adb logcat -c
    adb shell am start -n $actividad -e applicationArguments "--autoprueba"
    for _ in $(seq 200); do
        sleep 3
        adb logcat -d > $salida/logcat.txt
        # Otras apps del emulador también se cierran solas; solo cuenta la nuestra.
        pid=$(sed -nE "s/.*Start proc ([0-9]+):$paquete\/.*/\1/p" $salida/logcat.txt | tail -1)
        grep -q 'AUTOPRUEBA TERMINADA' $salida/logcat.txt && { bien=0; break; }
        [ -n "$pid" ] && grep -qE "Fatal signal.* pid $pid |System.exit called|Process: $paquete," $salida/logcat.txt && break
    done
    grep -q AUTOPRUEBA $salida/logcat.txt && break
    echo "Intento $intento: la app se cerró antes de empezar"
    grep -E "ActivityTaskManager|ActivityManager|onfig" $salida/logcat.txt | grep -iE "$paquete|config" | cut -c1-300 | tail -15 || true
    adb shell am force-stop $paquete
    sleep 15
done
grep -E 'AUTOPRUEBA' $salida/logcat.txt || true
if [ $bien != 0 ] || ! grep -q 'TERMINADA SIN FALLAS' $salida/logcat.txt; then
    awk -v pid="$pid" '$3 == pid && $5 != "D"' $salida/logcat.txt | grep -v AUTOPRUEBA | cut -c1-400 | tail -80
    grep -E " F DEBUG |AndroidRuntime" $salida/logcat.txt | tail -60 || true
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
