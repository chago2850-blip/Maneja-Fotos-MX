// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic

// Una opción de galería que se mueve sola. La hoja trae sus cuadros acomodados en renglones de seis.
AbstractButton {
    id: raiz
    required property string clase // «transicion» o «plantilla»
    required property string cual
    required property int cuadros
    property int reloj // avanza uno por cuadro
    property string nota
    readonly property real proporcion: Editor.lienzo.width / Editor.lienzo.height
    readonly property int altoImagen: Math.round(width / Math.max(proporcion, 1.2))
    implicitHeight: altoImagen + pie.height
    Accessible.name: nota ? text + ". " + nota : text
    background: Rectangle {
        radius: Tema.radio
        color: raiz.checked ? Tema.rosa : raiz.hovered ? Tema.borde : Tema.realce
        border.width: raiz.visualFocus ? 2 : 0
        border.color: Tema.amarillo
    }
    contentItem: Item {
        Rectangle {
            x: 3; y: 3
            width: raiz.width - 6
            height: raiz.altoImagen - 3
            color: Tema.mesa
            clip: true
            Item {
                id: marco
                readonly property int cuadro: raiz.reloj % raiz.cuadros
                anchors.centerIn: parent
                width: Math.min(parent.width, parent.height * raiz.proporcion)
                height: width / raiz.proporcion
                clip: true
                Image {
                    id: hoja
                    x: -(marco.cuadro % 6) * marco.width
                    y: -Math.floor(marco.cuadro / 6) * marco.height
                    width: marco.width * 6
                    height: marco.height * Math.ceil(raiz.cuadros / 6)
                    asynchronous: true
                    sourceSize.height: 144
                    source: "image://mini/" + raiz.clase + "/" + raiz.cual + "/" + Editor.muestras
                }
            }
            BusyIndicator { anchors.centerIn: parent; width: 28; height: 28; running: hoja.status === Image.Loading }
        }
        Column {
            id: pie
            y: raiz.altoImagen
            width: parent.width
            topPadding: 5
            bottomPadding: 7
            leftPadding: 9
            rightPadding: 9
            Text {
                width: parent.width - 18
                text: raiz.text
                color: raiz.checked ? "white" : Tema.texto
                font.pixelSize: Tema.letra
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Text {
                visible: raiz.nota
                width: parent.width - 18
                text: raiz.nota
                color: raiz.checked ? "white" : Tema.tenue
                font.pixelSize: Tema.letra - 1
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
        }
    }
}
