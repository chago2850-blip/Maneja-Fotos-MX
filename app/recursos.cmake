# SPDX-License-Identifier: GPL-3.0-or-later
# Sombreadores, fuentes e iconos que usan la app y las pruebas.
function(mfmx_recursos objetivo)
    qt_add_shaders(${objetivo} sombreadores
        # 300es para que Android use GLSL moderno; 100es es el que prueban las versiones viejas de Qt.
        # En GLSL ES 100 no hay textureLod.
        GLSL "100es,300es,120,150"
        PREFIX "/"
        BASE "${CMAKE_SOURCE_DIR}/render"
        FILES
            "${CMAKE_SOURCE_DIR}/render/sombreadores/cuadro.vert"
            "${CMAKE_SOURCE_DIR}/render/sombreadores/capa.frag"
            "${CMAKE_SOURCE_DIR}/render/sombreadores/mezcla.frag"
        OUTPUTS
            "sombreadores/cuadro.vert.qsb"
            "sombreadores/capa.frag.qsb"
            "sombreadores/mezcla.frag.qsb"
    )
    file(GLOB fuentes CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/recursos/fuentes/*.ttf")
    qt_add_resources(${objetivo} fuentes PREFIX "/" BASE "${CMAKE_SOURCE_DIR}/recursos" FILES ${fuentes})
    qt_add_resources(${objetivo} logo PREFIX "/" BASE "${CMAKE_SOURCE_DIR}/recursos" FILES
        "${CMAKE_SOURCE_DIR}/recursos/logo/icono-256.png"
        "${CMAKE_SOURCE_DIR}/recursos/logo/simbolo.svg"
    )
endfunction()
