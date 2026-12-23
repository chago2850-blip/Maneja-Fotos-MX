// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic

MenuItem {
    id: opcion
    implicitHeight: Tema.alto + 2
    contentItem: Item {
        Text {
            anchors.verticalCenter: parent.verticalCenter
            x: 8
            text: opcion.text
            color: Tema.texto
            opacity: opcion.enabled ? 1 : 0.4
            font.pixelSize: Tema.letra
            font.weight: opcion.checked ? Font.Bold : Font.Normal
        }
        Rotulo {
            anchors.verticalCenter: parent.verticalCenter
            anchors.right: parent.right
            anchors.rightMargin: 6
            visible: !Tema.tactil
            text: String(opcion.action?.shortcut ?? "").replace("Ctrl+", Qt.platform.os === "osx" ? "⌘" : "Ctrl+")
        }
    }
    indicator: null
    background: Rectangle { color: opcion.highlighted ? Tema.borde : "transparent" }
}
