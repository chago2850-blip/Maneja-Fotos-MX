# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.24)
project(ManejaFotosMX VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(MFMX_FFMPEG "" CACHE PATH "Carpeta creada por paquetes/ffmpeg/construir.sh")
option(MFMX_PRUEBAS "Compilar las pruebas" ON)

find_package(Qt6 6.9 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 QuickDialogs2 Svg ShaderTools)
foreach(m CorePrivate GuiPrivate)
    find_package(Qt6 COMPONENTS ${m} QUIET) # Qt 6.10 o posterior los separa; antes venían incluidos
endforeach()
qt_standard_project_setup(REQUIRES 6.9)

if(MSVC)
    add_compile_options(/utf-8 /W3 /permissive-)
else()
    add_compile_options(-Wall -Wextra)
endif()

# ---------------------------------------------------------------- FFmpeg
if(NOT EXISTS "${MFMX_FFMPEG}/include/libavcodec/avcodec.h")
    message(FATAL_ERROR "Falta FFmpeg. Ejecuta paquetes/ffmpeg/construir.sh <objetivo> <carpeta> "
                        "y configura con -DMFMX_FFMPEG=<carpeta>.")
endif()
add_library(ffmpeg INTERFACE)
target_include_directories(ffmpeg SYSTEM INTERFACE "${MFMX_FFMPEG}/include")
foreach(l avformat avcodec swscale swresample avutil x264 dav1d SvtAv1Enc raw)
    # Las rutas de búsqueda de Android excluyen todo lo ajeno al NDK, de ahí NO_CMAKE_FIND_ROOT_PATH.
    find_library(LIB_${l} NAMES ${l} lib${l}.a lib${l} PATHS "${MFMX_FFMPEG}/lib"
                 NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
    target_link_libraries(ffmpeg INTERFACE "${LIB_${l}}")
endforeach()
if(WIN32)
    target_link_libraries(ffmpeg INTERFACE bcrypt ole32 user32 secur32 ws2_32 mfuuid strmiids dxguid)
elseif(APPLE)
    target_link_libraries(ffmpeg INTERFACE "-framework VideoToolbox" "-framework CoreMedia" "-framework CoreVideo"
                          "-framework CoreFoundation" "-framework CoreServices")
elseif(ANDROID)
    # -Bsymbolic: el ensamblador de FFmpeg y x264 usa direcciones relativas dentro de la biblioteca.
    target_link_libraries(ffmpeg INTERFACE mediandk android log m -Wl,-Bsymbolic)
else()
    target_link_libraries(ffmpeg INTERFACE m pthread dl)
endif()

# ---------------------------------------------------------------- Motor
qt_add_library(motor STATIC
    nucleo/letras.cpp nucleo/plantillas.cpp nucleo/titulos.cpp nucleo/plantillas.h
    nucleo/proyecto.cpp nucleo/proyecto.h
    nucleo/archivo.cpp nucleo/archivo.h
    nucleo/zip.cpp nucleo/zip.h
    medios/ff.h
    medios/lectores.cpp medios/lectores.h
    medios/estirador.cpp medios/estirador.h
    medios/disco.cpp medios/disco.h
    medios/imagendisco.cpp medios/imagendisco.h
    medios/rango.cpp medios/rango.h
    medios/ritmo.cpp medios/ritmo.h
    medios/sonidos.cpp medios/sonidos.h
    medios/mezclador.cpp medios/mezclador.h
    medios/codificador.cpp medios/codificador.h
    render/almacen.cpp render/almacen.h
    render/iconos.cpp render/iconos.h
    render/paseweb.cpp render/paseweb.h
    render/compositor.cpp render/compositor.h
    render/exportador.cpp render/exportador.h
)
target_include_directories(motor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(motor PUBLIC Qt6::Core Qt6::Gui Qt6::CorePrivate Qt6::GuiPrivate ffmpeg)

# ---------------------------------------------------------------- Aplicación
add_subdirectory(app)

if(MFMX_PRUEBAS AND NOT ANDROID)
    enable_testing()
    add_subdirectory(pruebas)
endif()
