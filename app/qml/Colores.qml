// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

RowLayout {
    id: raiz
    property color valor
    property var muestras: ["#FFFFFF", "#000000", "#FFF6E5", "#FFC93C", "#D81E72", "#3A1029"]
    signal cambio(color c)
    spacing: 6
    Repeater {
        model: raiz.muestras
        AbstractButton {
            id: muestra
            required property string modelData
            implicitWidth: Tema.tactil ? 34 : 24
            implicitHeight: implicitWidth
            Accessible.name: modelData
            onClicked: raiz.cambio(modelData)
            background: Rectangle {
                radius: width / 2
                color: muestra.modelData
                border.width: Qt.colorEqual(raiz.valor, muestra.modelData) || muestra.visualFocus ? 3 : 1
                border.color: border.width > 1 ? Tema.amarillo : Tema.borde
            }
        }
    }
    Boton {
        text: qsTr("Otro")
        onClicked: dialogo.open()
    }
    ColorDialog {
        id: dialogo
        selectedColor: raiz.valor
        onAccepted: raiz.cambio(selectedColor)
    }
}
