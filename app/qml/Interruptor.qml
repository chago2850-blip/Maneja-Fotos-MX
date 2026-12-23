// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Switch {
    id: raiz
    property bool valor
    signal cambio(bool v)
    Layout.fillWidth: true
    checked: valor
    padding: 0
    implicitHeight: Tema.alto
    font.pixelSize: Tema.letra
    onToggled: {
        cambio(checked)
        checked = Qt.binding(() => valor)
    }
    indicator: Rectangle {
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: 36
        height: 20
        radius: 10
        color: raiz.checked ? Tema.rosa : Tema.borde
        border.width: raiz.visualFocus ? 2 : 0
        border.color: Tema.amarillo
        Rectangle {
            x: raiz.checked ? 18 : 2
            y: 2
            width: 16
            height: 16
            radius: 8
            color: Tema.crema
            Behavior on x { NumberAnimation { duration: 90 } }
        }
    }
    contentItem: Text {
        rightPadding: 44
        text: raiz.text
        color: Tema.tenue
        font: raiz.font
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
}
