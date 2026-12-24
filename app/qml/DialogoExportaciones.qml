// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// La fila de exportaciones. Van una por una, y mientras tanto se puede seguir editando.
Cuadro {
    id: raiz
    signal subir(url archivo)
    titulo: qsTr("Exportaciones")

    Rotulo { visible: Editor.exportaciones.length === 0; text: qsTr("No hay exportaciones.") }
    Repeater {
        model: Editor.exportaciones
        ColumnLayout {
            id: fila
            required property var modelData
            readonly property bool enCurso: modelData.estado === "curso"
            Layout.fillWidth: true
            spacing: 6
            RowLayout {
                spacing: 6
                Icono { nombre: fila.modelData.estado === "fallida" ? "alerta" : fila.modelData.tipo === "video" ? "video" : fila.modelData.tipo === "imagenes" ? "foto" : "duplicar"; color: fila.modelData.estado === "fallida" ? Tema.amarillo : Tema.texto }
                Text { Layout.fillWidth: true; text: fila.modelData.nombre; color: Tema.texto; font.pixelSize: Tema.letra; elide: Text.ElideMiddle }
                Boton {
                    visible: fila.modelData.estado === "lista" && !["respaldo", "disco"].includes(fila.modelData.tipo)
                    principal: true
                    text: fila.modelData.tipo === "imagenes" ? qsTr("Ver imágenes") : fila.modelData.tipo === "web" ? qsTr("Ver pase") : qsTr("Ver video")
                    onClicked: Qt.openUrlExternally(fila.modelData.archivo)
                }
                Boton {
                    visible: fila.modelData.estado === "lista" && (Editor.movil || fila.modelData.tipo === "video")
                    text: Editor.movil ? qsTr("Compartir") : qsTr("Publicar")
                    onClicked: Editor.movil ? Editor.compartir(fila.modelData.archivo) : sitios.popup(this, 0, height + 4)
                    MenuApp {
                        id: sitios
                        Repeater {
                            // La página para subir de cada red; ahí se elige el video, en la cuenta de la persona.
                            model: [["YouTube", "https://www.youtube.com/upload"], ["Facebook", "https://www.facebook.com/"], ["Instagram", "https://www.instagram.com/"],
                                    ["TikTok", "https://www.tiktok.com/upload"], ["Vimeo", "https://vimeo.com/upload"]]
                            OpcionMenu {
                                required property var modelData
                                text: modelData[0]
                                onTriggered: { Editor.mostrarArchivo(fila.modelData.archivo); Qt.openUrlExternally(modelData[1]) }
                            }
                        }
                        OpcionMenu { text: qsTr("Mi nube…"); onTriggered: raiz.subir(fila.modelData.archivo) }
                    }
                }
                Boton {
                    visible: fila.enCurso
                    icono: Editor.exportacionEnPausa ? "reproducir" : "pausa"
                    ayuda: Editor.exportacionEnPausa ? qsTr("Reanudar") : qsTr("Pausar")
                    onClicked: Editor.pausarExportacion(!Editor.exportacionEnPausa)
                }
                Boton {
                    icono: "cerrar"
                    plano: true
                    ayuda: fila.enCurso || fila.modelData.estado === "espera" ? qsTr("Cancelar exportación") : qsTr("Quitar de la lista")
                    onClicked: Editor.quitarExportacion(fila.modelData.id)
                }
            }
            ProgressBar {
                id: barra
                visible: fila.enCurso
                Layout.fillWidth: true
                value: Editor.avance
                background: Rectangle { implicitHeight: 8; radius: 4; color: Tema.borde }
                contentItem: Item { Rectangle { width: barra.visualPosition * parent.width; height: parent.height; radius: 4; color: Editor.exportacionEnPausa ? Tema.tenue : Tema.rosa } }
            }
            Rotulo {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: {
                    const e = fila.modelData
                    if (e.estado === "espera") return qsTr("Espera su turno")
                    if (e.estado === "fallida") return qsTr("No se pudo exportar: %1").arg(e.error)
                    if (e.estado === "lista") return e.tipo === "respaldo" ? qsTr("Listo. Tiene el pase y copias de sus archivos; ábrelo desde el menú, también en otro equipo.") : qsTr("Listo")
                    const p = qsTr("%1 %").arg(Math.floor(Editor.avance * 100))
                    if (Editor.exportacionEnPausa) return p + ", " + qsTr("en pausa")
                    return Editor.restante < 0 ? p : p + ", " + qsTr("faltan unos %1").arg(Editor.reloj(Editor.restante).split(".")[0])
                }
            }
        }
    }
    Boton { Layout.alignment: Qt.AlignRight; text: Editor.exportando ? qsTr("Seguir editando") : qsTr("Cerrar"); onClicked: raiz.close() }
}
