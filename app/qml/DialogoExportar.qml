// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Cuadro {
    id: raiz
    signal elegido(int alto, int calidad, bool rapido)
    property int alto: 1080
    property int calidad: 20
    // En el teléfono x264 tarda y calienta; en la computadora conviene la mejor calidad.
    property bool rapido: Editor.movil
    titulo: qsTr("Exportar video")

    Rotulo { text: qsTr("Resolución") }
    Flow {
        Layout.fillWidth: true
        spacing: 5
        Repeater {
            model: [["720p", 720], ["1080p", 1080], ["1440p", 1440], ["4K", 2160], ["8K", 4320]]
            Boton {
                required property var modelData
                text: modelData[0]
                checked: raiz.alto === modelData[1]
                onClicked: raiz.alto = modelData[1]
            }
        }
    }
    Rotulo { text: qsTr("Calidad") }
    Flow {
        Layout.fillWidth: true
        spacing: 5
        Repeater {
            model: [[qsTr("Archivo ligero"), 26], [qsTr("Buena"), 20], [qsTr("Máxima"), 14]]
            Boton {
                required property var modelData
                text: modelData[0]
                checked: raiz.calidad === modelData[1]
                onClicked: raiz.calidad = modelData[1]
            }
        }
    }
    Rotulo { text: qsTr("Cuadros por segundo") }
    Flow {
        Layout.fillWidth: true
        spacing: 5
        Repeater {
            model: [24, 25, 30, 50, 60]
            Boton {
                required property int modelData
                text: modelData
                checked: Math.abs(Editor.cuadros - modelData) < 0.01
                onClicked: if (!checked) Editor.cambiarCuadros(modelData, 1)
            }
        }
    }
    Interruptor {
        text: Editor.movil ? qsTr("Usar el codificador del teléfono") : qsTr("Usar la tarjeta gráfica")
        valor: raiz.rapido
        onCambio: v => raiz.rapido = v
    }
    Rotulo {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: raiz.rapido ? qsTr("Es más rápido. Si tu equipo no lo permite, se usa el procesador.")
                          : qsTr("Se usa el procesador: tarda más y da la mejor calidad para el mismo tamaño.")
    }
    Rotulo {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("MP4 con H.264 y AAC, %1 de duración, sin marca de agua.").arg(Editor.reloj(Editor.duracion))
    }
    RowLayout {
        Layout.topMargin: 6
        Layout.alignment: Qt.AlignRight
        Boton { text: qsTr("Cancelar"); onClicked: raiz.close() }
        Boton {
            principal: true
            text: qsTr("Elegir dónde guardarlo")
            onClicked: {
                raiz.close()
                raiz.elegido(raiz.alto, raiz.calidad, raiz.rapido)
            }
        }
    }
}
