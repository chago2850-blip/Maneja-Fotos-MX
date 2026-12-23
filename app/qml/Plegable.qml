// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Sección que se abre y se cierra. Un punto avisa que adentro hay algo cambiado.
ColumnLayout {
    id: raiz
    property string titulo
    property bool abierto: false
    property bool usado: false
    default property alias contenido: interior.data
    Layout.fillWidth: true
    spacing: 4
    AbstractButton {
        id: cabeza
        Layout.fillWidth: true
        Layout.topMargin: 4
        implicitHeight: Tema.alto
        text: raiz.titulo
        Accessible.name: raiz.titulo
        onClicked: raiz.abierto = !raiz.abierto
        background: Item {
            Rectangle { width: parent.width; height: 1; color: Tema.borde }
            Rectangle { anchors.fill: parent; radius: Tema.radio; color: "transparent"; border.width: cabeza.visualFocus ? 2 : 0; border.color: Tema.amarillo }
        }
        contentItem: RowLayout {
            spacing: 8
            Text {
                text: raiz.titulo
                color: cabeza.hovered || raiz.abierto ? Tema.texto : Tema.tenue
                font.family: Tema.titulos
                font.pixelSize: Tema.letra + 1
                font.weight: Font.DemiBold
            }
            Rectangle { visible: raiz.usado; width: 6; height: 6; radius: 3; color: Tema.amarillo }
            Item { Layout.fillWidth: true }
            Icono { nombre: raiz.abierto ? "subir" : "bajar"; color: Tema.tenue }
        }
    }
    ColumnLayout {
        id: interior
        visible: raiz.abierto
        Layout.fillWidth: true
        Layout.bottomMargin: 6
        spacing: 4
    }
}
