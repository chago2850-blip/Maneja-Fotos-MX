// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ComboBox {
    id: raiz
    Layout.fillWidth: true
    implicitHeight: Tema.alto
    font.pixelSize: Tema.letra
    background: Rectangle {
        radius: Tema.radio
        color: Tema.realce
        border.width: raiz.visualFocus ? 2 : 0
        border.color: Tema.amarillo
    }
    contentItem: Text {
        leftPadding: 10
        text: raiz.displayText
        color: Tema.texto
        font: raiz.font
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
    indicator: Icono {
        x: raiz.width - width - 8
        anchors.verticalCenter: parent.verticalCenter
        nombre: "bajar"
        color: Tema.tenue
    }
    delegate: ItemDelegate {
        id: opcion
        required property var modelData
        required property int index
        width: ListView.view.width
        implicitHeight: Tema.alto
        highlighted: raiz.highlightedIndex === index
        background: Rectangle { color: opcion.highlighted ? Tema.borde : "transparent" }
        contentItem: Text {
            text: raiz.textRole ? opcion.modelData[raiz.textRole] : opcion.modelData
            color: Tema.texto
            font.pixelSize: Tema.letra
            verticalAlignment: Text.AlignVCenter
        }
    }
    popup.background: Rectangle { color: Tema.realce; radius: Tema.radio; border.color: Tema.borde }
}
