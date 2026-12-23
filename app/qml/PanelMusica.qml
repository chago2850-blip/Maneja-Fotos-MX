// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: raiz
    signal pedirMusica()
    readonly property var pista: Editor.musica
    readonly property bool hay: pista.nombre !== undefined
    spacing: 8

    Boton {
        icono: "musica"
        text: raiz.hay ? qsTr("Cambiar canción") : qsTr("Elegir canción")
        Layout.fillWidth: true
        onClicked: raiz.pedirMusica()
    }
    ColumnLayout {
        visible: raiz.hay
        Layout.fillWidth: true
        spacing: 8
        Seccion { text: raiz.pista.nombre ?? "" }
        Rotulo {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: raiz.pista.falta ? Tema.amarillo : Tema.tenue
            text: raiz.pista.falta ? qsTr("No se encuentra el archivo de esta canción.")
                                   : qsTr("La canción dura %1 y el pase, %2.").arg(Editor.reloj(raiz.pista.duracion ?? 0)).arg(Editor.reloj(Editor.duracion))
        }
        Boton {
            text: qsTr("Ajustar el pase a la canción")
            Layout.fillWidth: true
            enabled: Editor.cuenta > 0
            onClicked: Editor.ajustarAMusica()
        }
        Deslizador { nombre: qsTr("Volumen"); valor: raiz.pista.volumen ?? 1; a: 2; factor: 100; unidad: "%"; neutro: 1; onCambio: v => Editor.cambiarMusica("volumen", v) }
        Deslizador { nombre: qsTr("Empieza en"); valor: raiz.pista.entrada ?? 0; a: Math.max(1, (raiz.pista.largo ?? 1) - 1); decimales: 1; unidad: "s"; neutro: 0; onCambio: v => Editor.cambiarMusica("entrada", v) }
        Deslizador { nombre: qsTr("Entrada suave"); valor: raiz.pista.subida ?? 0; a: 10; decimales: 1; unidad: "s"; onCambio: v => Editor.cambiarMusica("subida", v) }
        Deslizador { nombre: qsTr("Salida suave"); valor: raiz.pista.bajada ?? 0; a: 10; decimales: 1; unidad: "s"; onCambio: v => Editor.cambiarMusica("bajada", v) }
        Interruptor { text: qsTr("Repetir si termina antes"); valor: raiz.pista.repetir ?? false; onCambio: v => Editor.cambiarMusica("repetir", v) }
        Boton { icono: "borrar"; text: qsTr("Quitar canción"); Layout.fillWidth: true; onClicked: Editor.quitarMusica() }
    }
}
