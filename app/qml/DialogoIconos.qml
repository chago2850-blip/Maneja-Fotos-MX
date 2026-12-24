// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Shapes

// Elige un icono: agrega una capa nueva, o cambia el de la capa elegida.
Cuadro {
    id: raiz
    property bool cambiar
    titulo: cambiar ? qsTr("Cambiar icono") : qsTr("Agregar icono")
    function pedir(cambio) {
        cambiar = cambio
        open()
    }
    Grid {
        id: rejilla
        Layout.fillWidth: true
        columns: Math.max(3, Math.floor(width / 76))
        spacing: 5
        Repeater {
            model: Editor.iconos
            AbstractButton {
                id: opcion
                required property var modelData
                width: (rejilla.width - (rejilla.columns - 1) * rejilla.spacing) / rejilla.columns
                height: 66
                Accessible.name: modelData.nombre
                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: modelData.nombre
                background: Rectangle {
                    radius: Tema.radio
                    color: opcion.hovered || opcion.down ? Tema.realce : Tema.mesa
                    border.width: opcion.visualFocus ? 2 : 0
                    border.color: Tema.amarillo
                }
                contentItem: Item {
                    Shape {
                        anchors.centerIn: parent
                        width: 24
                        height: 24
                        scale: 1.5
                        preferredRendererType: Shape.CurveRenderer
                        ShapePath {
                            fillRule: ShapePath.OddEvenFill
                            fillColor: Tema.crema
                            strokeWidth: -1
                            PathSvg { path: opcion.modelData.trazo }
                        }
                    }
                }
                onClicked: {
                    if (raiz.cambiar)
                        Editor.cambiarCapa("icono", modelData.id)
                    else
                        Editor.agregarIcono(modelData.id)
                    raiz.close()
                }
            }
        }
    }
}
