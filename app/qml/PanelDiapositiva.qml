// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: raiz
    signal pedirMarca()
    readonly property var ficha: Editor.diapositiva
    readonly property bool hay: ficha.duracion !== undefined
    readonly property var marca: Editor.marca
    readonly property bool conMarca: marca.nombre !== undefined
    spacing: 8

    Rotulo {
        visible: !raiz.hay
        Layout.fillWidth: true
        text: qsTr("Agrega fotos para empezar.")
    }
    ColumnLayout {
        visible: raiz.hay
        Layout.fillWidth: true
        spacing: 8
        RowLayout {
            Boton { icono: "duplicar"; text: qsTr("Duplicar"); Layout.fillWidth: true; onClicked: Editor.duplicarDiapositiva() }
            Boton { icono: "borrar"; text: qsTr("Quitar"); Layout.fillWidth: true; onClicked: Editor.quitarDiapositiva() }
        }
        Deslizador { nombre: qsTr("Duración"); valor: raiz.ficha.duracion ?? 0; de: 0.5; a: Math.max(20, valor); decimales: 1; unidad: "s"; neutro: 5; onCambio: v => Editor.cambiarDiapositiva("duracion", v) }
        Boton { text: qsTr("Usar esta duración en todas las fotos"); Layout.fillWidth: true; enabled: Editor.cuenta > 1; onClicked: Editor.aplicarATodas("duracion") }

        Seccion { text: qsTr("Estilo de la foto") }
        Grid {
            id: estilos
            property int ultimo: 0
            Layout.fillWidth: true
            columns: Math.max(2, Math.floor(width / 128))
            spacing: 5
            Repeater {
                model: [qsTr("Sencilla"), qsTr("Fondo suave"), qsTr("Marco"), qsTr("Instantánea"), qsTr("Círculo"), qsTr("Cine")]
                Boton {
                    required property string modelData
                    required property int index
                    width: (estilos.width - (estilos.columns - 1) * estilos.spacing) / estilos.columns
                    text: modelData
                    onClicked: { estilos.ultimo = index; Editor.darEstiloFoto(index, false) }
                }
            }
        }
        Boton { text: qsTr("Usar el último estilo en todas"); Layout.fillWidth: true; enabled: Editor.cuenta > 1; onClicked: Editor.darEstiloFoto(estilos.ultimo, true) }

        Seccion { text: qsTr("Transición de entrada") }
        Rotulo {
            visible: Editor.actual === 0
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("La primera diapositiva no lleva transición. Se guarda por si la mueves.")
        }
        Grid {
            id: rejilla
            Layout.fillWidth: true
            columns: Math.max(2, Math.floor(width / 128))
            spacing: 5
            Repeater {
                model: Editor.transiciones
                Boton {
                    required property var modelData
                    width: (rejilla.width - (rejilla.columns - 1) * rejilla.spacing) / rejilla.columns
                    text: modelData.nombre
                    checked: raiz.ficha.transicion === modelData.id
                    onClicked: Editor.cambiarDiapositiva("transicion", modelData.id)
                }
            }
        }
        Deslizador { enabled: raiz.ficha.transicion !== "corte"; nombre: qsTr("Duración"); valor: raiz.ficha.duracionTransicion ?? 1; de: 0.1; a: 5; decimales: 1; unidad: "s"; neutro: 1; onCambio: v => Editor.cambiarDiapositiva("duracionTransicion", v) }
        Rotulo {
            visible: Editor.actual > 0 && raiz.ficha.transicion !== "corte" && raiz.ficha.solape < raiz.ficha.duracionTransicion - 0.01
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Aquí durará %1 s: no puede pasar de la mitad de las diapositivas vecinas.").arg((raiz.ficha.solape ?? 0).toFixed(1))
        }
        Boton { text: qsTr("Usar esta transición en todas"); Layout.fillWidth: true; enabled: Editor.cuenta > 1; onClicked: Editor.aplicarATodas("transicion") }

        Seccion { text: qsTr("Color de fondo") }
        Colores {
            valor: raiz.ficha.fondo ?? "black"
            onCambio: c => Editor.cambiarDiapositiva("fondo", c)
        }

        Seccion { text: qsTr("Movimiento de todas las fotos") }
        RowLayout {
            Boton { text: qsTr("Variado"); Layout.fillWidth: true; onClicked: Editor.movimientoATodas("variado") }
            Boton { text: qsTr("Acercar"); Layout.fillWidth: true; onClicked: Editor.movimientoATodas("acercar") }
            Boton { text: qsTr("Quieto"); Layout.fillWidth: true; onClicked: Editor.movimientoATodas("quieto") }
        }

        Seccion { text: qsTr("Tu marca o logotipo") }
        Rotulo {
            visible: !raiz.conMarca
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Es opcional y se ve en todo el pase. La app nunca agrega una marca propia.")
        }
        Boton { icono: "foto"; text: raiz.conMarca ? qsTr("Cambiar imagen") : qsTr("Elegir imagen"); Layout.fillWidth: true; onClicked: raiz.pedirMarca() }
        ColumnLayout {
            visible: raiz.conMarca
            Layout.fillWidth: true
            spacing: 8
            Grid {
                Layout.alignment: Qt.AlignHCenter
                columns: 3
                spacing: 4
                Repeater {
                    model: [qsTr("Arriba a la izquierda"), qsTr("Arriba al centro"), qsTr("Arriba a la derecha"),
                            qsTr("A la izquierda"), qsTr("Al centro"), qsTr("A la derecha"),
                            qsTr("Abajo a la izquierda"), qsTr("Abajo al centro"), qsTr("Abajo a la derecha")]
                    Boton {
                        required property string modelData
                        required property int index
                        width: Tema.tactil ? 64 : 48
                        height: Tema.tactil ? 44 : 28
                        ayuda: modelData
                        checked: raiz.marca.lugar === index
                        onClicked: Editor.cambiarMarca("lugar", index)
                    }
                }
            }
            Deslizador { nombre: qsTr("Tamaño"); valor: raiz.marca.tamano ?? 0.15; de: 0.02; a: 1; factor: 100; unidad: "%"; neutro: 0.15; onCambio: v => Editor.cambiarMarca("tamano", v) }
            Deslizador { nombre: qsTr("Distancia a la orilla"); valor: raiz.marca.margen ?? 0.03; a: 0.2; factor: 100; decimales: 1; unidad: "%"; neutro: 0.03; onCambio: v => Editor.cambiarMarca("margen", v) }
            Deslizador { nombre: qsTr("Opacidad"); valor: raiz.marca.opacidad ?? 0.7; factor: 100; unidad: "%"; neutro: 0.7; onCambio: v => Editor.cambiarMarca("opacidad", v) }
            Boton { icono: "borrar"; text: qsTr("Quitar marca"); Layout.fillWidth: true; onClicked: Editor.quitarMarca() }
        }
    }
}
