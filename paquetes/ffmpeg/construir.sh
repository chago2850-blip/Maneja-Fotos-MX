#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Compila LibRaw (fotos RAW), x264, dav1d (lee AV1 y AVIF), SVT-AV1 (escribe AV1) y FFmpeg como bibliotecas estáticas, con la misma receta en todos los sistemas.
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
DAV1D_ETIQUETA=1.5.5
SVT_ETIQUETA=v4.3.0
LIBRAW_ETIQUETA=0.22.3
NVIDIA_ETIQUETA=n13.0.19.0
ANDROID_API=28

objetivo=${1:?falta el objetivo}
aqui=$(cd "$(dirname "$0")" && pwd)
mkdir -p "${2:?falta la carpeta de instalación}"
destino=$(cd "$2" && pwd)
trabajo=${TRABAJO:-$(mktemp -d)}
nucleos=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)
mkdir -p "$trabajo"
cd "$trabajo"

bajar() { # repositorio de GitHub o dirección completa, referencia, carpeta
    local de=$1
    [[ $de == https://* ]] || de=https://github.com/$de
    [ -d "$3" ] && return
    mkdir -p "$3"
    git -C "$3" init -q
    git -C "$3" fetch -q --depth 1 "$de" "$2"
    git -C "$3" checkout -q FETCH_HEAD
}
bajar mirror/x264 "$X264_CONFIRMACION" x264
bajar videolan/dav1d "refs/tags/$DAV1D_ETIQUETA" dav1d
bajar https://gitlab.com/AOMediaCodec/SVT-AV1.git "refs/tags/$SVT_ETIQUETA" svt
bajar LibRaw/LibRaw "refs/tags/$LIBRAW_ETIQUETA" libraw
bajar FFmpeg/FFmpeg "refs/tags/$FFMPEG_ETIQUETA" ffmpeg

x264_op=(--prefix="$destino" --enable-static --enable-pic --disable-cli --disable-opencl --bit-depth=8)
dav1d_op=(--prefix="$destino" --libdir=lib --buildtype=release --default-library=static
    -Denable_tools=false -Denable_tests=false -Dlogging=false)
cmake_op=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$destino")
svt_op=(-DBUILD_SHARED_LIBS=OFF -DBUILD_APPS=OFF -DBUILD_TESTING=OFF -DSVT_AV1_LTO=OFF
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_INSTALL_LIBDIR=lib)
ff_op=(
    --prefix="$destino" --enable-static --disable-shared --enable-pic
    --enable-gpl --enable-version3 --enable-libx264 --enable-libdav1d --enable-libsvtav1
    --disable-autodetect --disable-programs --disable-doc --disable-network --disable-debug
    --disable-avdevice --disable-avfilter
    --disable-encoders --enable-encoder=libx264,libsvtav1,mpeg2video,aac,ac3,pcm_s16le
    --disable-muxers --enable-muxer=mp4,mov,wav,mpegts,mpeg2dvd
    --pkg-config-flags=--static
)

case $objetivo in
linux) nvidia=1 ;;
macos)
    export MACOSX_DEPLOYMENT_TARGET=${MACOSX_DEPLOYMENT_TARGET:-14.4}
    ff_op+=(--enable-videotoolbox --enable-encoder=h264_videotoolbox)
    ;;
windows)
    export CC=cl
    cmake_op+=(-DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl -DCMAKE_INSTALL_PREFIX="$(cygpath -m "$destino")")
    x264_op+=(--host=x86_64-w64-mingw32 --extra-cflags=-MD)
    ff_op+=(--toolchain=msvc --arch=x86_64 --target-os=win64 --extra-cflags=-MD)
    ff_op+=(--enable-d3d11va --enable-mediafoundation --enable-encoder=h264_mf)
    nvidia=1
    ;;
android-*)
    abi=${objetivo#android-}
    case $abi in
    arm64-v8a) triple=aarch64-linux-android arq=aarch64 ;;
    x86_64) triple=x86_64-linux-android arq=x86_64 ;;
    *) echo "ABI desconocida: $abi" >&2; exit 2 ;;
    esac
    bin="${ANDROID_NDK_ROOT:?falta ANDROID_NDK_ROOT}/toolchains/llvm/prebuilt/linux-x86_64/bin"
    export PATH="$bin:$PATH" # SVT-AV1 busca llvm-ar ahí
    export CC="$bin/$triple$ANDROID_API-clang"
    export AR="$bin/llvm-ar" RANLIB="$bin/llvm-ranlib" STRIP="$bin/llvm-strip" NM="$bin/llvm-nm"
    x264_op+=(--host="$triple")
    cmake_op+=(-DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_ROOT/build/cmake/android.toolchain.cmake"
        -DANDROID_ABI="$abi" -DANDROID_PLATFORM="android-$ANDROID_API")
    ff_op+=(
        --enable-cross-compile --target-os=android --arch="$arq"
        --cc="$CC" --cxx="$CC++" --ar="$AR" --ranlib="$RANLIB" --strip="$STRIP" --nm="$NM"
        --enable-jni --enable-mediacodec --enable-encoder=h264_mediacodec
    )
    cat > cruzado.ini <<FIN
