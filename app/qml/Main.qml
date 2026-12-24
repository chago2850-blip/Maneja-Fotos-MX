// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: ventana
    visible: true
    width: Math.min(1280, Screen.width)
    height: Math.min(820, Screen.height)
    minimumWidth: 340
    minimumHeight: 480
    color: Tema.panel
    title: Editor.titulo + (Editor.modificado ? " •" : "") + " · Maneja-Fotos-MX"
    font.pixelSize: Tema.letra

    // En pantallas angostas los ajustes pasan abajo y se muestra lo esencial.
    readonly property bool compacta: width < 820
    property int pestana: 1
    property var siguiente: null

    onClosing: c => {
        if (Editor.movil) {
            Editor.autoguardar()
        } else if (Editor.modificado) {
            c.accepted = false
            alTerminar(() => Qt.exit(0))
        }
    }
    // Al presentar, todo lo demás se esconde y la ventana ocupa la pantalla.
    property int antes: Window.Windowed
    Connections {
        target: Editor
        function onPresentandoChanged() {
            if (Editor.presentando) {
                ventana.antes = ventana.visibility
                ventana.showFullScreen()
            } else {
                ventana.visibility = ventana.antes
            }
        }
    }
    Loader {
        parent: Overlay.overlay
        anchors.fill: parent
        z: 1
        active: Editor.presentando
        focus: active
        sourceComponent: Presentacion {}
        onLoaded: item.forceActiveFocus()
    }
    // Pregunta por los cambios sin guardar antes de seguir con otra cosa.
    function alTerminar(accion) {
        if (!Editor.modificado) {
            accion()
            return
        }
        siguiente = accion
        sinGuardar.open()
    }
    function guardar() {
        if (Editor.tieneArchivo)
            return Editor.guardar()
        ventana.guardarEn(guardarComo, "mfmx")
        return false
    }

    FrameAnimation { running: Editor.reproduciendo; onTriggered: Editor.latir() }

    // ---------------------------------------------------------- Acciones
    Action { id: aNuevo; text: qsTr("Nuevo pase"); shortcut: "Ctrl+N"; onTriggered: ventana.alTerminar(() => Editor.nuevo()) }
    Action { id: aAbrir; text: qsTr("Abrir…"); shortcut: "Ctrl+O"; onTriggered: ventana.alTerminar(() => abrir.open()) }
    Action { id: aGuardar; text: qsTr("Guardar"); shortcut: "Ctrl+S"; onTriggered: ventana.guardar() }
    Action { id: aGuardarComo; text: qsTr("Guardar como…"); shortcut: "Ctrl+Shift+S"; onTriggered: ventana.guardarEn(guardarComo, "mfmx") }
    Action { id: aBuscar; text: qsTr("Buscar archivos perdidos…"); enabled: Editor.perdidos > 0; onTriggered: carpetaPerdidos.open() }
    Action { id: aPlantillas; text: qsTr("Plantillas…"); shortcut: "Ctrl+T"; enabled: Editor.cuenta > 0; onTriggered: plantillas.open() }
    Action { id: aTitulos; text: qsTr("Títulos…"); shortcut: "Ctrl+Shift+T"; onTriggered: titulos.pedir(0) }
    Action { id: aColor; text: qsTr("Agregar diapositiva de color"); onTriggered: Editor.agregarDiapositiva() }
    Action { id: aTransiciones; text: qsTr("Transiciones…"); enabled: Editor.cuenta > 0; onTriggered: transiciones.open() }
    Action { id: aExportar; text: qsTr("Exportar video…"); shortcut: "Ctrl+E"; enabled: Editor.cuenta > 0; onTriggered: exportar.open() }
    Action { id: aPresentar; text: qsTr("Presentar a pantalla completa"); shortcut: "F5"; enabled: Editor.cuenta > 0; onTriggered: Editor.presentar(true) }
    Action { id: aWeb; text: qsTr("Exportar para el navegador…"); enabled: Editor.cuenta > 0; onTriggered: ventana.guardarEn(paginaWeb, "html") }
    Action { id: aExportaciones; text: qsTr("Ver exportaciones"); enabled: Editor.exportaciones.length > 0; onTriggered: exportaciones.open() }
    Action { id: aImagenes; text: qsTr("Exportar imágenes…"); enabled: aExportar.enabled; onTriggered: imagenes.open() }
    Action { id: aNube; text: qsTr("Traer de internet…"); onTriggered: { dialogoNube.porSubir = ""; dialogoNube.open() } }
    Action { id: aDisco; text: qsTr("Crear un disco…"); enabled: aExportar.enabled; onTriggered: disco.open() }
    Action { id: aRespaldo; text: qsTr("Respaldar con fotos y música…"); enabled: aExportar.enabled; onTriggered: ventana.guardarEn(respaldo, "zip") }
    Action { id: aAcerca; text: qsTr("Acerca de Maneja-Fotos-MX"); onTriggered: acerca.open() }
    Shortcut { sequences: [StandardKey.Undo]; onActivated: Editor.deshacer() }
    Shortcut { sequences: [StandardKey.Redo, "Ctrl+Y"]; onActivated: Editor.rehacer() }
    // Con un campo de texto activo, estas teclas son para escribir.
    readonly property bool escribiendo: Editor.presentando || activeFocusItem instanceof TextInput || activeFocusItem instanceof TextEdit
    Shortcut { enabled: !ventana.escribiendo; sequence: "Space"; onActivated: Editor.reproduciendo ? Editor.pausar() : Editor.reproducir() }
    Shortcut { enabled: !ventana.escribiendo; sequence: "Left"; onActivated: Editor.elegirDiapositiva(Editor.actual - 1) }
    Shortcut { enabled: !ventana.escribiendo; sequence: "Right"; onActivated: Editor.elegirDiapositiva(Editor.actual + 1) }
    Shortcut { enabled: !ventana.escribiendo; sequence: "Delete"; onActivated: Editor.quitarDiapositiva() }
    Shortcut { enabled: !ventana.escribiendo; sequence: "Ctrl+D"; onActivated: Editor.duplicarDiapositiva() }

    // ---------------------------------------------------------- Barra superior
    header: Rectangle {
        implicitHeight: (Tema.tactil ? 56 : 48) + ventana.SafeArea.margins.top
        color: Tema.panel
        RowLayout {
            anchors.fill: parent
            anchors.topMargin: ventana.SafeArea.margins.top
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            spacing: 6
            Boton {
                plano: true
                icono: "menu"
                ayuda: qsTr("Menú")
                onClicked: menu.popup(this, 0, height + 4)
                MenuApp {
                    id: menu
                    OpcionMenu { action: aNuevo }
                    OpcionMenu { action: aAbrir }
                    OpcionMenu { action: aGuardar }
                    OpcionMenu { action: aGuardarComo }
                    OpcionMenu { action: aBuscar }
                    OpcionMenu { action: aNube; visible: !Editor.movil; height: visible ? implicitHeight : 0 }
                    OpcionMenu { action: aPlantillas }
                    OpcionMenu { action: aTitulos }
                    OpcionMenu { action: aTransiciones }
                    OpcionMenu { action: aColor }
                    OpcionMenu { action: aPresentar }
                    OpcionMenu { action: aExportar }
                    OpcionMenu { action: aWeb }
                    OpcionMenu { action: aImagenes }
                    OpcionMenu { action: aDisco }
                    OpcionMenu { action: aRespaldo }
                    OpcionMenu { action: aExportaciones }
                    OpcionMenu { action: aAcerca }
                }
            }
            Text {
                Layout.fillWidth: true
                text: Editor.titulo + (Editor.modificado && !Editor.movil ? " •" : "")
                color: Tema.crema
                elide: Text.ElideRight
                font.family: Tema.titulos
                font.pixelSize: 17
                font.weight: Font.DemiBold
            }
            Boton { plano: true; icono: "deshacer"; ayuda: qsTr("Deshacer"); enabled: Editor.puedeDeshacer; onClicked: Editor.deshacer() }
            Boton { plano: true; icono: "rehacer"; ayuda: qsTr("Rehacer"); enabled: Editor.puedeRehacer; onClicked: Editor.rehacer() }
            Boton { icono: "plantilla"; text: ventana.compacta ? "" : qsTr("Plantillas"); ayuda: qsTr("Cambiar el aspecto de todo el pase"); enabled: Editor.cuenta > 0; onClicked: plantillas.open() }
            Boton {
                id: formato
                readonly property var opciones: [
                    { nombre: qsTr("Horizontal 16:9"), corto: "16:9", w: 1920, h: 1080 },
                    { nombre: qsTr("Vertical 9:16"), corto: "9:16", w: 1080, h: 1920 },
                    { nombre: qsTr("Cuadrado 1:1"), corto: "1:1", w: 1080, h: 1080 },
                    { nombre: qsTr("Retrato 4:5"), corto: "4:5", w: 1080, h: 1350 },
                    { nombre: qsTr("Clásico 4:3"), corto: "4:3", w: 1440, h: 1080 },
                    { nombre: qsTr("Cine 21:9"), corto: "21:9", w: 2520, h: 1080 }
                ]
                text: opciones.find(o => o.w === Editor.lienzo.width && o.h === Editor.lienzo.height)?.corto ?? Editor.lienzo.width + "×" + Editor.lienzo.height
                ayuda: qsTr("Formato del pase")
                onClicked: menuFormato.popup(this, 0, height + 4)
                MenuApp {
                    id: menuFormato
                    Repeater {
                        model: formato.opciones
                        OpcionMenu {
                            required property var modelData
                            text: modelData.nombre
                            onTriggered: Editor.cambiarLienzo(modelData.w, modelData.h)
                        }
                    }
                    OpcionMenu { text: Editor.gamaAmplia ? qsTr("Usar colores comunes (sRGB)") : qsTr("Usar gama amplia (Display P3)"); onTriggered: Editor.gamaAmplia = !Editor.gamaAmplia }
                }
            }
            Boton {
                visible: Editor.exportando
                icono: Editor.exportacionEnPausa ? "pausa" : ""
                text: qsTr("%1 %").arg(Math.floor(Editor.avance * 100))
                ayuda: qsTr("Ver exportaciones")
                onClicked: exportaciones.open()
            }
            Boton { principal: true; text: qsTr("Exportar"); enabled: aExportar.enabled; onClicked: exportar.open() }
        }
    }

    // ---------------------------------------------------------- Contenido
    // Ancha: escenario y ajustes lado a lado, y el tendedero abajo.
    // Angosta: escenario, tendedero y ajustes, uno sobre otro.
    Item {
        id: cuerpo
        anchors.fill: parent
        anchors.bottomMargin: ventana.SafeArea.margins.bottom
        readonly property real altoTendedero: ventana.compacta ? 132 : 176
        readonly property real anchoAjustes: ventana.compacta ? width : 330

        ColumnLayout {
            id: arriba
            width: ventana.compacta ? parent.width : parent.width - cuerpo.anchoAjustes
            height: ventana.compacta ? parent.height * 0.4 : parent.height - cuerpo.altoTendedero
            spacing: 0
            Escenario {
                Layout.fillWidth: true
                Layout.fillHeight: true
                onPedirFotos: fotos.open()
            }
            Transporte {
                Layout.fillWidth: true
                Layout.margins: Tema.tactil ? 4 : 6
                Layout.rightMargin: 14
            }
        }

        // Ajustes: a la derecha en pantallas anchas, abajo en las angostas.
        ColumnLayout {
            readonly property real tope: ventana.compacta ? arriba.height + cuerpo.altoTendedero + 4 : 8
            x: parent.width - cuerpo.anchoAjustes + 12
            y: tope
            width: cuerpo.anchoAjustes - 24
            height: (ventana.compacta ? parent.height : arriba.height) - tope
            spacing: 8
            RowLayout {
                spacing: 4
                Repeater {
                    model: [qsTr("Capas"), qsTr("Diapositiva"), qsTr("Música")]
                    Boton {
                        required property string modelData
                        required property int index
                        Layout.fillWidth: true
                        text: modelData
                        checked: ventana.pestana === index
                        onClicked: ventana.pestana = index
                    }
                }
            }
            Flickable {
                id: hoja
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: width
                contentHeight: panel.implicitHeight + 16
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                Item {
                    id: panel
                    width: hoja.width - 10
                    implicitHeight: [pCapa, pDiapositiva, pMusica][ventana.pestana].implicitHeight
                    PanelCapa { id: pCapa; width: parent.width; visible: ventana.pestana === 0; onPedirCapa: fotosCapa.open(); onPedirIcono: c => iconos.pedir(c); onPedirTitulo: p => titulos.pedir(p) }
                    PanelDiapositiva { id: pDiapositiva; width: parent.width; visible: ventana.pestana === 1; onPedirMarca: imagenMarca.open(); onPedirTransiciones: transiciones.open() }
                    PanelMusica { id: pMusica; width: parent.width; visible: ventana.pestana === 2; onPedirMusica: otra => { cancion.otraPista = otra; cancion.open() }; onPedirSonido: sonidos.open() }
                }
                Connections {
                    target: ventana
                    function onPestanaChanged() { hoja.contentY = 0 }
                }
            }
        }

        RowLayout {
            y: arriba.height
            width: parent.width
            height: cuerpo.altoTendedero
            spacing: 0
            ColumnLayout {
                Layout.margins: 8
                Layout.fillWidth: false
                spacing: 6
                Boton { icono: "mas"; text: ventana.compacta ? "" : qsTr("Fotos y videos"); ayuda: qsTr("Agregar fotos y videos"); Layout.fillWidth: true; enabled: !Editor.importando; onClicked: fotos.open() }
                Boton { icono: "texto"; text: ventana.compacta ? "" : qsTr("Títulos"); ayuda: qsTr("Agregar un título animado, como en las películas"); Layout.fillWidth: true; onClicked: titulos.pedir(0) }
            }
            Tendedero {
                Layout.fillWidth: true
                Layout.fillHeight: true
                onPedirTransicion: { ventana.pestana = 1; transiciones.open() }
            }
        }
    }

    DropArea {
        anchors.fill: parent
        onEntered: d => d.accepted = d.hasUrls
        onDropped: d => {
            if (d.urls.length === 1 && String(d.urls[0]).toLowerCase().endsWith(".mfmx"))
                ventana.alTerminar(() => Editor.abrir(d.urls[0]))
            else
                Editor.importar(d.urls)
        }
        Rectangle {
            anchors.fill: parent
            visible: parent.containsDrag
            color: "#30D81E72"
            border.width: 3
            border.color: Tema.rosa
        }
    }

    // ---------------------------------------------------------- Archivos
    readonly property var tiposFoto: [qsTr("Fotos y videos") + " (*.jpg *.jpeg *.png *.webp *.heic *.heif *.avif *.gif *.bmp *.tif *.tiff *.dng *.cr2 *.cr3 *.nef *.arw *.raf *.orf *.rw2 *.pef *.srw *.mp4 *.mov *.m4v *.mkv *.avi *.webm *.mpg *.mts)", qsTr("Todos los archivos") + " (*)"]
    readonly property var tiposProyecto: Editor.movil ? [] : [qsTr("Pases de Maneja-Fotos-MX") + " (*.mfmx)"]
    readonly property var tiposAbrir: Editor.movil ? [] : [qsTr("Pases y respaldos") + " (*.mfmx *.zip)"]
    readonly property var tiposZip: [qsTr("Archivo ZIP") + " (*.zip)"]
    FileDialog { id: fotos; fileMode: FileDialog.OpenFiles; nameFilters: ventana.tiposFoto; onAccepted: Editor.importar(selectedFiles) }
    FileDialog { id: fotosCapa; fileMode: FileDialog.OpenFiles; nameFilters: ventana.tiposFoto; onAccepted: Editor.importarCapas(selectedFiles) }
    FileDialog { id: cancion; property bool otraPista; nameFilters: [qsTr("Música") + " (*.mp3 *.m4a *.aac *.wav *.flac *.ogg *.opus *.wma *.aif *.aiff)", qsTr("Todos los archivos") + " (*)"]; onAccepted: Editor.importarMusica(selectedFile, otraPista) }
    FileDialog { id: abrir; nameFilters: ventana.tiposAbrir; onAccepted: Editor.abrir(selectedFile) }
    FileDialog {
        id: guardarComo
        fileMode: FileDialog.SaveFile
        defaultSuffix: "mfmx"
        nameFilters: ventana.tiposProyecto
        onAccepted: {
            if (Editor.guardarComo(selectedFile) && ventana.siguiente) {
                ventana.siguiente()
                ventana.siguiente = null
            }
        }
        onRejected: ventana.siguiente = null
    }
    FolderDialog { id: carpetaPerdidos; onAccepted: Editor.buscarPerdidos(selectedFolder) }
    FileDialog {
        id: destino
        property int alto
        property int calidad
        property bool rapido
        property bool av1
        property bool estela
        fileMode: FileDialog.SaveFile
        defaultSuffix: "mp4"
        nameFilters: [qsTr("Video MP4") + " (*.mp4)"]
        onAccepted: Editor.exportar(selectedFile, alto, calidad, rapido, av1, estela)
    }
    FileDialog { id: imagenMarca; nameFilters: ventana.tiposFoto; onAccepted: Editor.importarMarca(selectedFile) }
    FileDialog { id: respaldo; fileMode: FileDialog.SaveFile; defaultSuffix: "zip"; nameFilters: ventana.tiposZip; onAccepted: Editor.exportarRespaldo(selectedFile) }
    // Android no deja escribir varios archivos en una carpeta ajena: ahí las imágenes van en un ZIP.
    FileDialog { id: zipImagenes; fileMode: FileDialog.SaveFile; defaultSuffix: "zip"; nameFilters: ventana.tiposZip; onAccepted: Editor.exportarImagenes(selectedFile, imagenes.alto, imagenes.formato) }
    FolderDialog { id: carpetaImagenes; onAccepted: Editor.exportarImagenes(selectedFolder, imagenes.alto, imagenes.formato) }
    FileDialog { id: imagenIso; fileMode: FileDialog.SaveFile; defaultSuffix: "iso"; nameFilters: [qsTr("Imagen de disco") + " (*.iso)"]; onAccepted: Editor.exportarDvd(selectedFile, disco.tipo === "pal") }
    FolderDialog { id: carpetaDisco; onAccepted: Editor.exportarBluRay(selectedFolder) }
    Nube {
        id: nube
        onTraidos: archivos => Editor.importar(archivos)
        onEnviado: nombre => nota.decir(qsTr("%1 ya está en tu nube.").arg(nombre), false)
    }
    DialogoNube { id: dialogoNube; nube: nube }
    DialogoDisco { id: disco; onElegido: tipo === "bluray" ? carpetaDisco.open() : ventana.guardarEn(imagenIso, "iso") }
    DialogoImagenes { id: imagenes; onElegido: Editor.movil ? ventana.guardarEn(zipImagenes, "zip") : carpetaImagenes.open() }
    // Propone el nombre del pase, en la carpeta más reciente.
    function guardarEn(dialogo, tipo) {
        dialogo.selectedFile = dialogo.currentFolder + "/" + encodeURIComponent(Editor.titulo) + "." + tipo
        dialogo.open()
    }
    FileDialog { id: paginaWeb; fileMode: FileDialog.SaveFile; defaultSuffix: "html"; nameFilters: [qsTr("Página web") + " (*.html)"]; onAccepted: Editor.exportarWeb(selectedFile, 1080) }
    DialogoSonidos { id: sonidos }
    DialogoIconos { id: iconos }
    DialogoPlantillas { id: plantillas; onPedirPase: paseTema.open() }
    DialogoTransiciones { id: transiciones }
    DialogoTitulos { id: titulos; onPuesto: ventana.pestana = 0 }
    FileDialog { id: paseTema; nameFilters: ventana.tiposProyecto; onAccepted: Editor.usarPaseComoTema(selectedFile) }
    DialogoExportar {
        id: exportar
        onElegido: (alto, calidad, rapido, av1, estela) => {
            destino.av1 = av1
            destino.estela = estela
            destino.alto = alto
            destino.calidad = calidad
            destino.rapido = rapido
            ventana.guardarEn(destino, "mp4")
        }
    }

    // ---------------------------------------------------------- Mensajes
    DialogoExportaciones { id: exportaciones; onSubir: archivo => { dialogoNube.porSubir = archivo; dialogoNube.open() } }
    Cuadro {
        id: sinGuardar
        titulo: qsTr("¿Guardar los cambios de «%1»?").arg(Editor.titulo)
        GridLayout {
            Layout.fillWidth: true
            columns: sinGuardar.width < 380 ? 1 : 3
            Boton { text: qsTr("No guardar"); Layout.fillWidth: true; onClicked: { sinGuardar.close(); Editor.descartarRecuperacion(); ventana.siguiente(); ventana.siguiente = null } }
            Boton { text: qsTr("Cancelar"); Layout.fillWidth: true; onClicked: { sinGuardar.close(); ventana.siguiente = null } }
            Boton {
                principal: true
                text: qsTr("Guardar")
                Layout.fillWidth: true
                onClicked: {
                    sinGuardar.close()
                    if (ventana.guardar()) {
                        ventana.siguiente()
                        ventana.siguiente = null
                    }
                }
            }
        }
    }
    Cuadro {
        id: recuperacion
        titulo: qsTr("Hay un pase sin guardar")
        closePolicy: Popup.NoAutoClose
        Rotulo { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("La app se cerró antes de guardarlo. ¿Quieres seguir donde te quedaste?") }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            Boton { text: qsTr("Descartar"); onClicked: { recuperacion.close(); Editor.descartarRecuperacion() } }
            Boton { principal: true; text: qsTr("Recuperar"); onClicked: { recuperacion.close(); Editor.recuperar() } }
        }
    }
    Cuadro {
        id: acerca
        titulo: "Maneja-Fotos-MX " + Qt.application.version
        Text {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.StyledText
            color: Tema.texto
            linkColor: Tema.amarillo
            font.pixelSize: Tema.letra
            text: qsTr("Pases de diapositivas con fotos, video, música y títulos.<br><br>Es software libre: puedes usarlo, estudiarlo, compartirlo y modificarlo bajo la <b>GPL, versión 3 o posterior</b>. Se entrega sin garantía.<br><br>Usa Qt, FFmpeg, x264, SVT-AV1, dav1d, LibRaw y miniaudio.<br><a href=\"https://github.com/chago2850-blip/Maneja-Fotos-MX\">Código fuente y licencias</a>")
            onLinkActivated: l => Qt.openUrlExternally(l)
        }
        Boton { Layout.alignment: Qt.AlignRight; text: qsTr("Cerrar"); onClicked: acerca.close() }
    }
    Rectangle {
        id: nota
        property bool problema
        function decir(t, p) {
            textoNota.text = t
            problema = p
            opacity = 1
            quitar.restart()
        }
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        width: Math.min(textoNota.implicitWidth + 32, parent.width - 32)
        height: textoNota.implicitHeight + 22
        radius: Tema.radio
        color: Tema.crema
        border.width: problema ? 3 : 0
        border.color: Tema.rosa
        opacity: 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 150 } }
        Text {
            id: textoNota
            anchors.centerIn: parent
            width: Math.min(implicitWidth, ventana.width - 64)
            wrapMode: Text.Wrap
            color: Tema.tinta
            font.pixelSize: Tema.letra + 1
            Accessible.role: Accessible.AlertMessage
        }
        TapHandler { onTapped: nota.opacity = 0 }
        Timer { id: quitar; interval: 7000; onTriggered: nota.opacity = 0 }
    }
    Connections {
        property int cuantas: 0
        target: Editor
        function onAviso(texto, problema) { nota.decir(texto, problema) }
        function onExportacionesCambio() {
            // Se abre sola con cada encargo nuevo; al cerrarla se puede seguir editando.
            if (Editor.exportaciones.length > cuantas)
                exportaciones.open()
            cuantas = Editor.exportaciones.length
        }
        function onExportacionLista(archivo, tipo) {
            if (!exportaciones.visible)
                nota.decir(tipo === "imagenes" ? qsTr("Tus imágenes están listas.") : tipo === "respaldo" ? qsTr("Tu respaldo está listo.") : tipo === "disco" ? qsTr("Tu disco está listo para grabar.") : tipo === "web" ? qsTr("Tu pase para el navegador está listo.") : qsTr("Tu video está listo."), false)
            exportaciones.open()
        }
    }
    Component.onCompleted: {
        if (Editor.hayRecuperacion) {
            if (Editor.movil)
                Editor.recuperar()
            else
                recuperacion.open()
        }
    }
}
