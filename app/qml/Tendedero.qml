// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes

// Las diapositivas cuelgan de un cordel, como papel picado. Se arrastran para ordenarlas.
ListView {
    id: raiz
    signal pedirTransicion()
    readonly property real proporcion: Editor.lienzo.width / Editor.lienzo.height
    readonly property real altoMini: height - 62
    readonly property real anchoMini: Math.max(58, Math.min(altoMini * proporcion, altoMini * 1.8))
    readonly property real comba: 9

    orientation: ListView.Horizontal
    model: Editor.diapositivas
    clip: true
    leftMargin: 10
    rightMargin: 10
    boundsBehavior: Flickable.StopAtBounds
    currentIndex: Editor.actual
    highlightMoveDuration: 220
    highlightRangeMode: ListView.NoHighlightRange
    cacheBuffer: 600
    ScrollBar.horizontal: ScrollBar { policy: raiz.contentWidth > raiz.width ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
    move: Transition { NumberAnimation { properties: "x"; duration: 140 } }
    displaced: Transition { NumberAnimation { properties: "x"; duration: 140 } }

    WheelHandler {
        onWheel: e => raiz.contentX = Math.max(raiz.originX - raiz.leftMargin, Math.min(raiz.originX + Math.max(0, raiz.contentWidth - raiz.width) + raiz.rightMargin, raiz.contentX - (e.angleDelta.y || e.angleDelta.x)))
    }

    delegate: Item {
        id: celda
        required property var ficha
        required property int index
        readonly property bool elegida: index === Editor.actual
        width: raiz.anchoMini + 26
        height: raiz.height
        z: arrastre.arrastrando ? 2 : 1
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Diapositiva %1, %2").arg(index + 1).arg(ficha.nombre)
        Accessible.onPressAction: Editor.elegirDiapositiva(index)

        Shape {
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: Tema.amarillo
                strokeWidth: 2
                fillColor: "transparent"
                startX: 0
                startY: 12
                PathQuad { x: celda.width; y: 12; controlX: celda.width / 2; controlY: 12 + raiz.comba }
            }
        }

        Item {
            id: hoja
            x: 13
            y: 12 + raiz.comba / 2 - 1
            width: raiz.anchoMini
            height: raiz.altoMini + 34
            transformOrigin: Item.Top
            rotation: arrastre.arrastrando ? 2.5 : 0
            Behavior on rotation { NumberAnimation { duration: 120 } }

            // Papel con orilla de ondas.
            Shape {
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeWidth: -1
                    fillColor: celda.elegida ? Tema.rosa : zona.containsMouse ? "#594B53" : "#3A3036"
                    PathSvg {
                        path: {
                            const w = hoja.width, h = hoja.height - 7, n = Math.max(3, Math.round(w / 15)), p = w / n
                            let s = `M0 0 H${w} V${h}`
                            for (let i = n; i > 0; --i)
                                s += ` C${i * p} ${h + p * 0.66} ${(i - 1) * p} ${h + p * 0.66} ${(i - 1) * p} ${h}`
                            return s + " Z"
                        }
                    }
                }
            }
            Image {
                x: 4
                y: 4
                width: parent.width - 8
                height: raiz.altoMini - 4
                source: celda.ficha.mini
                sourceSize.height: Math.ceil(raiz.altoMini * Screen.devicePixelRatio)
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                retainWhileLoading: true
            }
            Icono {
                visible: celda.ficha.falta || celda.ficha.video
                x: 10
                y: 10
                nombre: celda.ficha.falta ? "alerta" : "video"
                color: celda.ficha.falta ? Tema.amarillo : "white"
            }
            Text {
                x: 7
                y: raiz.altoMini + 3
                text: celda.index + 1
                color: Tema.crema
                font.family: Tema.titulos
                font.pixelSize: 13
                font.weight: Font.Bold
            }
            Text {
                anchors.right: parent.right
                anchors.rightMargin: 7
                y: raiz.altoMini + 4
                text: celda.ficha.duracion.toFixed(1) + " s"
                color: celda.elegida ? Tema.crema : Tema.tenue
                font.pixelSize: 12
                font.features: { "tnum": 1 }
            }
        }

        MouseArea {
            id: zona
            anchors.fill: hoja
            hoverEnabled: !Tema.tactil
            onClicked: Editor.elegirDiapositiva(celda.index)
            pressAndHoldInterval: Tema.tactil ? 350 : 120
            preventStealing: arrastre.arrastrando
            onPressAndHold: arrastre.arrastrando = true
            onReleased: arrastre.arrastrando = false
            onCanceled: arrastre.arrastrando = false
            onPositionChanged: m => {
                if (!arrastre.arrastrando)
                    return
                const x = mapToItem(raiz.contentItem, m.x, 0).x
                const cual = raiz.indexAt(x, 20)
                if (cual >= 0 && cual !== celda.index) {
                    // Solo cambia de lugar al pasar la mitad de la vecina, para que no salte de ida y vuelta.
                    const vecina = raiz.itemAtIndex(cual)
                    if (vecina && (cual > celda.index ? x > vecina.x + vecina.width / 2 : x < vecina.x + vecina.width / 2))
                        Editor.moverDiapositiva(celda.index, cual)
                }
            }
        }
        QtObject { id: arrastre; property bool arrastrando: false }

        // Nudo: la transición entre esta diapositiva y la anterior.
        AbstractButton {
            visible: celda.index > 0
            x: -width / 2
            y: 12 - height / 2
            width: Tema.tactil ? 34 : 24
            height: width
            Accessible.name: qsTr("Transición: %1").arg(celda.ficha.nombreTransicion)
            onClicked: {
                Editor.elegirDiapositiva(celda.index)
                raiz.pedirTransicion()
            }
            background: Item {
                Rectangle {
                    anchors.centerIn: parent
                    width: 14
                    height: 14
                    radius: celda.ficha.transicion === "corte" ? 2 : 7
                    color: parent.parent.hovered ? Tema.crema : Tema.amarillo
                    border.width: 2
                    border.color: Tema.panel
                }
            }
            ToolTip.visible: hovered && !Tema.tactil
            ToolTip.text: Accessible.name
        }
    }
}
