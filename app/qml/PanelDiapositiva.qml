// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: raiz
    signal pedirMarca()
    signal pedirTransiciones()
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

        Interruptor { text: qsTr("Al presentar, esperar un clic para seguir"); valor: raiz.ficha.espera ?? false; onCambio: v => Editor.cambiarDiapositiva("espera", v) }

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

        Plegable {
            titulo: qsTr("Tus estilos")
            Rotulo { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Arregla una diapositiva a tu gusto y guarda su diseño para usarlo con otras fotos.") }
            Repeater {
                model: Editor.estilosPropios
                RowLayout {
                    id: propio
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 4
                    Boton { Layout.fillWidth: true; text: propio.modelData.nombre; onClicked: Editor.usarEstilo(propio.modelData.id, false) }
                    Boton { text: qsTr("En todas"); onClicked: Editor.usarEstilo(propio.modelData.id, true) }
                    Boton { plano: true; icono: "borrar"; ayuda: qsTr("Borrar estilo"); onClicked: Editor.borrarEstilo(propio.modelData.id) }
                }
            }
            Guardar { ejemplo: qsTr("Nombre de tu estilo"); onGuardar: n => Editor.guardarEstilo(n) }
        }

        Seccion { text: qsTr("Transición de entrada") }
        Rotulo {
            visible: Editor.actual === 0
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("La primera diapositiva no lleva transición. Se guarda por si la mueves.")
        }
        Boton {
            Layout.fillWidth: true
            principal: true
            text: qsTr("Elegir entre %1 transiciones").arg(Editor.transiciones.length - 1)
            onClicked: raiz.pedirTransiciones()
        }
        RowLayout {
            spacing: 4
            Selector {
                Layout.fillWidth: true
                readonly property var lista: Editor.transiciones.concat(raiz.ficha.transicion === "propia" ? [{ id: "propia", nombre: qsTr("La tuya") }] : [])
                model: lista.map(t => t.nombre)
                currentIndex: lista.findIndex(t => t.id === raiz.ficha.transicion)
                Accessible.name: qsTr("Transición")
                onActivated: i => Editor.cambiarDiapositiva("transicion", lista[i].id)
            }
            Boton { icono: "reproducir"; ayuda: qsTr("Verla en el pase"); enabled: Editor.actual > 0; onClicked: Editor.probarTransicion() }
        }
        Deslizador { enabled: raiz.ficha.transicion !== "corte"; nombre: qsTr("Duración"); valor: raiz.ficha.duracionTransicion ?? 1; de: 0.1; a: 5; decimales: 1; unidad: "s"; neutro: 1; onCambio: v => Editor.cambiarDiapositiva("duracionTransicion", v) }
        Rotulo {
            visible: Editor.actual > 0 && raiz.ficha.transicion !== "corte" && raiz.ficha.solape < raiz.ficha.duracionTransicion - 0.01
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Aquí durará %1 s: no puede pasar de la mitad de las diapositivas vecinas.").arg((raiz.ficha.solape ?? 0).toFixed(1))
        }
        Plegable {
            id: crear
            readonly property var t: raiz.ficha.propia ?? ({})
            readonly property bool propia: raiz.ficha.transicion === "propia"
            readonly property bool conAngulo: [2, 4, 5].includes(t.cortina)
            titulo: qsTr("Tus transiciones")
            usado: propia
            Repeater {
                model: Editor.transicionesPropias
                RowLayout {
                    id: guardada
                    required property string modelData
                    required property int index
                    Layout.fillWidth: true
                    spacing: 4
                    Boton { Layout.fillWidth: true; text: guardada.modelData; checked: crear.propia && crear.t.nombre === guardada.modelData; onClicked: Editor.usarTransicion(guardada.index) }
                    Boton { plano: true; icono: "borrar"; ayuda: qsTr("Quitar de tu lista"); onClicked: Editor.borrarTransicion(guardada.index) }
                }
            }
            Boton { visible: !crear.propia; Layout.fillWidth: true; text: qsTr("Crear una transición"); onClicked: Editor.cambiarTransicion("", 0) }
            ColumnLayout {
                visible: crear.propia
                Layout.fillWidth: true
                spacing: 4
                Boton { Layout.fillWidth: true; icono: "reproducir"; text: qsTr("Probarla"); enabled: Editor.actual > 0; onClicked: Editor.probarTransicion() }
                Rotulo { text: qsTr("Cómo se descubre la imagen que entra") }
                Selector { model: Editor.cortinas; currentIndex: crear.t.cortina ?? 0; Accessible.name: qsTr("Cortina"); onActivated: i => Editor.cambiarTransicion("cortina", i) }
                Deslizador { visible: crear.conAngulo; nombre: qsTr("Ángulo"); valor: crear.t.angulo ?? 0; de: -180; a: 180; unidad: "°"; neutro: 0; onCambio: v => Editor.cambiarTransicion("angulo", v) }
                Deslizador { visible: (crear.t.cortina ?? 0) > 1; nombre: qsTr("Orilla difusa"); valor: crear.t.suavidad ?? 0.15; factor: 100; unidad: "%"; neutro: 0.15; onCambio: v => Editor.cambiarTransicion("suavidad", v) }
                Deslizador { visible: (crear.t.cortina ?? 0) > 1 && crear.t.cortina < 6; nombre: qsTr("Repeticiones"); valor: crear.t.repetir ?? 1; de: 1; a: 20; neutro: 1; onCambio: v => Editor.cambiarTransicion("repetir", Math.round(v)) }
                Repeater {
                    model: [["entra", qsTr("De dónde viene la que entra")], ["sale", qsTr("A dónde va la que sale")]]
                    ColumnLayout {
                        id: viaje
                        required property var modelData
                        readonly property var datos: crear.t[modelData[0]] ?? ({})
                        Layout.fillWidth: true
                        spacing: 2
                        Seccion { text: viaje.modelData[1] }
                        Deslizador { nombre: qsTr("Horizontal"); valor: viaje.datos.x ?? 0; de: -1; a: 1; factor: 100; unidad: "%"; neutro: 0; onCambio: v => Editor.cambiarTransicion(viaje.modelData[0] + ".x", v) }
                        Deslizador { nombre: qsTr("Vertical"); valor: viaje.datos.y ?? 0; de: -1; a: 1; factor: 100; unidad: "%"; neutro: 0; onCambio: v => Editor.cambiarTransicion(viaje.modelData[0] + ".y", v) }
                        Deslizador { nombre: qsTr("Escala"); valor: viaje.datos.escala ?? 1; de: 0; a: 4; factor: 100; unidad: "%"; neutro: 1; onCambio: v => Editor.cambiarTransicion(viaje.modelData[0] + ".escala", v) }
                        Deslizador { nombre: qsTr("Giro"); valor: viaje.datos.giro ?? 0; de: -360; a: 360; unidad: "°"; neutro: 0; onCambio: v => Editor.cambiarTransicion(viaje.modelData[0] + ".giro", v) }
                    }
                }
                Guardar { ejemplo: qsTr("Nombre de tu transición"); onGuardar: n => Editor.guardarTransicion(n) }
            }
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
