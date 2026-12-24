// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes

// La imagen del pase, con controles para mover la capa elegida directamente.
Rectangle {
    id: raiz
    signal pedirFotos()
    color: Tema.mesa
    clip: true

    Item {
        id: lienzo
        readonly property real proporcion: Editor.lienzo.width / Editor.lienzo.height
        readonly property real margen: Tema.tactil ? 8 : 22
        anchors.centerIn: parent
        width: Math.floor(Math.min(raiz.width - 2 * margen, (raiz.height - 2 * margen) * proporcion))
        height: Math.floor(width / proporcion)
        visible: Editor.cuenta > 0

        VistaPrevia { anchors.fill: parent }

        property var puntos: []
        property var camino: []
        function esquina(i) { return Qt.point(puntos[i].x * width, puntos[i].y * height) }
        function refrescar() {
            const si = Editor.editando && !Editor.reproduciendo
            puntos = si ? Editor.contorno(Editor.capaActual) : []
            camino = si ? Editor.trayectoria() : []
        }
        Component.onCompleted: refrescar()
        Connections {
            target: Editor
            function onMuestraCambio() { lienzo.refrescar() }
            function onFichaCambio() { lienzo.refrescar() }
        }

        property var base: ({})
        function empezar() { base = Editor.capa }

        MouseArea {
            anchors.fill: parent
            property point desde
            property bool movio
            onPressed: m => {
                desde = Qt.point(m.x, m.y)
                movio = false
            }
            onPositionChanged: m => {
                if (!movio && Math.hypot(m.x - desde.x, m.y - desde.y) < 6)
                    return
                if (!movio) {
                    movio = true
                    const i = Editor.capaEn(desde.x / width, desde.y / height)
                    if (Editor.editando && i >= 0 && Editor.capaEn(desde.x / width, desde.y / height) !== Editor.capaActual)
                        Editor.capaActual = i
                    else
                        Editor.editarAqui()
                    lienzo.empezar()
                }
                if (lienzo.base.x !== undefined)
                    Editor.moverYEscalar(lienzo.base.x + (m.x - desde.x) / width, lienzo.base.y + (m.y - desde.y) / height, lienzo.base.escala, lienzo.base.giro)
            }
            onClicked: m => {
                if (movio)
                    return
                Editor.editarAqui()
                const i = Editor.capaEn(m.x / width, m.y / height)
                if (i >= 0)
                    Editor.capaActual = i
            }
            onWheel: w => {
                if (Editor.capa.escala !== undefined)
                    Editor.cambiarCapa("escala", Editor.capa.escala * Math.pow(1.0012, w.angleDelta.y))
            }
        }
        PinchHandler {
            target: null
            onActiveChanged: if (active) lienzo.empezar()
            onActiveScaleChanged: if (active && lienzo.base.escala) Editor.moverYEscalar(lienzo.base.x, lienzo.base.y, lienzo.base.escala * activeScale, lienzo.base.giro + activeRotation)
        }

        // Por dónde pasa el centro de la capa.
        Shape {
            anchors.fill: parent
            visible: lienzo.camino.length > 1
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: Tema.rosaClaro
                strokeWidth: 2
                strokeStyle: ShapePath.DashLine
                dashPattern: [3, 3]
                fillColor: "transparent"
                PathPolyline { path: lienzo.camino.map(p => Qt.point(p.x * lienzo.width, p.y * lienzo.height)) }
            }
        }
        Shape {
            anchors.fill: parent
            visible: lienzo.puntos.length === 4
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: Tema.amarillo
                strokeWidth: 1.5
                fillColor: "transparent"
                PathPolyline { path: lienzo.puntos.length === 4 ? [0, 1, 2, 3, 0].map(i => lienzo.esquina(i)) : [] }
            }
        }
        Repeater {
            model: lienzo.puntos.length
            Rectangle {
                id: asa
                required property int index
                readonly property point p: index < lienzo.puntos.length ? lienzo.esquina(index) : Qt.point(0, 0)
                // Las esquinas de una foto que llena el lienzo quedan fuera de la vista: se acercan al borde.
                x: Math.max(0, Math.min(lienzo.width, p.x)) - width / 2
                y: Math.max(0, Math.min(lienzo.height, p.y)) - height / 2
                width: 12
                height: 12
                radius: 6
                color: Tema.crema
                border.color: Tema.tinta
                MouseArea {
                    anchors.centerIn: parent
                    width: Tema.tactil ? 40 : 22
                    height: width
                    cursorShape: Qt.PointingHandCursor
                    property point centro
                    property real distancia
                    property real angulo
                    function vector(m) {
                        const q = mapToItem(lienzo, m.x, m.y)
                        return Qt.point(q.x - centro.x, q.y - centro.y)
                    }
                    onPressed: m => {
                        lienzo.empezar()
                        centro = Qt.point(lienzo.width * (0.5 + lienzo.base.x), lienzo.height * (0.5 + lienzo.base.y))
                        const v = vector(m)
                        distancia = Math.max(4, Math.hypot(v.x, v.y))
                        angulo = Math.atan2(v.y, v.x)
                    }
                    // Arrastrar cambia el tamaño; con Mayúsculas, además gira.
                    onPositionChanged: m => {
                        const v = vector(m)
                        const giro = m.modifiers & Qt.ShiftModifier ? (Math.atan2(v.y, v.x) - angulo) * 180 / Math.PI : 0
                        Editor.moverYEscalar(lienzo.base.x, lienzo.base.y, lienzo.base.escala * Math.hypot(v.x, v.y) / distancia, lienzo.base.giro + giro)
                    }
                }
            }
        }
    }

    ColumnLayout {
        visible: Editor.cuenta === 0
        anchors.centerIn: parent
        width: Math.min(parent.width - 40, 380)
        spacing: 14
        Image {
            Layout.alignment: Qt.AlignHCenter
            source: "qrc:/logo/simbolo.svg"
            sourceSize.height: Math.min(130, raiz.height * 0.35)
        }
        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: Editor.importando ? qsTr("Leyendo %n archivo(s)…", "", Editor.importando) : qsTr("Cuelga aquí tus fotos")
            color: Tema.crema
            font.family: Tema.titulos
            font.pixelSize: 26
            font.weight: Font.Bold
        }
        Rotulo {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: Tema.tactil ? qsTr("También puedes elegir videos y una canción.") : qsTr("Arrastra fotos, videos y una canción a esta ventana, o elígelos de una carpeta.")
        }
        Boton {
            Layout.alignment: Qt.AlignHCenter
            principal: true
            icono: "mas"
            text: qsTr("Agregar fotos y videos")
            enabled: !Editor.importando
            onClicked: raiz.pedirFotos()
        }
    }
}
