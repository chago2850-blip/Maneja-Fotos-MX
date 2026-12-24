// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Cuadro {
    id: raiz
    signal elegido()
    property string tipo: "ntsc"
    titulo: qsTr("Crear un disco")

    Flow {
        Layout.fillWidth: true
        spacing: 5
        Repeater {
            model: [[qsTr("DVD para América (NTSC)"), "ntsc"], [qsTr("DVD para Europa (PAL)"), "pal"]].concat(Editor.movil ? [] : [["Blu-ray / AVCHD", "bluray"]])
            Boton {
                required property var modelData
                text: modelData[0]
                checked: raiz.tipo === modelData[1]
                onClicked: raiz.tipo = modelData[1]
            }
        }
    }
    Rotulo {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: raiz.tipo === "bluray"
              ? qsTr("Se crea una carpeta con el pase en alta definición. Grábala con tu programa de discos, o copia lo que trae adentro a una memoria USB.")
              : qsTr("Se crea una imagen ISO. En Windows y Mac puedes grabarla con clic derecho sobre el archivo. Un DVD tiene menos resolución que tu pantalla.")
    }
    Rotulo {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("El disco empieza solo y tiene un capítulo por diapositiva, para saltar con el control remoto.")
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
