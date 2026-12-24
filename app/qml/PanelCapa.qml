// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: raiz
    signal pedirCapa()
    signal pedirIcono(bool cambiar)
    signal pedirTitulo(int parte) // 0 títulos, 1 entrada, 2 mientras se ve, 3 salida
    readonly property var capa: Editor.capa
    readonly property bool hay: capa.tipo !== undefined
    readonly property bool esTexto: capa.tipo === 2
    readonly property bool esIcono: esTexto && !!capa.icono
    readonly property bool esVideo: capa.tipo === 1
    readonly property bool esColor: capa.tipo === 3
    readonly property bool esGrupo: capa.tipo === 4
    readonly property bool esAjuste: capa.tipo === 5
    readonly property bool esMedio: hay && capa.tipo < 2
    spacing: 8

    RowLayout {
        Layout.fillWidth: true
        Boton {
            icono: "foto"
            text: qsTr("Imagen")
            ayuda: qsTr("Agregar una imagen o un video")
            enabled: Editor.cuenta > 0
            Layout.fillWidth: true
            onClicked: raiz.pedirCapa()
        }
        Boton {
            icono: "texto"
            text: qsTr("Título")
            Layout.fillWidth: true
            ayuda: qsTr("Agregar un título animado")
            onClicked: raiz.pedirTitulo(0)
        }
        Boton { icono: "icono"; ayuda: qsTr("Agregar un icono"); onClicked: raiz.pedirIcono(false) }
        Boton { icono: "color"; ayuda: qsTr("Agregar color o degradado"); onClicked: Editor.agregarColor() }
        Boton { icono: "ajuste"; ayuda: qsTr("Agregar un ajuste a todo lo que está detrás"); enabled: Editor.cuenta > 0; onClicked: Editor.agregarAjuste() }
        Boton { icono: "grupo"; ayuda: qsTr("Meter la capa elegida en un grupo"); enabled: raiz.hay; onClicked: Editor.agruparCapa() }
    }

    // Lista de capas: la de hasta arriba es la que se ve al frente.
    ListView {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(contentHeight, Tema.alto * 5)
        verticalLayoutDirection: ListView.BottomToTop
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: Editor.capas
        spacing: 2
        delegate: ItemDelegate {
            id: fila
            required property var ficha
            required property int index
            readonly property bool elegida: index === Editor.capaActual
            width: ListView.view.width
            height: Tema.alto
            padding: 0
            onClicked: Editor.capaActual = index
            background: Rectangle {
                radius: Tema.radio
                color: fila.elegida ? Tema.borde : fila.hovered ? Tema.realce : "transparent"
                Rectangle {
                    visible: fila.elegida
                    width: 3
                    height: parent.height - 12
                    y: 6
                    radius: 2
                    color: Tema.amarillo
                }
            }
            contentItem: RowLayout {
                spacing: 2
                Icono {
                    Layout.leftMargin: 10 + 14 * fila.ficha.nivel
                    Layout.rightMargin: 6
                    nombre: fila.ficha.falta ? "alerta" : fila.ficha.mascara ? "mascara" : fila.ficha.tipo === "imagen" ? "foto" : fila.ficha.tipo
                    color: fila.ficha.falta ? Tema.amarillo : Tema.tenue
                }
                Text {
                    Layout.fillWidth: true
                    text: fila.ficha.nombre
                    color: fila.ficha.visible ? Tema.texto : Tema.tenue
                    font.pixelSize: Tema.letra
                    elide: Text.ElideRight
                }
                Boton { visible: fila.elegida; plano: true; icono: "subir"; ayuda: qsTr("Traer al frente"); enabled: fila.index < Editor.capas.cuenta - 1; onClicked: Editor.moverCapa(fila.index, fila.index + 1) }
                Boton { visible: fila.elegida; plano: true; icono: "bajar"; ayuda: qsTr("Enviar atrás"); enabled: fila.index > 0; onClicked: Editor.moverCapa(fila.index, fila.index - 1) }
                Boton { visible: fila.elegida; plano: true; icono: "borrar"; ayuda: qsTr("Quitar capa"); onClicked: Editor.quitarCapa() }
                Boton {
                    plano: true
                    icono: fila.ficha.visible ? "ver" : "ocultar"
                    ayuda: fila.ficha.visible ? qsTr("Ocultar capa") : qsTr("Mostrar capa")
                    onClicked: {
                        Editor.capaActual = fila.index
                        Editor.cambiarCapa("visible", !fila.ficha.visible)
                    }
                }
            }
        }
    }

    Rotulo {
        visible: !raiz.hay
        Layout.fillWidth: true
        Layout.topMargin: 12
        wrapMode: Text.Wrap
        text: Editor.cuenta ? qsTr("Elige una capa para ajustarla, o agrega una imagen o un título.") : qsTr("Agrega fotos para empezar.")
    }

    // ---------------------------------------------------------- Texto
    ColumnLayout {
        visible: raiz.esTexto
        Layout.fillWidth: true
        spacing: 8
        Boton { visible: raiz.esIcono; text: qsTr("Cambiar icono"); Layout.fillWidth: true; onClicked: raiz.pedirIcono(true) }
        ScrollView {
            visible: !raiz.esIcono
            Layout.fillWidth: true
            Layout.preferredHeight: Tema.tactil ? 88 : 72
            TextArea {
                id: area
                text: raiz.capa.texto ?? ""
                color: Tema.texto
                selectionColor: Tema.rosa
                font.pixelSize: Tema.letra + 1
                wrapMode: TextEdit.Wrap
                Accessible.name: qsTr("Texto del título")
                background: Rectangle { color: Tema.mesa; radius: Tema.radio; border.color: area.activeFocus ? Tema.amarillo : Tema.borde }
                onTextChanged: if (activeFocus && raiz.esTexto && text !== raiz.capa.texto) Editor.cambiarCapa("texto", text)
                Connections {
                    target: Editor
                    function onFichaCambio() { if (raiz.esTexto && area.text !== Editor.capa.texto) area.text = Editor.capa.texto }
                }
            }
        }
        Repeater {
            model: [{ parte: 1, nombre: qsTr("Cómo entra"), lista: Editor.movimientosTexto, campo: "textoEntra" },
                    { parte: 2, nombre: qsTr("Mientras se ve"), lista: Editor.permanencias, campo: "queda" },
                    { parte: 3, nombre: qsTr("Cómo sale"), lista: Editor.movimientosTexto, campo: "textoSale" }]
            RowLayout {
                id: animacion
                required property var modelData
                Layout.fillWidth: true
                Rotulo { Layout.preferredWidth: 104; text: animacion.modelData.nombre }
                Boton {
                    Layout.fillWidth: true
                    text: animacion.modelData.lista[raiz.capa[animacion.modelData.campo] ?? 0] ?? ""
                    Accessible.name: animacion.modelData.nombre + ": " + text
                    onClicked: raiz.pedirTitulo(animacion.modelData.parte)
                }
            }
        }
        Boton { Layout.fillWidth: true; icono: "reproducir"; text: qsTr("Ver el título"); onClicked: Editor.verTitulo() }
        Plegable {
            visible: !raiz.esIcono
            titulo: qsTr("Datos automáticos")
            usado: (raiz.capa.texto ?? "").includes("{")
            Rotulo {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("Se llenan solos en cada diapositiva. Toca uno para agregarlo al título.")
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: [[qsTr("Nombre del archivo"), "{archivo}"], [qsTr("Fecha de la foto"), "{fecha}"], [qsTr("Hora"), "{hora}"],
                            [qsTr("Número"), "{número}"], [qsTr("Total"), "{total}"]]
                    Boton {
                        required property var modelData
                        text: modelData[0]
                        onClicked: {
                            const t = raiz.capa.texto ?? ""
                            Editor.cambiarCapa("texto", t === qsTr("Escribe aquí") || !t ? modelData[1] : t + " " + modelData[1])
                        }
                    }
                }
            }
        }
        Selector {
            visible: !raiz.esIcono
            model: Editor.fuentes
            currentIndex: Editor.fuentes.indexOf(raiz.capa.fuente)
            onActivated: i => Editor.cambiarCapa("fuente", Editor.fuentes[i])
            contentItem: Text {
                leftPadding: 10
                text: raiz.capa.fuente ?? ""
                font.family: text
                font.pixelSize: Tema.letra + 2
                color: Tema.texto
                verticalAlignment: Text.AlignVCenter
            }
        }
        RowLayout {
            visible: !raiz.esIcono
            spacing: 4
            Boton { text: "N"; ayuda: qsTr("Negrita"); checked: raiz.capa.negrita ?? false; onClicked: Editor.cambiarCapa("negrita", !raiz.capa.negrita) }
            Boton { text: "C"; ayuda: qsTr("Cursiva"); checked: raiz.capa.cursiva ?? false; onClicked: Editor.cambiarCapa("cursiva", !raiz.capa.cursiva) }
            Item { implicitWidth: 6 }
            Repeater {
                model: ["izquierda", "centro", "derecha"]
                Boton {
                    required property string modelData
                    required property int index
                    icono: modelData
                    ayuda: qsTr("Alinear")
                    checked: raiz.capa.alineacion === index
                    onClicked: Editor.cambiarCapa("alineacion", index)
                }
            }
        }
        Colores {
            valor: raiz.capa.color ?? "white"
            onCambio: c => Editor.cambiarCapa("color", c)
        }
        Deslizador {
            nombre: raiz.esIcono ? qsTr("Tamaño del icono") : qsTr("Tamaño de letra")
            valor: raiz.capa.tamano ?? 0.1
            de: 0.02; a: raiz.esIcono ? 1 : 0.5; factor: 100; decimales: 1; unidad: "%"
            onCambio: v => Editor.cambiarCapa("tamano", v)
        }
        Interruptor { text: qsTr("Sombra"); valor: raiz.capa.sombra ?? false; onCambio: v => Editor.cambiarCapa("sombra", v) }
        Plegable {
            titulo: qsTr("Acabado")
            usado: (raiz.capa.acabado ?? 0) > 0 || (raiz.capa.contorno ?? 0) > 0 || (raiz.capa.resplandor ?? 0) > 0 || (raiz.capa.espaciado ?? 0) !== 0 || conCaja
            readonly property bool conCaja: (raiz.capa.caja?.a ?? 0) > 0
            id: acabado
            Selector { model: [qsTr("Color liso"), qsTr("Degradado"), qsTr("Metal"), qsTr("Solo el contorno")]; currentIndex: raiz.capa.acabado ?? 0; Accessible.name: qsTr("Acabado"); onActivated: i => Editor.cambiarCapa("acabado", i) }
            Rotulo { visible: colorDos.visible; text: qsTr("Segundo color") }
            Colores { id: colorDos; visible: raiz.capa.acabado === 1 || raiz.capa.acabado === 2; valor: raiz.capa.colorAcabado ?? "white"; onCambio: c => Editor.cambiarCapa("colorAcabado", c) }
            Deslizador { nombre: qsTr("Contorno"); valor: raiz.capa.contorno ?? 0; a: 0.15; factor: 100; decimales: 1; unidad: "%"; neutro: 0; onCambio: v => Editor.cambiarCapa("contorno", v) }
            Colores { visible: (raiz.capa.contorno ?? 0) > 0 && raiz.capa.acabado !== 3; valor: raiz.capa.colorContorno ?? "black"; onCambio: c => Editor.cambiarCapa("colorContorno", c) }
            Deslizador { nombre: qsTr("Resplandor"); valor: raiz.capa.resplandor ?? 0; factor: 100; unidad: "%"; neutro: 0; onCambio: v => Editor.cambiarCapa("resplandor", v) }
            Colores { visible: (raiz.capa.resplandor ?? 0) > 0; valor: raiz.capa.colorResplandor ?? "white"; onCambio: c => Editor.cambiarCapa("colorResplandor", c) }
            Deslizador { visible: !raiz.esIcono; nombre: qsTr("Espacio entre letras"); valor: raiz.capa.espaciado ?? 0; de: -0.1; a: 1; factor: 100; unidad: "%"; neutro: 0; onCambio: v => Editor.cambiarCapa("espaciado", v) }
            Interruptor { text: qsTr("Recuadro detrás"); valor: acabado.conCaja; onCambio: v => Editor.cambiarCapa("caja", v ? "#D81E72" : "transparent") }
            Colores { visible: acabado.conCaja; valor: raiz.capa.caja ?? "white"; onCambio: c => Editor.cambiarCapa("caja", c) }
            Deslizador { visible: acabado.conCaja; nombre: qsTr("Esquinas del recuadro"); valor: raiz.capa.esquinasCaja ?? 0; factor: 100; unidad: "%"; neutro: 0; onCambio: v => Editor.cambiarCapa("esquinasCaja", v) }
        }
        Plegable {
            titulo: qsTr("Cruzar la pantalla")
            usado: (raiz.capa.recorrido ?? 0) > 0
            Selector { model: Editor.recorridos; currentIndex: raiz.capa.recorrido ?? 0; Accessible.name: qsTr("Cruzar la pantalla"); onActivated: i => Editor.cambiarCapa("recorrido", i) }
            Rotulo { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Tarda lo mismo que el tiempo en que se ve. Para que vaya más despacio, alarga la diapositiva.") }
        }
    }

    // ---------------------------------------------------------- Color o degradado
    ColumnLayout {
        visible: raiz.esColor
        Layout.fillWidth: true
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: [qsTr("Liso"), qsTr("Lineal"), qsTr("Radial")]
                Boton {
                    required property string modelData
                    required property int index
                    text: modelData
                    Layout.fillWidth: true
                    checked: raiz.capa.relleno === index
                    onClicked: Editor.cambiarCapa("relleno", index)
                }
            }
        }
        Colores { valor: raiz.capa.color1 ?? "white"; onCambio: c => Editor.cambiarCapa("color1", c) }
        Colores { visible: (raiz.capa.relleno ?? 0) > 0; valor: raiz.capa.color2 ?? "white"; onCambio: c => Editor.cambiarCapa("color2", c) }
        Deslizador { visible: raiz.capa.relleno === 1; nombre: qsTr("Dirección"); valor: raiz.capa.angulo ?? 90; de: 0; a: 360; unidad: "°"; neutro: 90; onCambio: v => Editor.cambiarCapa("angulo", v) }
        Deslizador { nombre: qsTr("Ancho"); valor: raiz.capa.franjaAncho ?? 1; de: 0.002; a: 1; factor: 100; decimales: 1; unidad: "%"; neutro: 1; onCambio: v => Editor.cambiarCapa("franjaAncho", v) }
        Deslizador { nombre: qsTr("Alto"); valor: raiz.capa.franjaAlto ?? 1; de: 0.002; a: 1; factor: 100; decimales: 1; unidad: "%"; neutro: 1; onCambio: v => Editor.cambiarCapa("franjaAlto", v) }
    }

    Plegable {
        visible: raiz.hay
        titulo: qsTr("Cuándo se ve")
        usado: (raiz.capa.desde ?? 0) > 0 || (raiz.capa.hasta ?? dura) < dura - 0.01
        readonly property real dura: Editor.diapositiva.duracion ?? 1
        id: cuando
        Deslizador { nombre: qsTr("Aparece en"); valor: raiz.capa.desde ?? 0; a: cuando.dura; decimales: 1; unidad: "s"; neutro: 0; onCambio: v => Editor.cambiarCapa("desde", v) }
        Deslizador { nombre: qsTr("Se quita en"); valor: raiz.capa.hasta ?? cuando.dura; a: cuando.dura; decimales: 1; unidad: "s"; neutro: cuando.dura; onCambio: v => Editor.cambiarCapa("hasta", v) }
    }
    Rotulo {
        visible: raiz.esAjuste
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("Cambia el color, el desenfoque y el enfoque de todas las capas que tiene detrás. Con una silueta, solo de esa parte.")
    }
    Boton {
        visible: raiz.hay && !raiz.esGrupo
        text: qsTr("Copiar esta capa a todas las diapositivas")
        Layout.fillWidth: true
        enabled: Editor.cuenta > 1
        onClicked: Editor.copiarCapaATodas()
    }

    // ---------------------------------------------------------- Movimiento
    Seccion { visible: raiz.hay; text: qsTr("Movimiento") }
    Flow {
        visible: raiz.hay
        Layout.fillWidth: true
        spacing: 5
        Repeater {
            model: Editor.movimientos
            Boton {
                required property var modelData
                text: modelData.nombre
                onClicked: Editor.aplicarMovimiento(modelData.id)
            }
        }
    }
    Interruptor {
        visible: raiz.hay
        text: qsTr("Cambia durante la diapositiva")
        valor: raiz.capa.animada ?? false
        onCambio: v => Editor.cambiarCapa("animada", v)
    }
    Claves { visible: raiz.hay && raiz.capa.animada }
    Interruptor {
        visible: raiz.hay && raiz.capa.animada && (raiz.capa.claves ?? []).length > 2
        text: qsTr("Trayectoria curva")
        valor: raiz.capa.curva ?? false
        onCambio: v => Editor.cambiarCapa("curva", v)
    }

    Plegable {
        visible: raiz.hay
        titulo: qsTr("Movimiento continuo")
        usado: (raiz.capa.reglas ?? []).length > 0
        Rotulo { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Se repite solo toda la diapositiva y se suma a los demás movimientos.") }
        Flow {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: Editor.reglas
                Boton {
                    required property string modelData
                    required property int index
                    text: modelData
                    onClicked: Editor.agregarRegla(index)
                }
            }
        }
        Repeater {
            // Por cantidad: así el deslizador que se arrastra no se vuelve a crear.
            model: (raiz.capa.reglas ?? []).length
            ColumnLayout {
                id: regla
                required property int index
                readonly property var datos: (raiz.capa.reglas ?? [])[index] ?? { regla: 0, fuerza: 0, ritmo: 1 }
                Layout.fillWidth: true
                spacing: 2
                RowLayout {
                    Layout.fillWidth: true
                    Rotulo { Layout.fillWidth: true; text: Editor.reglas[regla.datos.regla]; color: Tema.texto }
                    Boton { plano: true; icono: "borrar"; ayuda: qsTr("Quitar"); onClicked: Editor.quitarRegla(regla.index) }
                }
                Deslizador { nombre: qsTr("Fuerza"); valor: regla.datos.fuerza; factor: 100; unidad: "%"; neutro: 0.3; onCambio: v => Editor.cambiarRegla(regla.index, v, regla.datos.ritmo) }
                Deslizador { nombre: qsTr("Veces por segundo"); valor: regla.datos.ritmo; de: 0.05; a: 4; decimales: 2; neutro: 0.5; onCambio: v => Editor.cambiarRegla(regla.index, regla.datos.fuerza, v) }
            }
        }
    }
    Plegable {
        visible: raiz.esMedio || raiz.esColor
        titulo: qsTr("Armar en piezas")
        usado: (raiz.capa.textoEntra ?? 0) > 0 || (raiz.capa.textoSale ?? 0) > 0
        Rotulo { text: qsTr("Cómo entran las piezas") }
        Selector { model: Editor.movimientosTexto; currentIndex: raiz.capa.textoEntra ?? 0; Accessible.name: qsTr("Cómo entran las piezas"); onActivated: i => Editor.cambiarCapa("textoEntra", i) }
        Deslizador { visible: (raiz.capa.textoEntra ?? 0) > 0; nombre: qsTr("Duración"); valor: raiz.capa.textoDuraEntrada ?? 1.5; de: 0.1; a: 10; decimales: 1; unidad: "s"; neutro: 1.5; onCambio: v => Editor.cambiarCapa("textoDuraEntrada", v) }
        Rotulo { text: qsTr("Cómo salen") }
        Selector { model: Editor.movimientosTexto; currentIndex: raiz.capa.textoSale ?? 0; Accessible.name: qsTr("Cómo salen"); onActivated: i => Editor.cambiarCapa("textoSale", i) }
        Deslizador { visible: (raiz.capa.textoSale ?? 0) > 0; nombre: qsTr("Duración"); valor: raiz.capa.textoDuraSalida ?? 1; de: 0.1; a: 10; decimales: 1; unidad: "s"; neutro: 1; onCambio: v => Editor.cambiarCapa("textoDuraSalida", v) }
        ColumnLayout {
            visible: (raiz.capa.textoEntra ?? 0) > 0 || (raiz.capa.textoSale ?? 0) > 0
            Layout.fillWidth: true
            spacing: 4
            Deslizador { nombre: qsTr("Columnas"); valor: raiz.capa.columnas ?? 6; de: 1; a: 20; neutro: 6; onCambio: v => Editor.cambiarCapa("columnas", Math.round(v)) }
            Deslizador { nombre: qsTr("Filas"); valor: raiz.capa.filas ?? 4; de: 1; a: 20; neutro: 4; onCambio: v => Editor.cambiarCapa("filas", Math.round(v)) }
            Rotulo { text: qsTr("Orden") }
            Selector { model: Editor.ordenesPiezas; currentIndex: raiz.capa.orden ?? 0; Accessible.name: qsTr("Orden de las piezas"); onActivated: i => Editor.cambiarCapa("orden", i) }
        }
    }

    // ---------------------------------------------------------- Posición
    ColumnLayout {
        visible: raiz.hay
        Layout.fillWidth: true
        spacing: 4
        Seccion { text: qsTr("Tamaño y posición") }
        RowLayout {
            visible: raiz.esMedio
            Layout.fillWidth: true
            spacing: 4
            Boton { text: qsTr("Llenar"); Layout.fillWidth: true; checked: raiz.capa.cubrir ?? false; onClicked: Editor.cambiarCapa("cubrir", true) }
            Boton { text: qsTr("Ver completa"); Layout.fillWidth: true; checked: !(raiz.capa.cubrir ?? true); onClicked: Editor.cambiarCapa("cubrir", false) }
        }
        Deslizador { nombre: qsTr("Escala"); valor: raiz.capa.escala ?? 1; de: 0.05; a: 4; factor: 100; unidad: "%"; neutro: 1; onCambio: v => Editor.cambiarCapa("escala", v) }
        Deslizador { nombre: qsTr("Horizontal"); valor: raiz.capa.x ?? 0; de: -1; a: 1; factor: 100; decimales: 1; unidad: "%"; neutro: 0; onCambio: v => Editor.cambiarCapa("x", v) }
        Deslizador { nombre: qsTr("Vertical"); valor: raiz.capa.y ?? 0; de: -1; a: 1; factor: 100; decimales: 1; unidad: "%"; neutro: 0; onCambio: v => Editor.cambiarCapa("y", v) }
        Deslizador { nombre: qsTr("Giro"); valor: raiz.capa.giro ?? 0; de: -180; a: 180; decimales: 1; unidad: "°"; neutro: 0; onCambio: v => Editor.cambiarCapa("giro", v) }
        Deslizador { nombre: qsTr("Opacidad"); valor: raiz.capa.opacidad ?? 1; factor: 100; unidad: "%"; neutro: 1; onCambio: v => Editor.cambiarCapa("opacidad", v) }
    }

    // ---------------------------------------------------------- Efectos
    Plegable {
        visible: raiz.hay && !raiz.esGrupo
        titulo: qsTr("Color y luz")
        usado: [raiz.capa.brillo, raiz.capa.contraste, raiz.capa.saturacion, raiz.capa.temperatura, raiz.capa.tinte, raiz.capa.desenfoque, raiz.capa.enfoque, raiz.capa.vineta, raiz.capa.rojo, raiz.capa.verde, raiz.capa.azul, raiz.capa.separacion, raiz.capa.mapa].some(v => !!v)
        Repeater {
            model: [
                { campo: "brillo", nombre: qsTr("Brillo"), de: -1 },
                { campo: "contraste", nombre: qsTr("Contraste"), de: -1 },
                { campo: "saturacion", nombre: qsTr("Saturación"), de: -1 },
                { campo: "temperatura", nombre: qsTr("Temperatura"), de: -1 },
                { campo: "tinte", nombre: qsTr("Tinte"), de: -1 },
                { campo: "desenfoque", nombre: qsTr("Desenfoque"), de: 0 },
                { campo: "enfoque", nombre: qsTr("Enfoque"), de: 0 },
                { campo: "vineta", nombre: qsTr("Viñeta"), de: 0 },
                { campo: "rojo", nombre: qsTr("Canal rojo"), de: -1 },
                { campo: "verde", nombre: qsTr("Canal verde"), de: -1 },
                { campo: "azul", nombre: qsTr("Canal azul"), de: -1 },
                { campo: "separacion", nombre: qsTr("Separar canales"), de: 0 },
                { campo: "mapa", nombre: qsTr("Mapa de degradado"), de: 0 }
            ]
            Deslizador {
                required property var modelData
                visible: !(raiz.esColor && (modelData.campo === "desenfoque" || modelData.campo === "enfoque" || modelData.campo === "separacion"))
                nombre: modelData.nombre
                valor: raiz.capa[modelData.campo] ?? 0
                de: modelData.de; a: 1; factor: 100; neutro: 0
                onCambio: v => Editor.cambiarCapa(modelData.campo, v)
            }
        }
        Rotulo { visible: (raiz.capa.mapa ?? 0) > 0; text: qsTr("Color de las sombras") }
        Colores { visible: (raiz.capa.mapa ?? 0) > 0; valor: raiz.capa.mapaOscuro ?? "black"; onCambio: c => Editor.cambiarCapa("mapaOscuro", c) }
        Rotulo { visible: (raiz.capa.mapa ?? 0) > 0; text: qsTr("Color de las luces") }
        Colores { visible: (raiz.capa.mapa ?? 0) > 0; valor: raiz.capa.mapaClaro ?? "white"; onCambio: c => Editor.cambiarCapa("mapaClaro", c) }
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Boton { text: qsTr("Blanco y negro"); Layout.fillWidth: true; onClicked: Editor.cambiarCapa("saturacion", -1) }
            Boton { text: qsTr("Restablecer"); Layout.fillWidth: true; onClicked: Editor.cambiarCapa("sinAjustes", true) }
        }
    }

    Plegable {
        visible: raiz.esMedio
        titulo: qsTr("Quitar un color de fondo")
        usado: raiz.capa.clave ?? false
        Interruptor { text: qsTr("Hacer transparente un color"); valor: raiz.capa.clave ?? false; onCambio: v => Editor.cambiarCapa("clave", v) }
        ColumnLayout {
            visible: raiz.capa.clave ?? false
            Layout.fillWidth: true
            spacing: 4
            RowLayout {
                spacing: 4
                Boton { text: qsTr("Verde"); Layout.fillWidth: true; onClicked: Editor.cambiarCapa("claveColor", "#00c83c") }
                Boton { text: qsTr("Azul"); Layout.fillWidth: true; onClicked: Editor.cambiarCapa("claveColor", "#0050dc") }
            }
            Colores { valor: raiz.capa.claveColor ?? "green"; onCambio: c => Editor.cambiarCapa("claveColor", c) }
            Deslizador { nombre: qsTr("Alcance"); valor: raiz.capa.claveAlcance ?? 0.35; factor: 100; unidad: "%"; neutro: 0.35; onCambio: v => Editor.cambiarCapa("claveAlcance", v) }
            Deslizador { nombre: qsTr("Suavidad"); valor: raiz.capa.claveSuavidad ?? 0.15; factor: 100; unidad: "%"; neutro: 0.15; onCambio: v => Editor.cambiarCapa("claveSuavidad", v) }
        }
    }

    Plegable {
        visible: raiz.esMedio || raiz.esColor || raiz.esAjuste
        titulo: qsTr("Forma, borde y sombra")
        usado: (raiz.capa.forma ?? 0) > 0 || (raiz.capa.esquinas ?? 0) > 0 || (raiz.capa.suavizado ?? 0) > 0 || (raiz.capa.borde ?? 0) > 0 || (raiz.capa.sombraCapa ?? 0) > 0
        Selector {
            model: Editor.formas
            currentIndex: raiz.capa.forma ?? 0
            Accessible.name: qsTr("Forma")
            onActivated: i => Editor.cambiarCapa("forma", i)
        }
        Deslizador { visible: raiz.capa.forma === 0; nombre: qsTr("Esquinas redondas"); valor: raiz.capa.esquinas ?? 0; factor: 100; unidad: "%"; neutro: 0; onCambio: v => Editor.cambiarCapa("esquinas", v) }
        Deslizador { nombre: qsTr("Orilla difusa"); valor: raiz.capa.suavizado ?? 0; factor: 100; unidad: "%"; neutro: 0; onCambio: v => Editor.cambiarCapa("suavizado", v) }
        Deslizador { nombre: qsTr("Borde"); valor: raiz.capa.borde ?? 0; a: 0.1; factor: 100; decimales: 1; unidad: "%"; neutro: 0; onCambio: v => Editor.cambiarCapa("borde", v) }
        Colores { visible: (raiz.capa.borde ?? 0) > 0; valor: raiz.capa.colorBorde ?? "white"; onCambio: c => Editor.cambiarCapa("colorBorde", c) }
        Deslizador { nombre: qsTr("Sombra"); valor: raiz.capa.sombraCapa ?? 0; factor: 100; unidad: "%"; neutro: 0; onCambio: v => Editor.cambiarCapa("sombraCapa", v) }
        Deslizador { visible: (raiz.capa.sombraCapa ?? 0) > 0; nombre: qsTr("Tamaño de la sombra"); valor: raiz.capa.tamanoSombra ?? 0.3; factor: 100; unidad: "%"; neutro: 0.3; onCambio: v => Editor.cambiarCapa("tamanoSombra", v) }
    }

    Plegable {
        visible: raiz.hay
        titulo: qsTr("Perspectiva")
        usado: [raiz.capa.inclinaX, raiz.capa.inclinaY, raiz.capa.sesgoX, raiz.capa.sesgoY].some(v => !!v)
        Deslizador { nombre: qsTr("Inclinar adelante y atrás"); valor: raiz.capa.inclinaX ?? 0; de: -85; a: 85; unidad: "°"; neutro: 0; onCambio: v => Editor.cambiarCapa("inclinaX", v) }
        Deslizador { nombre: qsTr("Inclinar a los lados"); valor: raiz.capa.inclinaY ?? 0; de: -85; a: 85; unidad: "°"; neutro: 0; onCambio: v => Editor.cambiarCapa("inclinaY", v) }
        Deslizador { nombre: qsTr("Sesgo horizontal"); valor: raiz.capa.sesgoX ?? 0; de: -60; a: 60; unidad: "°"; neutro: 0; onCambio: v => Editor.cambiarCapa("sesgoX", v) }
        Deslizador { nombre: qsTr("Sesgo vertical"); valor: raiz.capa.sesgoY ?? 0; de: -60; a: 60; unidad: "°"; neutro: 0; onCambio: v => Editor.cambiarCapa("sesgoY", v) }
    }

    Plegable {
        visible: raiz.hay
        titulo: raiz.esGrupo ? qsTr("Grupo") : qsTr("Fusión, máscara y grupo")
        usado: (raiz.capa.fusion ?? 0) > 0 || !!raiz.capa.mascara || !!raiz.capa.grupo
        Rotulo { visible: !raiz.esGrupo; text: qsTr("Modo de fusión") }
        Selector {
            visible: !raiz.esGrupo
            model: Editor.fusiones
            currentIndex: raiz.capa.fusion ?? 0
            Accessible.name: qsTr("Modo de fusión")
            onActivated: i => Editor.cambiarCapa("fusion", i)
        }
        Rotulo { visible: !raiz.esGrupo; text: qsTr("Mostrar solo dentro de") }
        Selector {
            visible: !raiz.esGrupo
            model: Editor.mascarasPosibles
            textRole: "nombre"
            currentIndex: Math.max(0, Editor.mascarasPosibles.findIndex(m => m.id === raiz.capa.mascara))
            Accessible.name: qsTr("Capa que sirve de máscara")
            onActivated: i => Editor.cambiarCapa("mascara", Editor.mascarasPosibles[i].id)
        }
        Interruptor { visible: !!raiz.capa.mascara; text: qsTr("Que la deforme en vez de recortarla"); valor: raiz.capa.mascaraDesplaza ?? false; onCambio: v => Editor.cambiarCapa("mascaraDesplaza", v) }
        Deslizador { visible: !!raiz.capa.mascara && (raiz.capa.mascaraDesplaza ?? false); nombre: qsTr("Cuánto la deforma"); valor: raiz.capa.desplaza ?? 0.3; factor: 100; unidad: "%"; neutro: 0.3; onCambio: v => Editor.cambiarCapa("desplaza", v) }
        Interruptor { visible: !!raiz.capa.mascara && !raiz.capa.mascaraDesplaza; text: qsTr("Usar la claridad de la máscara"); valor: raiz.capa.mascaraLuz ?? false; onCambio: v => Editor.cambiarCapa("mascaraLuz", v) }
        Interruptor { visible: !!raiz.capa.mascara; text: qsTr("Invertir la máscara"); valor: raiz.capa.mascaraInvertida ?? false; onCambio: v => Editor.cambiarCapa("mascaraInvertida", v) }
        Rotulo { text: qsTr("Se mueve con el grupo") }
        Selector {
            model: Editor.gruposPosibles
            textRole: "nombre"
            currentIndex: Math.max(0, Editor.gruposPosibles.findIndex(g => g.id === raiz.capa.grupo))
            Accessible.name: qsTr("Grupo")
            onActivated: i => Editor.cambiarCapa("grupo", Editor.gruposPosibles[i].id)
        }
    }

    Plegable {
        visible: raiz.hay && !raiz.esGrupo && !raiz.esAjuste
        titulo: qsTr("Botón interactivo")
        usado: (raiz.capa.accion ?? 0) > 0
        Rotulo { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Qué pasa al tocar esta capa cuando presentas el pase o lo exportas para el navegador.") }
        Selector { model: Editor.acciones; currentIndex: raiz.capa.accion ?? 0; Accessible.name: qsTr("Qué hace el botón"); onActivated: i => Editor.cambiarCapa("accion", i) }
        Selector {
            visible: raiz.capa.accion === 3
            model: Editor.nombresDiapositivas
            currentIndex: raiz.capa.destinoNumero ?? -1
            Accessible.name: qsTr("A qué diapositiva va")
            onActivated: i => Editor.cambiarCapa("destinoNumero", i)
        }
        TextField {
            visible: raiz.capa.accion === 4
            Layout.fillWidth: true
            implicitHeight: Tema.alto + 4
            text: raiz.capa.destino ?? ""
            placeholderText: "https://"
            placeholderTextColor: Tema.tenue
            color: Tema.texto
            font.pixelSize: Tema.letra
            inputMethodHints: Qt.ImhUrlCharactersOnly
            Accessible.name: qsTr("Dirección de la página")
            background: Rectangle { radius: Tema.radio; color: Tema.mesa; border.color: parent.activeFocus ? Tema.amarillo : Tema.borde }
            onTextEdited: Editor.cambiarCapa("destino", text)
        }
    }

    // ---------------------------------------------------------- Recorte
    Plegable {
        id: recorte
        visible: raiz.esMedio
        titulo: qsTr("Recorte")
        usado: r.width < 1 || r.height < 1
        readonly property rect r: raiz.capa.recorte ?? Qt.rect(0, 0, 1, 1)
        function fijar(i, s, d, b) { Editor.cambiarCapa("recorte", Qt.rect(i, s, Math.max(0.02, 1 - i - d), Math.max(0.02, 1 - s - b))) }
        readonly property real der: 1 - r.x - r.width
        readonly property real aba: 1 - r.y - r.height
        Deslizador { nombre: qsTr("Izquierda"); valor: recorte.r.x; a: 0.95; factor: 100; unidad: "%"; neutro: 0; onCambio: v => recorte.fijar(Math.min(v, 0.98 - recorte.der), recorte.r.y, recorte.der, recorte.aba) }
        Deslizador { nombre: qsTr("Derecha"); valor: recorte.der; a: 0.95; factor: 100; unidad: "%"; neutro: 0; onCambio: v => recorte.fijar(recorte.r.x, recorte.r.y, Math.min(v, 0.98 - recorte.r.x), recorte.aba) }
        Deslizador { nombre: qsTr("Arriba"); valor: recorte.r.y; a: 0.95; factor: 100; unidad: "%"; neutro: 0; onCambio: v => recorte.fijar(recorte.r.x, Math.min(v, 0.98 - recorte.aba), recorte.der, recorte.aba) }
        Deslizador { nombre: qsTr("Abajo"); valor: recorte.aba; a: 0.95; factor: 100; unidad: "%"; neutro: 0; onCambio: v => recorte.fijar(recorte.r.x, recorte.r.y, recorte.der, Math.min(v, 0.98 - recorte.r.y)) }
    }

    Plegable {
        visible: raiz.hay
        titulo: qsTr("Copiar a otras capas")
        Rotulo { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Copia el movimiento, el color, la forma y la perspectiva de esta capa.") }
        Boton { Layout.fillWidth: true; text: qsTr("Copiar"); onClicked: Editor.copiarAspecto() }
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Boton { Layout.fillWidth: true; text: qsTr("Pegar aquí"); enabled: Editor.hayAspecto; onClicked: Editor.pegarAspecto(false) }
            Boton { Layout.fillWidth: true; text: qsTr("Pegar en todas"); enabled: Editor.hayAspecto; onClicked: Editor.pegarAspecto(true) }
        }
    }

    // ---------------------------------------------------------- Video
    ColumnLayout {
        visible: raiz.esVideo
        Layout.fillWidth: true
        spacing: 4
        Seccion { text: qsTr("Video") }
        Deslizador { nombre: qsTr("Empieza en"); valor: raiz.capa.entrada ?? 0; a: raiz.capa.largo ?? 1; decimales: 1; unidad: "s"; onCambio: v => Editor.cambiarCapa("entrada", v) }
        Deslizador { nombre: qsTr("Termina en"); valor: raiz.capa.salida ?? 0; a: raiz.capa.largo ?? 1; decimales: 1; unidad: "s"; onCambio: v => Editor.cambiarCapa("salida", v) }
        Rotulo { text: qsTr("Velocidad") }
        Flow {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: [0.25, 0.5, 1, 1.5, 2, 4]
                Boton {
                    required property real modelData
                    text: modelData + "×"
                    checked: raiz.capa.velocidad === modelData
                    onClicked: Editor.cambiarCapa("velocidad", modelData)
                }
            }
        }
        Deslizador { nombre: qsTr("Velocidad exacta"); valor: raiz.capa.velocidad ?? 1; de: 0.1; a: 10; decimales: 2; unidad: "×"; neutro: 1; onCambio: v => Editor.cambiarCapa("velocidad", v) }
        Deslizador { visible: raiz.capa.animada ?? false; nombre: qsTr("Ritmo en este momento"); valor: raiz.capa.ritmo ?? 1; de: 0; a: 4; decimales: 2; unidad: "×"; neutro: 1; onCambio: v => Editor.cambiarCapa("ritmo", v) }
        Interruptor { text: qsTr("Suavizar la cámara lenta"); valor: raiz.capa.mezclarCuadros ?? false; onCambio: v => Editor.cambiarCapa("mezclarCuadros", v) }
        Boton { Layout.fillWidth: true; text: qsTr("Congelar aquí un segundo"); onClicked: Editor.congelarVideo(1) }
        Deslizador { visible: raiz.capa.conSonido ?? false; enabled: !raiz.capa.silencio; nombre: qsTr("Volumen"); valor: raiz.capa.volumen ?? 1; a: 2; factor: 100; unidad: "%"; neutro: 1; onCambio: v => Editor.cambiarCapa("volumen", v) }
        Interruptor { visible: raiz.capa.conSonido ?? false; text: qsTr("Sin sonido"); valor: raiz.capa.silencio ?? false; onCambio: v => Editor.cambiarCapa("silencio", v) }
    }
}
