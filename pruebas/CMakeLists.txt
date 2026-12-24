# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Qt6 REQUIRED COMPONENTS Test)
include(${CMAKE_SOURCE_DIR}/app/recursos.cmake)

qt_add_executable(prueba_nucleo prueba_nucleo.cpp)
target_link_libraries(prueba_nucleo PRIVATE motor Qt6::Test)
target_compile_definitions(prueba_nucleo PRIVATE DATOS="${CMAKE_CURRENT_SOURCE_DIR}/datos")
add_test(NAME nucleo COMMAND prueba_nucleo -o -,txt -o ${CMAKE_BINARY_DIR}/nucleo.txt,txt)

qt_add_executable(prueba_pase prueba_pase.cpp ${CMAKE_SOURCE_DIR}/app/autoprueba.cpp)
target_link_libraries(prueba_pase PRIVATE motor)
mfmx_recursos(prueba_pase)
add_test(NAME pase COMMAND prueba_pase ${CMAKE_BINARY_DIR}/pase)

set(app ${CMAKE_SOURCE_DIR}/app)
qt_add_executable(prueba_editor prueba_editor.cpp
    ${app}/editor.cpp ${app}/editor.h ${app}/miniaturas.cpp ${app}/miniaturas.h ${app}/modelo.cpp ${app}/modelo.h
    ${app}/grabador.cpp ${app}/grabador.h ${app}/reproductor.cpp ${app}/reproductor.h ${app}/miniaudio.cpp)
target_include_directories(prueba_editor PRIVATE ${app})
target_link_libraries(prueba_editor PRIVATE motor Qt6::Test Qt6::Quick)
if(APPLE)
    target_link_libraries(prueba_editor PRIVATE "-framework CoreAudio" "-framework AudioToolbox" "-framework CoreFoundation")
endif()
mfmx_recursos(prueba_editor)
add_test(NAME editor COMMAND prueba_editor -o -,txt -o ${CMAKE_BINARY_DIR}/editor.txt,txt)
