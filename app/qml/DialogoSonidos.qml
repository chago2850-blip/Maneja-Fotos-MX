// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

Cuadro {
    id: raiz
    titulo: qsTr("Efectos de sonido")
        Rotulo {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("El sonido se agrega donde está el cursor, en %1. Después puedes moverlo y cambiar su volumen.").arg(Editor.reloj(Editor.posicion))
        }
        Repeater {
            model: [false, true]
            ColumnLayout {
                id: tipo
                required property bool modelData
                Layout.fillWidth: true
                spacing: 6
                Seccion { text: tipo.modelData ? qsTr("Ambientes, se repiten hasta el final") : qsTr("Efectos") }
                Grid {
                    id: rejilla
                    Layout.fillWidth: true
                    columns: Math.max(2, Math.floor(width / 120))
                    spacing: 5
                    Repeater {
                        model: Editor.sonidos.filter(s => s.ambiente === tipo.modelData)
                        Boton {
                            required property var modelData
                            width: (rejilla.width - (rejilla.columns - 1) * rejilla.spacing) / rejilla.columns
                            text: modelData.nombre
                            onClicked: {
                                Editor.agregarSonido(modelData.id)
                                raiz.close()
                            }
                        }
                    }
                }
            }
        }
}
