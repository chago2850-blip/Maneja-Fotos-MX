// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Ventana grande con muestras en movimiento hechas con las fotos del pase. Lo que se agrega dentro va debajo.
Cuadro {
    id: raiz
    required property string clase
    required property var opciones // cada una con id, nombre y, si acaso, nota
    required property int cuadros
    property string elegida
    property alias cabecera: arriba.data
    property int anchoCelda: 200
    property int altoPie: 30
    property real proporcion: Editor.lienzo.width / Editor.lienzo.height
    readonly property bool baja: height < 480 // en un teléfono acostado las muestras necesitan todo el alto
    signal elegir(string id)
    width: Math.min(920, parent.width - (Tema.tactil ? 16 : 48))
    height: Math.min(760, parent.height - (Tema.tactil ? 16 : 48))
    onAboutToShow: Editor.prepararMuestras()

    ColumnLayout { id: arriba; Layout.fillWidth: true; visible: children.length > 0 }
    GridView {
        id: rejilla
        visible: raiz.opciones.length > 0
        property int reloj
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 90
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        readonly property int columnas: Math.max(2, Math.floor((width - 10) / (raiz.baja ? 120 : raiz.anchoCelda)))
        cellWidth: Math.floor((width - 10) / columnas)
        cellHeight: Math.round((cellWidth - 8) / Math.max(raiz.proporcion, 1.2)) + (raiz.baja ? 30 : raiz.altoPie) + 8
        model: raiz.visible ? raiz.opciones : []
        delegate: Item {
            id: celda
            required property var modelData
            width: rejilla.cellWidth
            height: rejilla.cellHeight
            Muestra {
                width: parent.width - 8
                height: parent.height - 8
                clase: raiz.clase
                cual: celda.modelData.id
                cuadros: raiz.cuadros
                reloj: rejilla.reloj
                proporcion: raiz.proporcion
                text: celda.modelData.nombre
                nota: raiz.baja ? "" : celda.modelData.nota ?? ""
                checked: raiz.elegida === cual
                onClicked: raiz.elegir(cual)
            }
        }
        Timer { interval: 90; repeat: true; running: raiz.opened; onTriggered: rejilla.reloj++ }
    }
}
