// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColorSpace>

class QWindow;

namespace mf {

// El perfil de color de la pantalla donde está la ventana, según el sistema. Sin validez si no hay uno:
// en Android y en Wayland el sistema ya hace la conversión desde sRGB.
QColorSpace perfilDePantalla(const QWindow *ventana);

} // namespace mf
