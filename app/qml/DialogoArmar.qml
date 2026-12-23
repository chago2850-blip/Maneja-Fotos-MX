// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Arma el pase de una vez. Todo se puede cambiar después, y un solo «deshacer» lo regresa.
Cuadro {
    id: raiz
    property int estilo: 0
    titulo: qsTr("Armar el pase")
    component Campo: TextField {
        Layout.fillWidth: true
        implicitHeight: Tema.alto + 4
        color: Tema.texto
        placeholderTextColor: Tema.tenue
        font.pixelSize: Tema.letra
        background: Rectangle { radius: Tema.radio; color: Tema.mesa; border.color: parent.activeFocus ? Tema.amarillo : Tema.borde }
    }

    Repeater {
        model: Editor.estilosPase
        AbstractButton {
            id: opcion
            required property var modelData
            required property int index
            Layout.fillWidth: true
            padding: 10
            checked: raiz.estilo === index
            Accessible.name: modelData.nombre
            onClicked: raiz.estilo = index
            background: Rectangle {
                radius: Tema.radio
                color: opcion.checked || opcion.hovered ? Tema.realce : "transparent"
                border.width: opcion.checked || opcion.visualFocus ? 2 : 1
                border.color: opcion.visualFocus ? Tema.amarillo : opcion.checked ? Tema.rosa : Tema.borde
            }
            contentItem: ColumnLayout {
                spacing: 2
                Text { text: opcion.modelData.nombre; color: Tema.texto; font.pixelSize: Tema.letra + 1; font.weight: Font.DemiBold }
                Rotulo { Layout.fillWidth: true; wrapMode: Text.Wrap; text: opcion.modelData.nota }
            }
        }
    }
    Campo { id: inicio; placeholderText: qsTr("Título del principio (opcional)") }
    Campo { id: cierre; placeholderText: qsTr("Texto del final (opcional)") }
    Interruptor { id: musica; property bool si: true; visible: Editor.pistas.length > 0; text: qsTr("Ajustar a la duración de la canción"); valor: si; onCambio: v => si = v }
    RowLayout {
        Layout.topMargin: 6
        Layout.alignment: Qt.AlignRight
        Boton { text: qsTr("Cancelar"); onClicked: raiz.close() }
        Boton {
            principal: true
            text: qsTr("Armar")
            onClicked: {
                raiz.close()
                Editor.armarPase(raiz.estilo, inicio.text, cierre.text, musica.si)
                inicio.clear()
                cierre.clear()
            }
        }
    }
}
