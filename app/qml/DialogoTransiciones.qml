// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

Galeria {
    id: raiz
    readonly property var ficha: Editor.diapositiva
    titulo: baja ? "" : qsTr("Transiciones")
    clase: "transicion"
    opciones: Editor.transiciones.filter(t => t.id !== "corte")
    cuadros: 24
    elegida: ficha.transicion ?? ""
    onElegir: id => Editor.cambiarDiapositiva("transicion", id)

    cabecera: Rotulo {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: Editor.actual > 0 ? qsTr("Elige cómo se pasa de la diapositiva %1 a la %2.").arg(Editor.actual).arg(Editor.actual + 1)
                                : qsTr("La primera diapositiva no lleva transición. Elige otra en la tira de abajo, o usa una en todo el pase.")
    }
    Deslizador { Layout.fillWidth: true; enabled: raiz.ficha.transicion !== "corte"; nombre: qsTr("Duración"); valor: raiz.ficha.duracionTransicion ?? 1; de: 0.1; a: 5; decimales: 1; unidad: "s"; neutro: 1; onCambio: v => Editor.cambiarDiapositiva("duracionTransicion", v) }
    Flow {
        Layout.fillWidth: true
        spacing: 6
        Boton { text: qsTr("Una distinta en cada foto"); ayuda: qsTr("Reparte todas las transiciones en el pase, en otro orden cada vez"); enabled: Editor.cuenta > 1; onClicked: { raiz.close(); Editor.variarTransiciones() } }
        Boton { text: qsTr("Usar esta en todo el pase"); enabled: Editor.cuenta > 1; onClicked: { raiz.close(); Editor.aplicarATodas("transicion") } }
        Boton { text: qsTr("Sin transición"); checked: raiz.elegida === "corte"; onClicked: Editor.cambiarDiapositiva("transicion", "corte") }
        Boton { principal: true; icono: "reproducir"; text: qsTr("Verla en el pase"); enabled: Editor.actual > 0; onClicked: { raiz.close(); Editor.probarTransicion() } }
    }
}
