// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: raiz
    property string titulo
    default property alias contenido: columna.data
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(400, parent.width - 32)
    modal: true
    padding: 20
    background: Rectangle { color: Tema.panel; radius: 12; border.color: Tema.borde }
    Overlay.modal: Rectangle { color: "#A0000000" }
    contentItem: ColumnLayout {
        id: columna
        spacing: 10
        Text {
            Layout.fillWidth: true
            text: raiz.titulo
            visible: text
            color: Tema.crema
            wrapMode: Text.Wrap
            font.family: Tema.titulos
            font.pixelSize: 20
            font.weight: Font.Bold
        }
    }
}
