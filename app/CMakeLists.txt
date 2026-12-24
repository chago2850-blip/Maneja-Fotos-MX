# SPDX-License-Identifier: GPL-3.0-or-later
include(recursos.cmake)

qt_add_executable(maneja-fotos-mx WIN32 MACOSX_BUNDLE
    main.cpp
    autoprueba.cpp autoprueba.h
    editor.cpp editor.h
    grabador.cpp grabador.h
    miniaturas.cpp miniaturas.h
    modelo.cpp modelo.h
    nube.cpp nube.h
    onda.cpp onda.h
    pantalla.cpp pantalla.h
    reproductor.cpp reproductor.h
    vistaprevia.cpp vistaprevia.h
    miniaudio.cpp miniaudio_config.h
)
mfmx_recursos(maneja-fotos-mx)

set_source_files_properties(qml/Tema.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
target_include_directories(maneja-fotos-mx PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
qt_add_qml_module(maneja-fotos-mx
    URI ManejaFotos
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/Boton.qml
        qml/Claves.qml
        qml/Colores.qml
        qml/Cuadro.qml
        qml/Deslizador.qml
        qml/DialogoDisco.qml
        qml/DialogoExportar.qml
        qml/DialogoExportaciones.qml
        qml/DialogoImagenes.qml
        qml/DialogoIconos.qml
        qml/DialogoNube.qml
        qml/DialogoSonidos.qml
        qml/DialogoTransiciones.qml
        qml/DialogoPlantillas.qml
        qml/DialogoTitulos.qml
        qml/Escenario.qml
        qml/Galeria.qml
        qml/Guardar.qml
        qml/Icono.qml
        qml/Interruptor.qml
        qml/MenuApp.qml
        qml/Muestra.qml
        qml/OpcionMenu.qml
        qml/PanelCapa.qml
        qml/PanelDiapositiva.qml
        qml/PanelMusica.qml
        qml/Plegable.qml
        qml/Presentacion.qml
        qml/Rotulo.qml
        qml/Seccion.qml
        qml/Selector.qml
        qml/Tema.qml
        qml/Tendedero.qml
        qml/Transporte.qml
)
target_compile_definitions(maneja-fotos-mx PRIVATE MFMX_VERSION="${PROJECT_VERSION}")
target_link_libraries(maneja-fotos-mx PRIVATE
    motor Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::QuickDialogs2 Qt6::Svg Qt6::Network)

if(APPLE)
    target_link_libraries(maneja-fotos-mx PRIVATE "-framework CoreAudio" "-framework AudioToolbox" "-framework CoreFoundation")
endif()

if(WIN32)
    target_sources(maneja-fotos-mx PRIVATE "${CMAKE_SOURCE_DIR}/paquetes/windows/icono.rc")
elseif(APPLE)
    set(icono "${CMAKE_SOURCE_DIR}/recursos/logo/icono.icns")
    target_sources(maneja-fotos-mx PRIVATE "${icono}")
    set_source_files_properties("${icono}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(maneja-fotos-mx PROPERTIES
        OUTPUT_NAME "Maneja-Fotos-MX"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/paquetes/macos/Info.plist.in"
        MACOSX_BUNDLE_ICON_FILE icono.icns
        MACOSX_BUNDLE_BUNDLE_NAME "Maneja-Fotos-MX"
        MACOSX_BUNDLE_GUI_IDENTIFIER "mx.manejafotos.app"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
elseif(ANDROID)
    set_target_properties(maneja-fotos-mx PROPERTIES
        QT_ANDROID_PACKAGE_NAME "mx.manejafotos.app"
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_SOURCE_DIR}/paquetes/android"
        QT_ANDROID_MIN_SDK_VERSION 28
        QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
        QT_ANDROID_VERSION_CODE 4)
endif()

include(GNUInstallDirs)
install(TARGETS maneja-fotos-mx
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
if(UNIX AND NOT APPLE AND NOT ANDROID)
    install(FILES "${CMAKE_SOURCE_DIR}/paquetes/linux/mx.manejafotos.app.desktop"
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES "${CMAKE_SOURCE_DIR}/recursos/logo/icono-256.png"
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps RENAME mx.manejafotos.app.png)
    install(FILES "${CMAKE_SOURCE_DIR}/paquetes/linux/mx.manejafotos.app.xml"
        DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages)
endif()
