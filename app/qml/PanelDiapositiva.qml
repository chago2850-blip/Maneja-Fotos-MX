// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: raiz
    readonly property var ficha: Editor.diapositiva
    readonly property bool hay: ficha.duracion !== undefined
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
    }
}
