# SPDX-License-Identifier: GPL-3.0-or-later
# Sombreadores, fuentes e iconos que usan la app y las pruebas.
function(mfmx_recursos objetivo)
    qt_add_shaders(${objetivo} sombreadores
        # En Android, GLSL ES 100 dibuja las fotos en negro sin avisar.
        GLSL "300es,120,150"
        PREFIX "/"
        BASE "${CMAKE_SOURCE_DIR}/render"
        FILES
            "${CMAKE_SOURCE_DIR}/render/sombreadores/cuadro.vert"
            "${CMAKE_SOURCE_DIR}/render/sombreadores/capa.frag"
            "${CMAKE_SOURCE_DIR}/render/sombreadores/fusion.frag"
            "${CMAKE_SOURCE_DIR}/render/sombreadores/mezcla.frag"
            "${CMAKE_SOURCE_DIR}/render/sombreadores/luces.frag"
            "${CMAKE_SOURCE_DIR}/render/sombreadores/espacio.frag"
            "${CMAKE_SOURCE_DIR}/render/sombreadores/papel.frag"
        OUTPUTS
            "sombreadores/cuadro.vert.qsb"
            "sombreadores/capa.frag.qsb"
            "sombreadores/fusion.frag.qsb"
            "sombreadores/mezcla.frag.qsb"
            "sombreadores/luces.frag.qsb"
            "sombreadores/espacio.frag.qsb"
            "sombreadores/papel.frag.qsb"
    )
    qt_add_resources(${objetivo} paseweb PREFIX "/" BASE "${CMAKE_SOURCE_DIR}/recursos" FILES "${CMAKE_SOURCE_DIR}/recursos/pase.html")
    # El perfil de color de la pantalla en X11. Es opcional: sin él, se supone sRGB.
    if(UNIX AND NOT APPLE AND NOT ANDROID)
        find_path(XCB_CARPETA xcb/xcb.h)
        find_library(XCB_BIBLIOTECA xcb)
        if(XCB_CARPETA AND XCB_BIBLIOTECA)
            target_compile_definitions(${objetivo} PRIVATE MFMX_XCB)
            target_include_directories(${objetivo} PRIVATE "${XCB_CARPETA}")
            target_link_libraries(${objetivo} PRIVATE "${XCB_BIBLIOTECA}")
        endif()
    endif()
    file(GLOB fuentes CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/recursos/fuentes/*.ttf")
    qt_add_resources(${objetivo} fuentes PREFIX "/" BASE "${CMAKE_SOURCE_DIR}/recursos" FILES ${fuentes})
    qt_add_resources(${objetivo} logo PREFIX "/" BASE "${CMAKE_SOURCE_DIR}/recursos" FILES
        "${CMAKE_SOURCE_DIR}/recursos/logo/icono-256.png"
        "${CMAKE_SOURCE_DIR}/recursos/logo/simbolo.svg"
    )
endfunction()
