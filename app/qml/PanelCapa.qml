// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: raiz
    signal pedirCapa()
    readonly property var capa: Editor.capa
    readonly property bool hay: capa.tipo !== undefined
    readonly property bool esTexto: capa.tipo === 2
    readonly property bool esVideo: capa.tipo === 1
    spacing: 8

    RowLayout {
        Layout.fillWidth: true
        Boton {
            icono: "foto"
            text: qsTr("Imagen o video")
            enabled: Editor.cuenta > 0
            Layout.fillWidth: true
            onClicked: raiz.pedirCapa()
        }
        Boton {
            icono: "texto"
            text: qsTr("Título")
            Layout.fillWidth: true
            onClicked: Editor.agregarTexto(qsTr("Escribe aquí"))
        }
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
                    Layout.leftMargin: 10
                    Layout.rightMargin: 6
                    nombre: fila.ficha.falta ? "alerta" : fila.ficha.tipo === "imagen" ? "foto" : fila.ficha.tipo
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
        ScrollView {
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
        Selector {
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
            nombre: qsTr("Tamaño de letra")
            valor: raiz.capa.tamano ?? 0.1
            de: 0.02; a: 0.5; factor: 100; decimales: 1; unidad: "%"
            onCambio: v => Editor.cambiarCapa("tamano", v)
        }
        Interruptor { text: qsTr("Sombra"); valor: raiz.capa.sombra ?? false; onCambio: v => Editor.cambiarCapa("sombra", v) }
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
    RowLayout {
        visible: raiz.hay && raiz.capa.animada
        Layout.fillWidth: true
        spacing: 4
        Boton { text: qsTr("Al inicio"); Layout.fillWidth: true; checked: Editor.estado === 0; onClicked: Editor.estado = 0 }
        Boton { text: qsTr("Al final"); Layout.fillWidth: true; checked: Editor.estado === 1; onClicked: Editor.estado = 1 }
    }

    // ---------------------------------------------------------- Posición
    ColumnLayout {
        visible: raiz.hay
        Layout.fillWidth: true
        spacing: 4
        Seccion { text: qsTr("Tamaño y posición") }
        RowLayout {
            visible: !raiz.esTexto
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

    // ---------------------------------------------------------- Recorte
    ColumnLayout {
        id: recorte
        visible: raiz.hay && !raiz.esTexto
        Layout.fillWidth: true
        spacing: 4
        readonly property rect r: raiz.capa.recorte ?? Qt.rect(0, 0, 1, 1)
        function fijar(i, s, d, b) { Editor.cambiarCapa("recorte", Qt.rect(i, s, Math.max(0.02, 1 - i - d), Math.max(0.02, 1 - s - b))) }
        readonly property real der: 1 - r.x - r.width
        readonly property real aba: 1 - r.y - r.height
        Seccion { text: qsTr("Recorte") }
        Deslizador { nombre: qsTr("Izquierda"); valor: recorte.r.x; a: 0.95; factor: 100; unidad: "%"; neutro: 0; onCambio: v => recorte.fijar(Math.min(v, 0.98 - recorte.der), recorte.r.y, recorte.der, recorte.aba) }
        Deslizador { nombre: qsTr("Derecha"); valor: recorte.der; a: 0.95; factor: 100; unidad: "%"; neutro: 0; onCambio: v => recorte.fijar(recorte.r.x, recorte.r.y, Math.min(v, 0.98 - recorte.r.x), recorte.aba) }
        Deslizador { nombre: qsTr("Arriba"); valor: recorte.r.y; a: 0.95; factor: 100; unidad: "%"; neutro: 0; onCambio: v => recorte.fijar(recorte.r.x, Math.min(v, 0.98 - recorte.aba), recorte.der, recorte.aba) }
        Deslizador { nombre: qsTr("Abajo"); valor: recorte.aba; a: 0.95; factor: 100; unidad: "%"; neutro: 0; onCambio: v => recorte.fijar(recorte.r.x, recorte.r.y, recorte.der, Math.min(v, 0.98 - recorte.r.y)) }
    }

    // ---------------------------------------------------------- Video
    ColumnLayout {
        visible: raiz.esVideo
        Layout.fillWidth: true
        spacing: 4
        Seccion { text: qsTr("Video") }
        Deslizador { nombre: qsTr("Empieza en"); valor: raiz.capa.entrada ?? 0; a: raiz.capa.largo ?? 1; decimales: 1; unidad: "s"; onCambio: v => Editor.cambiarCapa("entrada", v) }
        Deslizador { nombre: qsTr("Termina en"); valor: raiz.capa.salida ?? 0; a: raiz.capa.largo ?? 1; decimales: 1; unidad: "s"; onCambio: v => Editor.cambiarCapa("salida", v) }
        Deslizador { visible: raiz.capa.conSonido ?? false; enabled: !raiz.capa.silencio; nombre: qsTr("Volumen"); valor: raiz.capa.volumen ?? 1; a: 2; factor: 100; unidad: "%"; neutro: 1; onCambio: v => Editor.cambiarCapa("volumen", v) }
        Interruptor { visible: raiz.capa.conSonido ?? false; text: qsTr("Sin sonido"); valor: raiz.capa.silencio ?? false; onCambio: v => Editor.cambiarCapa("silencio", v) }
    }
}
