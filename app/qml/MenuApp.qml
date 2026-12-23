// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls.Basic

Menu {
    id: raiz
    implicitWidth: 260
    background: Rectangle { implicitWidth: 260; color: Tema.realce; radius: Tema.radio; border.color: Tema.borde }
    delegate: OpcionMenu {}
}
