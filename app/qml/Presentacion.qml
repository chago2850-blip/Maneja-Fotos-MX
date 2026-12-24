// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick

// El pase a pantalla completa. Se toca un botón del pase, o cualquier otra parte para pausar y seguir.
FocusScope {
    id: raiz
    focus: true
    Rectangle { anchors.fill: parent; color: "black" }
    Item {
        id: lienzo
        readonly property real proporcion: Editor.lienzo.width / Editor.lienzo.height
        anchors.centerIn: parent
        width: Math.min(raiz.width, raiz.height * proporcion)
        height: width / proporcion
        VistaPrevia { anchors.fill: parent }
    }
    MouseArea {
        id: raton
        property bool quieto
        anchors.fill: parent
        hoverEnabled: true
        function lugar(m) { return mapToItem(lienzo, m.x, m.y) }
        onClicked: m => { const p = lugar(m); Editor.tocarPase(p.x / lienzo.width, p.y / lienzo.height) }
        onPositionChanged: m => {
            const p = lugar(m)
            cursorShape = Editor.botonEn(p.x / lienzo.width, p.y / lienzo.height) >= 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
            quieto = false
            descanso.restart()
        }
        Timer { id: descanso; interval: 2000; running: true; onTriggered: { raton.quieto = true; if (Editor.reproduciendo) raton.cursorShape = Qt.BlankCursor } }
    }
    Boton {
        anchors { right: parent.right; top: parent.top; margins: 12 }
        visible: !raton.quieto || !Editor.reproduciendo
        icono: "cerrar"
        ayuda: qsTr("Salir (Esc)")
        onClicked: Editor.presentar(false)
    }
    Keys.onPressed: e => {
        e.accepted = true
        if (e.key === Qt.Key_Escape || e.key === Qt.Key_Back) Editor.presentar(false)
        else if (e.key === Qt.Key_Right || e.key === Qt.Key_PageDown) Editor.pasar(1)
        else if (e.key === Qt.Key_Left || e.key === Qt.Key_PageUp) Editor.pasar(-1)
        else if (e.key === Qt.Key_Space) Editor.reproduciendo ? Editor.pausar() : Editor.reproducir()
        else e.accepted = false
    }
}
