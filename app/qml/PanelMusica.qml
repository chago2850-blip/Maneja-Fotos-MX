// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: raiz
    // `otra` agrega una pista; si no, se cambia la canción de la pista elegida.
    signal pedirMusica(bool otra)
    signal pedirSonido()
    readonly property var pista: Editor.musica
    readonly property bool hay: Editor.pistas.length > 0
    readonly property var puntos: pista.puntos ?? []
    readonly property real dura: Math.max(0.01, pista.enPase ?? 1)
    spacing: 8

    Repeater {
        model: Editor.pistas
        ItemDelegate {
            id: fila
            required property int index
            required property var modelData
            readonly property bool elegida: index === Editor.pista
            Layout.fillWidth: true
            implicitHeight: Tema.tactil ? 60 : 48
            padding: 8
            Accessible.name: modelData.nombre
            onClicked: Editor.pista = index
            background: Rectangle {
                radius: Tema.radio
                color: fila.elegida || fila.hovered ? Tema.realce : "transparent"
                border.width: fila.elegida || fila.visualFocus ? 2 : 1
                border.color: fila.visualFocus ? Tema.amarillo : fila.elegida ? Tema.rosa : Tema.borde
            }
            contentItem: RowLayout {
                spacing: 8
                Icono { nombre: fila.modelData.falta ? "alerta" : "musica"; lado: 18; color: fila.modelData.falta ? Tema.amarillo : Tema.texto }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Text { Layout.fillWidth: true; text: fila.modelData.nombre; elide: Text.ElideRight; color: Tema.texto; font.pixelSize: Tema.letra }
                    Text {
                        text: Editor.reloj(fila.modelData.inicio) + " a " + Editor.reloj(fila.modelData.inicio + fila.modelData.duracion)
                        color: Tema.tenue
                        font.pixelSize: Tema.letra - 2
                    }
                }
                Text { visible: fila.modelData.silencio; text: qsTr("En silencio"); color: Tema.tenue; font.pixelSize: Tema.letra - 2 }
            }
        }
    }
    Boton {
        icono: "mas"
        text: raiz.hay ? qsTr("Agregar otra pista") : qsTr("Elegir canción")
        Layout.fillWidth: true
        onClicked: raiz.pedirMusica(true)
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        Boton {
            icono: "sonido"
            text: qsTr("Efectos")
            Layout.fillWidth: true
            enabled: Editor.cuenta > 0
            onClicked: raiz.pedirSonido()
        }
        Boton {
            icono: Editor.grabando ? "pausa" : "microfono"
            text: Editor.grabando ? qsTr("Terminar") : qsTr("Grabar voz")
            Layout.fillWidth: true
            enabled: Editor.cuenta > 0
            checked: Editor.grabando
            onClicked: Editor.grabando ? Editor.pausar() : Editor.grabarVoz()
        }
    }
    ColumnLayout {
        visible: Editor.grabando
        Layout.fillWidth: true
        spacing: 6
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 8
            radius: 4
            color: Tema.borde
            Rectangle { width: parent.width * Math.min(1, Math.sqrt(Editor.nivelVoz)); height: 8; radius: 4; color: Editor.nivelVoz > 0.95 ? Tema.amarillo : Tema.rosa }
        }
        Rotulo {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Habla mientras ves el pase. Va sin sonido para que solo se grabe tu voz.")
        }
    }
    ColumnLayout {
        visible: raiz.hay
        Layout.fillWidth: true
        spacing: 8
        Seccion { text: raiz.pista.nombre ?? "" }
        Rotulo {
            visible: raiz.pista.falta ?? false
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Tema.amarillo
            text: qsTr("No se encuentra el archivo de esta canción.")
        }

        Item {
            id: linea
            Layout.fillWidth: true
            implicitHeight: 96
            readonly property real margen: 9
            function equis(t) { return margen + t / raiz.dura * (width - 2 * margen) }
            // De 0 a 200 %: el volumen normal queda a la mitad.
            function ye(v) { return margen + (1 - v / 2) * (height - 2 * margen) }
            function tiempo(x) { return Math.max(0, Math.min(1, (x - margen) / (width - 2 * margen))) * raiz.dura }
            function nivel(y) { return Math.max(0, Math.min(1, 1 - (y - margen) / (height - 2 * margen))) * 2 }

            Rectangle { anchors.fill: parent; radius: Tema.radio; color: Tema.mesa }
            Onda {
                x: linea.margen
                y: linea.margen
                width: parent.width - 2 * linea.margen
                height: parent.height - 2 * linea.margen
                ruta: raiz.pista.ruta ?? ""
                entrada: raiz.pista.entrada ?? 0
                salida: raiz.pista.salida ?? 0
                dura: raiz.dura
                color: Tema.borde
            }
            Repeater {
                model: Math.max(1, raiz.puntos.length - 1)
                Rectangle {
                    required property int index
                    readonly property point a: raiz.puntos[index] ?? Qt.point(0, 1)
                    readonly property point b: raiz.puntos[index + 1] ?? Qt.point(raiz.dura, a.y)
                    readonly property real ax: linea.equis(a.x)
                    readonly property real ay: linea.ye(a.y)
                    x: ax
                    y: ay - 1
                    width: Math.hypot(linea.equis(b.x) - ax, linea.ye(b.y) - ay)
                    height: 2
                    transformOrigin: Item.Left
                    rotation: Math.atan2(linea.ye(b.y) - ay, linea.equis(b.x) - ax) * 180 / Math.PI
                    antialiasing: true
                    color: Tema.rosaClaro
                }
            }
            Rectangle {
                readonly property real t: Editor.posicion - (raiz.pista.inicio ?? 0)
                visible: t >= 0 && t <= raiz.dura
                x: linea.equis(t) - 1
                width: 2
                height: parent.height
                color: Tema.crema
                opacity: 0.6
            }
            MouseArea {
                property int punto: -1
                anchors.fill: parent
                preventStealing: true
                Accessible.name: qsTr("Curva de volumen")
                function cercano(x, y) {
                    const radio = Tema.tactil ? 24 : 12
                    let mejor = -1, menor = radio
                    for (let i = 0; i < raiz.puntos.length; ++i) {
                        const d = Math.hypot(linea.equis(raiz.puntos[i].x) - x, linea.ye(raiz.puntos[i].y) - y)
                        if (d < menor) { menor = d; mejor = i }
                    }
                    return mejor
                }
                onPressed: m => {
                    punto = cercano(m.x, m.y)
                    if (punto < 0)
                        punto = Editor.ponerPuntoVolumen(-1, linea.tiempo(m.x), linea.nivel(m.y))
                }
                onPositionChanged: m => { if (punto >= 0) punto = Editor.ponerPuntoVolumen(punto, linea.tiempo(m.x), linea.nivel(m.y)) }
                onReleased: punto = -1
                onDoubleClicked: m => {
                    const i = cercano(m.x, m.y)
                    punto = -1
                    if (i >= 0)
                        Editor.quitarPuntoVolumen(i)
                }
            }
            Repeater {
                model: raiz.puntos.length
                Rectangle {
                    required property int index
                    readonly property point p: raiz.puntos[index] ?? Qt.point(0, 1)
                    x: linea.equis(p.x) - width / 2
                    y: linea.ye(p.y) - height / 2
                    width: Tema.tactil ? 16 : 11
                    height: width
                    radius: width / 2
                    color: Tema.amarillo
                    border.color: Tema.mesa
                }
            }
        }
        Rotulo {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: raiz.puntos.length ? qsTr("Arrastra los puntos para subir o bajar el volumen. Tócalos dos veces para quitarlos.")
                                     : qsTr("Toca la onda para poner puntos de volumen.")
        }
        Boton { visible: raiz.puntos.length > 0; text: qsTr("Quitar la curva de volumen"); Layout.fillWidth: true; onClicked: Editor.cambiarMusica("sinCurva", true) }

        Deslizador { nombre: qsTr("Volumen"); valor: raiz.pista.volumen ?? 1; a: 2; factor: 100; unidad: "%"; neutro: 1; onCambio: v => Editor.cambiarMusica("volumen", v) }
        Interruptor { text: qsTr("Silenciar esta pista"); valor: raiz.pista.silencio ?? false; onCambio: v => Editor.cambiarMusica("silencio", v) }
        Deslizador { nombre: qsTr("Empieza en el pase"); valor: raiz.pista.inicio ?? 0; a: Math.max(1, Editor.duracion); decimales: 1; unidad: "s"; neutro: 0; onCambio: v => Editor.cambiarMusica("inicio", v) }
        Deslizador { nombre: qsTr("Desde el segundo"); valor: raiz.pista.entrada ?? 0; a: Math.max(1, raiz.pista.largo ?? 1); decimales: 1; unidad: "s"; neutro: 0; onCambio: v => Editor.cambiarMusica("entrada", v) }
        Deslizador { nombre: qsTr("Hasta el segundo"); valor: raiz.pista.salida ?? 0; a: Math.max(1, raiz.pista.largo ?? 1); decimales: 1; unidad: "s"; onCambio: v => Editor.cambiarMusica("salida", v) }
        Deslizador { nombre: qsTr("Entrada suave"); valor: raiz.pista.subida ?? 0; a: 10; decimales: 1; unidad: "s"; onCambio: v => Editor.cambiarMusica("subida", v) }
        Deslizador { nombre: qsTr("Salida suave"); valor: raiz.pista.bajada ?? 0; a: 10; decimales: 1; unidad: "s"; onCambio: v => Editor.cambiarMusica("bajada", v) }
        Deslizador { nombre: qsTr("Bajar con videos y voces"); valor: raiz.pista.atenuar ?? 0; a: 1; factor: 100; unidad: "%"; neutro: 0; onCambio: v => Editor.cambiarMusica("atenuar", v) }
        Interruptor { text: qsTr("Es una voz: baja la música mientras suena"); valor: raiz.pista.voz ?? false; onCambio: v => Editor.cambiarMusica("voz", v) }
        Interruptor { text: qsTr("Repetir si termina antes"); valor: raiz.pista.repetir ?? false; onCambio: v => Editor.cambiarMusica("repetir", v) }

        Rotulo {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("La canción dura %1 y el pase, %2.").arg(Editor.reloj(raiz.pista.duracion ?? 0)).arg(Editor.reloj(Editor.duracion))
        }
        Boton { text: qsTr("Ajustar el pase a la canción"); Layout.fillWidth: true; enabled: Editor.cuenta > 0; onClicked: Editor.ajustarAMusica() }
        Seccion { text: qsTr("Ritmo") }
        Selector {
            id: cada
            model: [qsTr("En el golpe más cercano"), qsTr("Cada 2 golpes"), qsTr("Cada 4 golpes"), qsTr("Cada 8 golpes"), qsTr("Cada 16 golpes")]
            Accessible.name: qsTr("Cuándo cambia la foto")
        }
        Boton {
            text: Editor.buscandoRitmo ? qsTr("Escuchando la canción…") : qsTr("Cambiar fotos al ritmo")
            Layout.fillWidth: true
            enabled: Editor.cuenta > 1 && !Editor.buscandoRitmo
            onClicked: Editor.ajustarAlRitmo([0, 2, 4, 8, 16][cada.currentIndex])
        }
        Seccion { text: qsTr("Archivo") }
        Boton { icono: "musica"; text: qsTr("Cambiar canción"); Layout.fillWidth: true; onClicked: raiz.pedirMusica(false) }
        Boton { icono: "borrar"; text: qsTr("Quitar pista"); Layout.fillWidth: true; onClicked: Editor.quitarMusica() }
    }
}
