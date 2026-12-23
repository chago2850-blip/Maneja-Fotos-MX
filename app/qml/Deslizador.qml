// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Nombre, valor que se puede escribir y barra.
ColumnLayout {
    id: raiz
    property string nombre
    property real valor
    property real de: 0
    property real a: 1
    property real factor: 1      // valor mostrado = valor * factor
    property int decimales: 0
    property string unidad
    property real neutro: NaN    // doble clic en el nombre vuelve a este valor
    signal cambio(real v)
    Layout.fillWidth: true
    spacing: 0
    RowLayout {
        Layout.fillWidth: true
        Rotulo {
            text: raiz.nombre
            Layout.fillWidth: true
            TapHandler { onDoubleTapped: if (!isNaN(raiz.neutro)) raiz.cambio(raiz.neutro) }
        }
        TextInput {
            id: campo
            readonly property string mostrado: (raiz.valor * raiz.factor).toFixed(raiz.decimales)
            text: mostrado
            onMostradoChanged: if (!activeFocus) text = mostrado
            color: Tema.texto
            selectionColor: Tema.rosa
            font.pixelSize: Tema.letra
            font.features: { "tnum": 1 }
            horizontalAlignment: Text.AlignRight
            selectByMouse: true
            inputMethodHints: Qt.ImhFormattedNumbersOnly
            Accessible.name: raiz.nombre
            onEditingFinished: {
                const v = parseFloat(text.replace(",", "."))
                if (!isNaN(v) && text !== mostrado)
                    raiz.cambio(v / raiz.factor)
                text = Qt.binding(() => mostrado)
                focus = false
            }
            onActiveFocusChanged: if (activeFocus) selectAll()
        }
        Rotulo { text: raiz.unidad; visible: text }
    }
    Slider {
        id: barra
        Layout.fillWidth: true
        implicitHeight: Tema.tactil ? 36 : 22
        from: raiz.de
        to: raiz.a
        value: raiz.valor
        Accessible.name: raiz.nombre
        function seguir() { value = Qt.binding(() => raiz.valor) }
        // Si el límite cambia después que el valor, la barra se queda con el valor recortado.
        onFromChanged: seguir()
        onToChanged: seguir()
        onMoved: {
            raiz.cambio(value)
            seguir()
        }
        background: Rectangle {
            x: barra.leftPadding
            y: barra.topPadding + barra.availableHeight / 2 - 1.5
            width: barra.availableWidth
            height: 3
            radius: 2
            color: Tema.borde
            Rectangle {
                // Lo que puede ser negativo se llena desde su valor normal.
                readonly property real origen: raiz.de < 0 && !isNaN(raiz.neutro) ? (raiz.neutro - raiz.de) / (raiz.a - raiz.de) : 0
                x: Math.min(origen, barra.visualPosition) * parent.width
                width: Math.abs(barra.visualPosition - origen) * parent.width
                height: 3
                radius: 2
                color: Tema.rosaClaro
            }
        }
        handle: Rectangle {
            x: barra.leftPadding + barra.visualPosition * (barra.availableWidth - width)
            y: barra.topPadding + (barra.availableHeight - height) / 2
            width: Tema.tactil ? 22 : 14
            height: width
            radius: width / 2
            color: Tema.crema
            border.width: barra.visualFocus ? 2 : 0
            border.color: Tema.amarillo
        }
    }
}
