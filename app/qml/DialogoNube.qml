// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window

// Trae fotos de enlaces o de una nube propia, y sube a ella lo que se exporta.
Cuadro {
    id: raiz
    required property Nube nube
    property string porSubir // archivo exportado que espera carpeta; vacío al traer
    readonly property bool subiendo: porSubir !== ""
    property var elegidos: ({})
    readonly property int cuantos: Object.keys(elegidos).length
    titulo: subiendo ? qsTr("Subir a tu nube") : qsTr("Traer de internet")
    width: Math.min(480, parent.width - 32)
    onClosed: { elegidos = {}; if (!nube.ocupada) porSubir = "" }

    component Campo: TextField {
        id: campo
        Layout.fillWidth: true
        implicitHeight: Tema.alto + 4
        color: Tema.texto
        placeholderTextColor: Tema.tenue
        font.pixelSize: Tema.letra
        Accessible.name: placeholderText
        background: Rectangle { radius: Tema.radio; color: Tema.mesa; border.color: campo.activeFocus ? Tema.amarillo : Tema.borde }
    }

    Connections {
        target: raiz.nube
        function onCambio() { if (raiz.nube.carpeta !== rejilla.vista) { rejilla.vista = raiz.nube.carpeta; raiz.elegidos = {} } }
        function onTraidos() { raiz.close(); enlaces.clear() }
        function onEnviado() { raiz.porSubir = ""; raiz.close() }
    }

    // ---- Enlaces
    Rotulo { visible: !raiz.subiendo; Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Pega enlaces a fotos, videos o canciones, uno por renglón. Sirven los de Google Drive, Dropbox y Nextcloud si están compartidos con cualquiera que tenga el enlace.") }
    RowLayout {
        visible: !raiz.subiendo
        spacing: 4
        TextArea {
            id: enlaces
            Layout.fillWidth: true
            Layout.preferredHeight: 60
            clip: true
            color: Tema.texto
            placeholderText: "https://"
            placeholderTextColor: Tema.tenue
            font.pixelSize: Tema.letra
            wrapMode: TextEdit.WrapAnywhere
            Accessible.name: qsTr("Enlaces")
            background: Rectangle { radius: Tema.radio; color: Tema.mesa; border.color: enlaces.activeFocus ? Tema.amarillo : Tema.borde }
        }
        Boton { text: qsTr("Traer"); enabled: enlaces.text.trim() !== "" && !raiz.nube.ocupada; onClicked: raiz.nube.traerEnlaces(enlaces.text) }
    }

    // ---- Nube propia
    Seccion { text: raiz.nube.conectada ? raiz.nube.servidor : qsTr("Tu nube") }
    ColumnLayout {
        visible: !raiz.nube.conectada
        Layout.fillWidth: true
        spacing: 6
        Rotulo { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Nextcloud, ownCloud o cualquier servidor con WebDAV. La contraseña no se guarda.") }
        Campo { id: servidor; text: raiz.nube.servidor; placeholderText: qsTr("Dirección, como nube.ejemplo.mx"); inputMethodHints: Qt.ImhUrlCharactersOnly }
        Campo { id: usuario; text: raiz.nube.usuario; placeholderText: qsTr("Usuario") }
        Campo { id: clave; placeholderText: qsTr("Contraseña de aplicación"); echoMode: TextInput.Password; onAccepted: conectar.clicked() }
        Boton {
            id: conectar
            Layout.alignment: Qt.AlignRight
            text: qsTr("Conectar")
            enabled: !raiz.nube.ocupada && servidor.text.trim() !== "" && usuario.text.trim() !== ""
            onClicked: { raiz.nube.conectar(servidor.text, usuario.text, clave.text); clave.clear() }
        }
    }
    ColumnLayout {
        visible: raiz.nube.conectada
        Layout.fillWidth: true
        spacing: 6
        RowLayout {
            Boton { text: qsTr("Subir un nivel"); enabled: raiz.nube.carpeta !== "" && !raiz.nube.ocupada; onClicked: raiz.nube.subirNivel() }
            Rotulo { Layout.fillWidth: true; elide: Text.ElideLeft; text: raiz.nube.carpeta || "/" }
            Boton { plano: true; text: qsTr("Salir"); onClicked: raiz.nube.desconectar() }
        }
        ListView {
            id: rejilla
            property string vista
            Layout.fillWidth: true
            Layout.preferredHeight: 220
            clip: true
            model: raiz.nube.archivos
            spacing: 2
            ScrollBar.vertical: ScrollBar {}
            delegate: Boton {
                id: fila
                required property var modelData
                width: ListView.view.width - 10
                plano: true
                enabled: !raiz.nube.ocupada && (modelData.carpeta || !raiz.subiendo)
                aLaIzquierda: true
                icono: modelData.carpeta ? "grupo" : "foto"
                text: modelData.nombre
                checked: modelData.direccion in raiz.elegidos
                onClicked: {
                    if (modelData.carpeta)
                        return raiz.nube.abrir(modelData.direccion)
                    const e = Object.assign({}, raiz.elegidos)
                    if (modelData.direccion in e) delete e[modelData.direccion]
                    else e[modelData.direccion] = true
                    raiz.elegidos = e
                }
            }
            Rotulo { anchors.centerIn: parent; visible: rejilla.count === 0; text: qsTr("Aquí no hay fotos, videos ni música.") }
        }
        RowLayout {
            Boton { visible: !raiz.subiendo; text: qsTr("Elegir todo"); enabled: rejilla.count > 0; onClicked: raiz.elegidos = Object.fromEntries(raiz.nube.archivos.filter(a => !a.carpeta).map(a => [a.direccion, true])) }
            Item { Layout.fillWidth: true }
            Boton {
                principal: true
                enabled: !raiz.nube.ocupada && (raiz.subiendo || raiz.cuantos > 0)
                text: raiz.subiendo ? qsTr("Subir aquí") : qsTr("Traer %1").arg(raiz.cuantos || "")
                onClicked: raiz.subiendo ? raiz.nube.enviar(raiz.porSubir) : raiz.nube.traer(raiz.nube.archivos.map(a => a.direccion).filter(d => d in raiz.elegidos))
            }
        }
    }

    Rotulo { visible: text !== ""; Layout.fillWidth: true; wrapMode: Text.Wrap; color: Tema.amarillo; text: raiz.nube.error }
    RowLayout {
        visible: raiz.nube.ocupada
        ProgressBar { Layout.fillWidth: true; value: raiz.nube.avance; indeterminate: raiz.nube.avance === 0 }
        Boton { text: qsTr("Cancelar"); onClicked: raiz.nube.cancelar() }
    }
}
