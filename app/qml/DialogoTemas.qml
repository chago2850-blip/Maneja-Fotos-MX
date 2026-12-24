// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts

// Un tema guarda el diseño de un pase, sin sus fotos, para vestir con él otros pases.
Cuadro {
    id: raiz
    signal pedirPase()
    titulo: qsTr("Temas")
    onOpened: nombre.texto = Editor.titulo

    Rotulo {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        text: qsTr("Un tema guarda los estilos, movimientos, transiciones, títulos, música y marca de un pase, sin tus fotos. Al usarlo en otro pase, tus fotos toman ese diseño.")
    }
    Seccion { text: qsTr("Mis temas"); visible: Editor.temas.length > 0 }
    Repeater {
        model: Editor.temas
        RowLayout {
            id: fila
            required property var modelData
            Layout.fillWidth: true
            spacing: 4
            Text {
                Layout.fillWidth: true
                text: fila.modelData.nombre
                color: Tema.texto
                font.pixelSize: Tema.letra + 1
                elide: Text.ElideRight
            }
            Boton {
                text: qsTr("Usar")
                enabled: Editor.cuenta > 0
                onClicked: {
                    raiz.close()
                    Editor.usarTema(fila.modelData.id)
                }
            }
            Boton { plano: true; icono: "borrar"; ayuda: qsTr("Borrar tema"); onClicked: Editor.borrarTema(fila.modelData.id) }
        }
    }
    Boton {
        Layout.fillWidth: true
        text: qsTr("Usar el diseño de otro pase…")
        enabled: Editor.cuenta > 0
        onClicked: {
            raiz.close()
            raiz.pedirPase()
        }
    }
    Seccion { text: qsTr("Guardar este pase como tema") }
    Guardar {
        id: nombre
        enabled: Editor.cuenta > 0
        ejemplo: qsTr("Nombre del tema")
        onGuardar: n => Editor.guardarTema(n)
    }
}
