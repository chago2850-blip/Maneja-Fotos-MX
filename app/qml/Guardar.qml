// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Un campo para ponerle nombre a algo y su botón de guardar.
RowLayout {
    id: raiz
    property alias texto: nombre.text
    property string ejemplo
    signal guardar(string nombre)
    Layout.fillWidth: true
    spacing: 4
    TextField {
        id: nombre
        Layout.fillWidth: true
        implicitHeight: Tema.alto + 4
        color: Tema.texto
        placeholderText: raiz.ejemplo
        placeholderTextColor: Tema.tenue
        font.pixelSize: Tema.letra
        Accessible.name: raiz.ejemplo
        background: Rectangle { radius: Tema.radio; color: Tema.mesa; border.color: nombre.activeFocus ? Tema.amarillo : Tema.borde }
        onAccepted: boton.clicked()
    }
    Boton {
        id: boton
        text: qsTr("Guardar")
        enabled: nombre.text.trim() !== ""
        onClicked: {
            if (!enabled)
                return
            raiz.guardar(nombre.text)
            nombre.clear()
        }
    }
}
