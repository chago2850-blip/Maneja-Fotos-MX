// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Línea de tiempo de la capa elegida: cada rombo guarda cómo se ve la capa en ese momento.
ColumnLayout {
    id: raiz
    readonly property real dura: Math.max(0.01, Editor.diapositiva.duracion ?? 1)
    readonly property var claves: Editor.capa.claves ?? []
    readonly property var actual: claves.find(c => c.actual)
    Layout.fillWidth: true
    spacing: 6

    Item {
        id: pista
        Layout.fillWidth: true
        implicitHeight: Tema.tactil ? 48 : 34
        readonly property real margen: 9
        function lugar(t) { return margen + t / raiz.dura * (width - 2 * margen) }
        function tiempo(x) { return Math.max(0, Math.min(1, (x - margen) / (width - 2 * margen))) * raiz.dura }

        Rectangle { anchors.fill: parent; radius: Tema.radio; color: Tema.mesa }
        Rectangle { x: pista.margen; width: parent.width - 2 * pista.margen; y: parent.height / 2 - 1; height: 2; color: Tema.borde }
        MouseArea {
            anchors.fill: parent
            preventStealing: true
            onPressed: m => Editor.instante = pista.tiempo(m.x)
            onPositionChanged: m => Editor.instante = pista.tiempo(m.x)
        }
        Rectangle {
            x: pista.lugar(Editor.instante) - 1
            width: 2
            height: parent.height
            color: Tema.crema
        }
        Repeater {
            // Por cantidad: así el rombo que se arrastra no se vuelve a crear a cada paso.
            model: raiz.claves.length
            Item {
                id: rombo
                required property int index
                readonly property var clave: raiz.claves[index] ?? { t: 0, actual: false }
                x: pista.lugar(clave.t) - width / 2
                width: Tema.tactil ? 36 : 20
                height: parent.height
                Rectangle {
                    anchors.centerIn: parent
                    width: Tema.tactil ? 15 : 11
                    height: width
                    rotation: 45
                    radius: 2
                    color: rombo.clave.actual ? Tema.amarillo : Tema.rosaClaro
                }
                MouseArea {
                    anchors.fill: parent
                    preventStealing: true
                    cursorShape: Qt.PointingHandCursor
                    property real desde
                    onPressed: m => { desde = m.x; Editor.instante = rombo.clave.t }
                    onPositionChanged: m => {
                        if (Math.abs(m.x - desde) > 3 && rombo.clave.actual)
                            Editor.moverClave(pista.tiempo(mapToItem(pista, m.x, 0).x))
                    }
                }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 4
        Rotulo { text: Editor.instante.toFixed(2) + " s"; font.features: { "tnum": 1 }; Layout.fillWidth: true }
        Boton { text: qsTr("Inicio"); onClicked: Editor.instante = 0 }
        Boton { text: qsTr("Final"); onClicked: Editor.instante = raiz.dura }
        Boton { visible: !raiz.actual; icono: "mas"; ayuda: qsTr("Marcar este momento"); onClicked: Editor.agregarClave() }
        Boton { visible: !!raiz.actual; enabled: raiz.claves.length > 2; icono: "borrar"; ayuda: qsTr("Quitar esta marca"); onClicked: Editor.quitarClave() }
    }
    Rotulo { visible: !!raiz.actual; text: qsTr("Cómo avanza hacia la marca siguiente") }
    Selector {
        visible: !!raiz.actual
        model: Editor.curvas
        currentIndex: raiz.actual?.curva ?? 0
        Accessible.name: qsTr("Curva de velocidad")
        onActivated: i => Editor.cambiarCurva(i)
    }
}
