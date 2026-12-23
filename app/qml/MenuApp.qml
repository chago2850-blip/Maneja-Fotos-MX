// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic

Menu {
    id: raiz
    implicitWidth: 260
    background: Rectangle { implicitWidth: 260; color: Tema.realce; radius: Tema.radio; border.color: Tema.borde }
    delegate: MenuItem {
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
                text: opcion.action?.shortcut ? String(opcion.action.shortcut).replace("StandardKey.", "") : ""
            }
        }
        indicator: null
        background: Rectangle { color: opcion.highlighted ? Tema.borde : "transparent" }
    }
}
