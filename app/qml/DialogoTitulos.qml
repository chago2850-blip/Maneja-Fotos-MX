// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Títulos de cine listos para usar, y las animaciones del que está elegido.
Galeria {
    id: raiz
    property int parte // 0 títulos, 1 entrada, 2 mientras se ve, 3 salida
    property int clases: -1 // qué títulos se enseñan
    property bool aparte // en su propia diapositiva
    property string cual // el título elegido
    readonly property var capa: Editor.capa
    readonly property bool conTexto: capa.tipo === 2
    readonly property string campo: ["", "textoEntra", "queda", "textoSale"][parte]
    readonly property string campoDura: parte === 3 ? "textoDuraSalida" : "textoDuraEntrada"
    readonly property bool usada: parte > 0 && (capa[campo] ?? 0) > 0
    readonly property var nombresClases: [qsTr("Todos"), qsTr("Apertura"), qsTr("Rótulos"), qsTr("Frases"), qsTr("Créditos"), qsTr("Cierre")]
    signal puesto()

    function pedir(p) {
        // Sin fotos no hay sobre qué ponerlo.
        aparte = Editor.cuenta === 0
        clases = -1
        parte = p
        open()
    }

    titulo: baja ? "" : qsTr("Títulos")
    clase: parte > 0 ? ["", "texto-entra", "texto-queda", "texto-sale"][parte] : aparte ? "titulo" : "titulo-foto"
    cuadros: parte > 0 ? 24 : 48
    proporcion: parte > 0 ? 2 : Editor.lienzo.width / Editor.lienzo.height
    anchoCelda: parte > 0 ? 170 : 220
    altoPie: parte > 0 ? 30 : Tema.tactil ? 62 : 48
    elegida: parte > 0 ? String(capa[campo] ?? 0) : cual
    opciones: parte > 0 ? (parte === 2 ? Editor.permanencias : Editor.movimientosTexto).map((n, i) => ({ id: String(i), nombre: n }))
                        : Editor.titulos.filter(t => clases < 0 || t.clase === clases)
    onElegir: id => {
        if (parte > 0)
            Editor.cambiarCapa(campo, Number(id))
        else
            cual = id
    }
    onOpened: if (!cual) cual = Editor.titulos[0].id

    readonly property var datos: Editor.titulos.find(t => t.id === cual) ?? { linea1: "", linea2: "", clase: 0 }
    // Las muestras se vuelven a dibujar cuando la persona deja de escribir.
    Timer { id: calma; interval: 700; onTriggered: Editor.escribirMuestras(uno.text, dos.text) }

    component Campo: TextArea {
        Layout.fillWidth: true
        Layout.preferredWidth: 100
        Layout.preferredHeight: Math.min(Math.max(Tema.alto + 4, implicitHeight), raiz.baja ? 44 : 104)
        color: Tema.texto
        placeholderTextColor: Tema.tenue
        selectionColor: Tema.rosa
        font.pixelSize: Tema.letra
        wrapMode: TextEdit.Wrap
        clip: true
        Accessible.name: placeholderText
        KeyNavigation.priority: KeyNavigation.BeforeItem
        background: Rectangle { radius: Tema.radio; color: Tema.mesa; border.color: parent.activeFocus ? Tema.amarillo : Tema.borde }
        onTextChanged: if (raiz.opened) calma.restart()
    }

    cabecera: [
        Flow {
            visible: raiz.conTexto || !Tema.tactil
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: [qsTr("Títulos de cine"), qsTr("Cómo entra"), qsTr("Mientras se ve"), qsTr("Cómo sale")]
                Boton {
                    required property string modelData
                    required property int index
                    text: modelData
                    checked: raiz.parte === index
                    enabled: index === 0 || raiz.conTexto
                    onClicked: raiz.parte = index
                }
            }
        },
        Selector {
            visible: raiz.parte === 0 && !raiz.baja && Tema.tactil
            model: raiz.nombresClases
            currentIndex: raiz.clases + 1
            Accessible.name: qsTr("Qué títulos se ven")
            onActivated: i => raiz.clases = i - 1
        },
        Flow {
            visible: raiz.parte === 0 && !raiz.baja && !Tema.tactil
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: raiz.nombresClases
                Boton {
                    required property string modelData
                    required property int index
                    plano: true
                    text: modelData
                    checked: raiz.clases === index - 1
                    onClicked: raiz.clases = index - 1
                }
            }
        }
    ]

    // ---- Un título nuevo
    GridLayout {
        visible: raiz.parte === 0
        Layout.fillWidth: true
        columns: raiz.width > 560 ? 2 : 1
        Campo { id: uno; placeholderText: qsTr("Tu texto. Ejemplo: %1").arg(raiz.datos.linea1.split("\n")[0]) }
        Campo { id: dos; visible: raiz.datos.linea2 !== ""; placeholderText: qsTr("Segunda línea (opcional). Ejemplo: %1").arg(raiz.datos.linea2) }
    }
    Flow {
        visible: raiz.parte === 0
        Layout.fillWidth: true
        spacing: 6
        Boton { text: qsTr("Sobre esta foto"); checked: !raiz.aparte; enabled: Editor.cuenta > 0; onClicked: raiz.aparte = false }
        Boton { text: qsTr("En su propia diapositiva"); checked: raiz.aparte; onClicked: raiz.aparte = true }
        Boton { text: qsTr("Texto sencillo"); ayuda: qsTr("Agregar un texto sin animación"); onClicked: { raiz.close(); Editor.agregarTexto(uno.text || qsTr("Escribe aquí")); raiz.puesto() } }
        Boton {
            principal: true
            icono: "mas"
            text: qsTr("Agregar título")
            onClicked: {
                raiz.close()
                Editor.usarTitulo(raiz.cual, uno.text, dos.text, raiz.aparte)
                uno.clear()
                dos.clear()
                raiz.puesto()
                Editor.verTitulo()
            }
        }
    }

    // ---- Animación del título elegido
    GridLayout {
        visible: raiz.usada
        Layout.fillWidth: true
        columns: raiz.width > 560 ? 2 : 1
        columnSpacing: 16
        Deslizador { visible: raiz.parte !== 2; Layout.fillWidth: true; nombre: qsTr("Duración"); valor: raiz.capa[raiz.campoDura] ?? 1; de: 0.1; a: 10; decimales: 1; unidad: "s"; neutro: raiz.parte === 3 ? 1 : 1.5; onCambio: v => Editor.cambiarCapa(raiz.campoDura, v) }
        Deslizador { visible: raiz.parte === 2; Layout.fillWidth: true; nombre: qsTr("Fuerza"); valor: raiz.capa.fuerza ?? 0.5; factor: 100; unidad: "%"; neutro: 0.5; onCambio: v => Editor.cambiarCapa("fuerza", v) }
        Deslizador { visible: raiz.parte === 2; Layout.fillWidth: true; nombre: qsTr("Veces por segundo"); valor: raiz.capa.ritmoTexto ?? 0.5; de: 0.05; a: 3; decimales: 2; neutro: 0.5; onCambio: v => Editor.cambiarCapa("ritmoTexto", v) }
        Selector { Layout.fillWidth: true; visible: raiz.parte !== 2 && !raiz.capa.icono; model: Editor.ordenesPiezas; currentIndex: raiz.capa.orden ?? 0; Accessible.name: qsTr("Orden de las letras"); onActivated: i => Editor.cambiarCapa("orden", i) }
    }
    Flow {
        visible: raiz.parte > 0
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: raiz.usada && !raiz.capa.icono ? [qsTr("Por letra"), qsTr("Por palabra"), qsTr("Por renglón")] : []
            Boton {
                required property string modelData
                required property int index
                text: modelData
                checked: raiz.capa.textoPieza === index
                onClicked: { Editor.cambiarCapa("textoPieza", index); calma.restart() }
            }
        }
        Boton { principal: true; icono: "reproducir"; text: qsTr("Verlo en el pase"); onClicked: { raiz.close(); Editor.verTitulo() } }
    }
}
