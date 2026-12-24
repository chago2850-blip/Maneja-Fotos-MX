// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "exportador.h"

namespace mf {

// El pase en un solo archivo HTML que se abre en cualquier navegador, sin internet ni programas.
// Lleva el video adentro, las diapositivas que esperan un clic y los botones.
ResultadoExportacion exportarPaseWeb(const Proyecto &p, const QString &ruta, const QString &nombre, const AjustesVideo &ajustes,
                                     QOffscreenSurface *superficie, const std::function<bool(double)> &avance);
// Lo que la página necesita saber: dónde empieza cada diapositiva, cuáles esperan y dónde están los botones.
QJsonObject guionDelPase(const Proyecto &p);

} // namespace mf
