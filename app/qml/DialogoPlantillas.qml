// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Cambia el aspecto de todo el pase. Las fotos y su orden se quedan, y un solo «deshacer» lo regresa.
Galeria {
    id: raiz
    signal pedirPase()
    property bool mias
    titulo: baja ? "" : qsTr("Plantillas")
    clase: "plantilla"
    opciones: mias ? [] : Editor.plantillas
    cuadros: 42
    anchoCelda: 250
    altoPie: 62
    onElegir: id => elegida = id
    onOpened: if (!elegida) elegida = Editor.plantillas[0].id

    component Campo: TextField {
        Layout.fillWidth: true
        implicitHeight: Tema.alto + 4
        color: Tema.texto
        placeholderTextColor: Tema.tenue
        font.pixelSize: Tema.letra
        Accessible.name: placeholderText
        background: Rectangle { radius: Tema.radio; color: Tema.mesa; border.color: parent.activeFocus ? Tema.amarillo : Tema.borde }
    }

    cabecera: [
        Rotulo {
            visible: !raiz.baja
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Una plantilla viste todo tu pase: fondos, marcos, títulos, movimiento y transiciones. Tus fotos y su orden no cambian, y siempre puedes deshacer.")
        },
        RowLayout {
            spacing: 4
            Boton { text: qsTr("Incluidas"); checked: !raiz.mias; onClicked: raiz.mias = false }
            Boton { text: qsTr("Mis plantillas"); checked: raiz.mias; onClicked: raiz.mias = true }
        }
    ]

    // ---- Las que guardó la persona
    ColumnLayout {
        visible: raiz.mias
        Layout.fillWidth: true
        Layout.fillHeight: true
        Repeater {
            model: Editor.temas
            RowLayout {
                id: fila
                required property var modelData
                Layout.fillWidth: true
                spacing: 4
                Text { Layout.fillWidth: true; text: fila.modelData.nombre; color: Tema.texto; font.pixelSize: Tema.letra + 1; elide: Text.ElideRight }
                Boton { text: qsTr("Usar"); enabled: Editor.cuenta > 0; onClicked: { raiz.close(); Editor.usarTema(fila.modelData.id) } }
                Boton { plano: true; icono: "borrar"; ayuda: qsTr("Borrar plantilla"); onClicked: Editor.borrarTema(fila.modelData.id) }
            }
        }
        Boton { text: qsTr("Usar el diseño de otro pase…"); enabled: Editor.cuenta > 0; onClicked: { raiz.close(); raiz.pedirPase() } }
        Seccion { text: qsTr("Guardar el diseño de este pase") }
        Guardar { enabled: Editor.cuenta > 0; ejemplo: qsTr("Nombre de la plantilla"); onGuardar: n => Editor.guardarTema(n) }
        Item { Layout.fillHeight: true }
    }

    // ---- Opciones de las incluidas
    GridLayout {
        visible: !raiz.mias
        Layout.fillWidth: true
        columns: raiz.width > 560 ? 2 : 1
        Campo { id: inicio; placeholderText: qsTr("Título de la portada (opcional)") }
        Campo { id: cierre; placeholderText: qsTr("Texto del final (opcional)") }
        Interruptor { id: conservar; property bool si; Layout.fillWidth: true; text: qsTr("Conservar la duración de mis fotos"); valor: si; onCambio: v => si = v }
        Interruptor { id: musica; property bool si: true; Layout.fillWidth: true; visible: Editor.pistas.length > 0 && !conservar.si; text: qsTr("Ajustar a la duración de la canción"); valor: si; onCambio: v => si = v }
    }
    RowLayout {
        visible: !raiz.mias
        Layout.alignment: Qt.AlignRight
        Boton { text: qsTr("Cancelar"); onClicked: raiz.close() }
        Boton {
            principal: true
            text: qsTr("Usar en todo el pase")
            enabled: Editor.cuenta > 0
            onClicked: {
                raiz.close()
                Editor.usarPlantilla(raiz.elegida, inicio.text, cierre.text, conservar.si, musica.si)
                Editor.reproducir()
            }
        }
    }
}
