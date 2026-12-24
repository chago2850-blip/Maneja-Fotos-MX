// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Shapes

Shape {
    id: raiz
    property string nombre
    property color color: Tema.texto
    property real lado: 18
    readonly property var trazos: ({
        "reproducir": "M8 5.5 L18.5 12 L8 18.5 Z",
        "pausa": "M8.5 6 V18 M15.5 6 V18",
        "deshacer": "M9 7 L4.5 11.5 L9 16 M4.5 11.5 H14 A5 5 0 0 1 14 20 H11",
        "rehacer": "M15 7 L19.5 11.5 L15 16 M19.5 11.5 H10 A5 5 0 0 0 10 20 H13",
        "mas": "M12 5 V19 M5 12 H19",
        "foto": "M4 6 H20 V18 H4 Z M4 15.5 L9 11 L13 15 L15.5 13 L20 16.5 M15.5 9.2 V9.3",
        "plantilla": "M4 5 H20 V19 H4 Z M4 9.5 H20 M10 9.5 V19 M13 14.5 H17",
        "video": "M4 7 H15 V17 H4 Z M15 11 L20 8 V16 L15 13",
        "texto": "M6 7 V5.5 H18 V7 M12 5.5 V18.5 M9.5 18.5 H14.5",
        "icono": "M12 4 L14.4 9.4 L20 10 L15.8 13.8 L17 19.5 L12 16.5 L7 19.5 L8.2 13.8 L4 10 L9.6 9.4 Z",
        "completa": "M5 9 V5 H9 M15 5 H19 V9 M19 15 V19 H15 M9 19 H5 V15",
        "color": "M12 4 C16 9 18 11.5 18 14.5 A6 6 0 0 1 6 14.5 C6 11.5 8 9 12 4 Z",
        "ajuste": "M6 4.5 V10 M6 14 V19.5 M12 4.5 V7 M12 11 V19.5 M18 4.5 V13 M18 17 V19.5 M4 12 H8 M10 9 H14 M16 15 H20",
        "grupo": "M4 7 H10 L12 9.5 H20 V18.5 H4 Z",
        "mascara": "M4.5 5 H19.5 V19 H4.5 Z M12 8 A4 4 0 1 1 11.9 8",
        "microfono": "M12 4 A2.8 2.8 0 0 1 14.8 6.8 V11.5 A2.8 2.8 0 0 1 9.2 11.5 V6.8 A2.8 2.8 0 0 1 12 4 Z M6 11.5 A6 6 0 0 0 18 11.5 M12 17.5 V20 M9 20 H15",
        "sonido": "M5 9.5 H8.5 L12.5 6 V18 L8.5 14.5 H5 Z M15.5 9.5 A3.6 3.6 0 0 1 15.5 14.5 M17.8 7 A7 7 0 0 1 17.8 17",
        "musica": "M9 17.5 V6 L18 4.5 V15.5 M9 17.5 A2.4 2 0 1 1 8.9 17 M18 15.5 A2.4 2 0 1 1 17.9 15",
        "borrar": "M5 7 H19 M9.5 7 V5 H14.5 V7 M7 7 L8 19.5 H16 L17 7",
        "duplicar": "M8 8 H19 V19 H8 Z M5 15 V5 H15",
        "ver": "M3.5 12 Q12 3.5 20.5 12 Q12 20.5 3.5 12 Z M12 10 A2 2 0 1 1 11.9 10",
        "ocultar": "M3.5 12 Q12 3.5 20.5 12 M5 19 L19 5",
        "subir": "M6 14 L12 8 L18 14",
        "bajar": "M6 10 L12 16 L18 10",
        "menu": "M5 7.5 H19 M5 12 H19 M5 16.5 H19",
        "alerta": "M12 4.5 L20.5 19 H3.5 Z M12 10 V14 M12 16.4 V16.5",
        "cerrar": "M6.5 6.5 L17.5 17.5 M17.5 6.5 L6.5 17.5",
        "izquierda": "M5 6 H19 M5 10 H14 M5 14 H19 M5 18 H12",
        "centro": "M5 6 H19 M7.5 10 H16.5 M5 14 H19 M8.5 18 H15.5",
        "derecha": "M5 6 H19 M10 10 H19 M5 14 H19 M12 18 H19"
    })
    implicitWidth: lado
    implicitHeight: lado
    preferredRendererType: Shape.CurveRenderer
    ShapePath {
        scale: Qt.size(raiz.lado / 24, raiz.lado / 24)
        strokeColor: raiz.color
        strokeWidth: 1.8 * raiz.lado / 24
        fillColor: raiz.nombre === "reproducir" ? raiz.color : "transparent"
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        PathSvg { path: raiz.trazos[raiz.nombre] ?? "" }
    }
}
