// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Botón con icono, texto o ambos. Sin texto visible conviene dar `ayuda`.
AbstractButton {
    id: raiz
    property string icono
    property string ayuda
    property bool principal: false
    property bool plano: false
    property bool aLaIzquierda: false // en listas
    implicitHeight: Tema.alto
    implicitWidth: Math.max(Tema.alto, fila.implicitWidth + (text ? 24 : 0))
    opacity: enabled ? 1 : 0.38
    focusPolicy: Qt.TabFocus
    Accessible.name: text || ayuda
    background: Rectangle {
        radius: Tema.radio
        color: raiz.principal ? (raiz.hovered ? Tema.rosaClaro : Tema.rosa)
             : raiz.checked ? Tema.crema
             : raiz.down ? Tema.borde
             : raiz.hovered || !raiz.plano ? Tema.realce : "transparent"
        border.width: raiz.visualFocus ? 2 : 0
        border.color: Tema.amarillo
    }
    contentItem: Item {
        RowLayout {
            id: fila
            anchors.verticalCenter: parent.verticalCenter
            x: raiz.aLaIzquierda ? 10 : (parent.width - width) / 2
            width: Math.min(implicitWidth, parent.width - (raiz.aLaIzquierda ? 20 : 0))
            spacing: 7
            Icono {
                visible: raiz.icono
                nombre: raiz.icono
                lado: Tema.tactil ? 22 : 18
                color: raiz.checked ? Tema.tinta : Tema.texto
            }
            Text {
                visible: raiz.text
                Layout.fillWidth: true
                text: raiz.text
                elide: Text.ElideRight
                color: raiz.principal ? "white" : raiz.checked ? Tema.tinta : Tema.texto
                font.pixelSize: Tema.letra
                font.weight: raiz.principal ? Font.DemiBold : Font.Medium
            }
        }
    }
    ToolTip.visible: hovered && ayuda && !Tema.tactil
    ToolTip.text: ayuda
    ToolTip.delay: 500
}