[binaries]
c = '$CC'
ar = '$AR'
strip = '$STRIP'
[host_machine]
system = 'android'
cpu_family = '$arq'
cpu = '$arq'
endian = 'little'
FIN
    dav1d_op+=(--cross-file "$trabajo/cruzado.ini")
    ;;
*) echo "Objetivo desconocido: $objetivo" >&2; exit 2 ;;
esac

export PKG_CONFIG_PATH="$destino/lib/pkgconfig"
export PKG_CONFIG_LIBDIR="$PKG_CONFIG_PATH"

# Solo cabeceras (MIT): el controlador de NVIDIA se busca al exportar y la app funciona igual sin él.
if [ -n "${nvidia:-}" ]; then
    bajar FFmpeg/nv-codec-headers "refs/tags/$NVIDIA_ETIQUETA" nvidia
    make -C nvidia PREFIX="$destino" install
    ff_op+=(--enable-ffnvcodec --enable-nvenc --enable-encoder=h264_nvenc)
fi

( cd dav1d && meson setup construido "${dav1d_op[@]}" && ninja -C construido install )
if [ "$objetivo" = windows ]; then
    cp "$destino/lib/libdav1d.a" "$destino/lib/dav1d.lib"
fi
fuente_raw=$trabajo/libraw
[ "$objetivo" = windows ] && { aqui=$(cygpath -m "$aqui"); fuente_raw=$(cygpath -m "$fuente_raw"); }
cmake -S "$aqui/libraw" -B libraw-construido "${cmake_op[@]}" -DFUENTE="$fuente_raw"
cmake --build libraw-construido --target install
cmake -S svt -B svt/construido "${cmake_op[@]}" "${svt_op[@]}"
cmake --build svt/construido --target install
# Al ligar estático, su -UEB_DLL llega también al enlazador de Windows, que no lo entiende.
grep -v '^Cflags.private' "$destino/lib/pkgconfig/SvtAv1Enc.pc" > svt/limpio.pc
cp svt/limpio.pc "$destino/lib/pkgconfig/SvtAv1Enc.pc"
( cd x264 && ./configure "${x264_op[@]}" && make -j"$nucleos" && make install )
( cd ffmpeg && { ./configure --pkg-config=pkg-config "${ff_op[@]}" || { tail -40 ffbuild/config.log; exit 1; }; } \
    && make -j"$nucleos" && make install )

mkdir -p "$destino/licencias"
cp x264/COPYING "$destino/licencias/x264-COPYING"
cp dav1d/COPYING "$destino/licencias/dav1d-COPYING"
cp libraw/COPYRIGHT "$destino/licencias/LibRaw-COPYRIGHT"
cp libraw/LICENSE.LGPL "$destino/licencias/LibRaw-LICENSE.LGPL"
cp svt/LICENSE.md "$destino/licencias/SVT-AV1-LICENSE.md"
cp svt/PATENTS.md "$destino/licencias/SVT-AV1-PATENTS.md"
cp ffmpeg/COPYING.GPLv3 ffmpeg/COPYING.LGPLv2.1 ffmpeg/LICENSE.md "$destino/licencias/"
{
    echo "FFmpeg $FFMPEG_ETIQUETA https://github.com/FFmpeg/FFmpeg"
    echo "x264 $X264_CONFIRMACION https://code.videolan.org/videolan/x264"
    echo "dav1d $DAV1D_ETIQUETA https://code.videolan.org/videolan/dav1d"
    echo "LibRaw $LIBRAW_ETIQUETA https://github.com/LibRaw/LibRaw"
    echo "SVT-AV1 $SVT_ETIQUETA https://gitlab.com/AOMediaCodec/SVT-AV1"
    echo "Configuración de FFmpeg: ${ff_op[*]}"
} > "$destino/licencias/VERSIONES.txt"
echo "Listo: $destino"
