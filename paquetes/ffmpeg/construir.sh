#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Compila x264 y FFmpeg como bibliotecas estáticas, con la misma receta en todos los sistemas.
#
#   construir.sh <objetivo> <carpeta de instalación>
#
# Objetivos: linux, macos, windows (desde MSYS2 con el entorno de MSVC),
#            android-arm64-v8a, android-x86_64 (requieren ANDROID_NDK_ROOT)
#
# Nunca se usa --enable-nonfree: el resultado no se podría redistribuir.
set -euo pipefail

FFMPEG_ETIQUETA=n9.0.3
X264_CONFIRMACION=31e19f92f00c7003fa115047ce50978bc98c3a0d
ANDROID_API=28

objetivo=${1:?falta el objetivo}
mkdir -p "${2:?falta la carpeta de instalación}"
destino=$(cd "$2" && pwd)
trabajo=${TRABAJO:-$(mktemp -d)}
nucleos=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)
mkdir -p "$trabajo"
cd "$trabajo"

bajar() { # repositorio, referencia, carpeta
    [ -d "$3" ] && return
    mkdir -p "$3"
    git -C "$3" init -q
    git -C "$3" fetch -q --depth 1 "https://github.com/$1" "$2"
    git -C "$3" checkout -q FETCH_HEAD
}
bajar mirror/x264 "$X264_CONFIRMACION" x264
bajar FFmpeg/FFmpeg "refs/tags/$FFMPEG_ETIQUETA" ffmpeg

x264_op=(--prefix="$destino" --enable-static --enable-pic --disable-cli --disable-opencl --bit-depth=8)
ff_op=(
    --prefix="$destino" --enable-static --disable-shared --enable-pic
    --enable-gpl --enable-version3 --enable-libx264
    --disable-autodetect --disable-programs --disable-doc --disable-network --disable-debug
    --disable-avdevice --disable-avfilter
    --disable-encoders --enable-encoder=libx264,aac,pcm_s16le
    --disable-muxers --enable-muxer=mp4,mov,wav
    --pkg-config-flags=--static
)

case $objetivo in
linux) ;;
macos)
    export MACOSX_DEPLOYMENT_TARGET=${MACOSX_DEPLOYMENT_TARGET:-14.4}
    ;;
windows)
    export CC=cl
    x264_op+=(--host=x86_64-w64-mingw32 --extra-cflags=-MD)
    ff_op+=(--toolchain=msvc --arch=x86_64 --target-os=win64 --extra-cflags=-MD)
    ;;
android-*)
    abi=${objetivo#android-}
    case $abi in
    arm64-v8a) triple=aarch64-linux-android arq=aarch64 ;;
    x86_64) triple=x86_64-linux-android arq=x86_64 ;;
    *) echo "ABI desconocida: $abi" >&2; exit 2 ;;
    esac
    bin="${ANDROID_NDK_ROOT:?falta ANDROID_NDK_ROOT}/toolchains/llvm/prebuilt/linux-x86_64/bin"
    export CC="$bin/$triple$ANDROID_API-clang"
    export AR="$bin/llvm-ar" RANLIB="$bin/llvm-ranlib" STRIP="$bin/llvm-strip" NM="$bin/llvm-nm"
    x264_op+=(--host="$triple")
    ff_op+=(
        --enable-cross-compile --target-os=android --arch="$arq"
        --cc="$CC" --cxx="$CC++" --ar="$AR" --ranlib="$RANLIB" --strip="$STRIP" --nm="$NM"
        --enable-jni --enable-mediacodec --enable-encoder=h264_mediacodec
    )
    ;;
*) echo "Objetivo desconocido: $objetivo" >&2; exit 2 ;;
esac

export PKG_CONFIG_PATH="$destino/lib/pkgconfig"
export PKG_CONFIG_LIBDIR="$PKG_CONFIG_PATH"

( cd x264 && ./configure "${x264_op[@]}" && make -j"$nucleos" && make install )
( cd ffmpeg && { ./configure --pkg-config=pkg-config "${ff_op[@]}" || { tail -40 ffbuild/config.log; exit 1; }; } \
    && make -j"$nucleos" && make install )

mkdir -p "$destino/licencias"
cp x264/COPYING "$destino/licencias/x264-COPYING"
cp ffmpeg/COPYING.GPLv3 ffmpeg/COPYING.LGPLv2.1 ffmpeg/LICENSE.md "$destino/licencias/"
{
    echo "FFmpeg $FFMPEG_ETIQUETA https://github.com/FFmpeg/FFmpeg"
    echo "x264 $X264_CONFIRMACION https://code.videolan.org/videolan/x264"
    echo "Configuración de FFmpeg: ${ff_op[*]}"
} > "$destino/licencias/VERSIONES.txt"
echo "Listo: $destino"
