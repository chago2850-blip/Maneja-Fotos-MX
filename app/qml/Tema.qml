// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton
import QtQuick

QtObject {
    // Del logo: rosa mexicano, crema de papel, amarillo de cordel y tinta.
    readonly property color rosa: "#D81E72"
    readonly property color rosaClaro: "#F0498F"
    readonly property color crema: "#FFF6E5"
    readonly property color amarillo: "#FFC93C"
    readonly property color tinta: "#3A1029"

    // El área alrededor de la imagen es neutra, para juzgar bien el color de las fotos.
    readonly property color mesa: "#141314"
    readonly property color panel: "#211B1F"
    readonly property color realce: "#2F272C"
    readonly property color borde: "#43383F"
    readonly property color texto: "#F7EFE6"
    readonly property color tenue: "#B9ABB1"

    readonly property string titulos: "Bricolage Grotesque"
    readonly property int radio: 8
    readonly property bool tactil: Editor.movil
    readonly property int alto: tactil ? 44 : 32
    readonly property int letra: tactil ? 15 : 13
}
