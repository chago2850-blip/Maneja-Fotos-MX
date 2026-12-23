# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Qt6 REQUIRED COMPONENTS Test)
include(${CMAKE_SOURCE_DIR}/app/recursos.cmake)

qt_add_executable(prueba_nucleo prueba_nucleo.cpp)
target_link_libraries(prueba_nucleo PRIVATE motor Qt6::Test)
add_test(NAME nucleo COMMAND prueba_nucleo)

qt_add_executable(prueba_pase prueba_pase.cpp ${CMAKE_SOURCE_DIR}/app/autoprueba.cpp)
target_link_libraries(prueba_pase PRIVATE motor)
mfmx_recursos(prueba_pase)
add_test(NAME pase COMMAND prueba_pase ${CMAKE_BINARY_DIR}/pase)
