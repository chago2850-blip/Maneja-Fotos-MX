// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

RowLayout {
    id: raiz
    spacing: 10
    enabled: Editor.cuenta > 0
    Boton {
        plano: true
        icono: Editor.reproduciendo ? "pausa" : "reproducir"
        ayuda: Editor.reproduciendo ? qsTr("Pausar (espacio)") : qsTr("Reproducir (espacio)")
        onClicked: Editor.reproduciendo ? Editor.pausar() : Editor.reproducir()
    }
    Text {
        text: Editor.reloj(Editor.posicion)
        color: Tema.texto
        font.pixelSize: Tema.letra
        font.features: { "tnum": 1 }
    }
    Slider {
        id: barra
        Layout.fillWidth: true
        implicitHeight: Tema.alto
        from: 0
        to: Math.max(0.01, Editor.duracion)
        value: Editor.posicion
        Accessible.name: qsTr("Posición en el pase")
        onMoved: {
            Editor.irA(value)
            value = Qt.binding(() => Editor.posicion)
        }
        background: Rectangle {
            x: barra.leftPadding
            y: barra.topPadding + barra.availableHeight / 2 - 2
            width: barra.availableWidth
            height: 4
            radius: 2
            color: Tema.borde
            Rectangle { width: barra.visualPosition * parent.width; height: 4; radius: 2; color: Tema.amarillo }
        }
        handle: Rectangle {
            x: barra.leftPadding + barra.visualPosition * (barra.availableWidth - width)
            y: barra.topPadding + (barra.availableHeight - height) / 2
            width: Tema.tactil ? 22 : 14
            height: width
            radius: width / 2
            color: Tema.amarillo
            border.width: barra.visualFocus ? 2 : 0
            border.color: Tema.crema
        }
    }
    Rotulo { text: Editor.reloj(Editor.duracion); font.features: { "tnum": 1 } }
    Boton { plano: true; icono: "completa"; ayuda: qsTr("Presentar a pantalla completa (F5)"); onClicked: Editor.presentar(true) }
}
