// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Cuadro {
    id: raiz
    signal elegido()
    property int alto: 1080
    property string formato: "jpg"
    titulo: qsTr("Exportar imágenes")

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
    Rotulo { text: qsTr("Formato") }
    Flow {
        Layout.fillWidth: true
        spacing: 5
        Repeater {
            model: [["JPG", "jpg"], [qsTr("PNG, sin pérdida"), "png"]]
            Boton {
                required property var modelData
                text: modelData[0]
                checked: raiz.formato === modelData[1]
                onClicked: raiz.formato = modelData[1]
            }
        }
    }
    Rotulo {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: Editor.movil ? qsTr("Se guarda una imagen por diapositiva en un archivo ZIP.")
                           : qsTr("Se guarda una imagen por diapositiva en una carpeta nueva.")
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
                raiz.elegido()
            }
        }
    }
}
