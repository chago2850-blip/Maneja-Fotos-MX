// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QPainterPath>
#include <QString>

namespace mf {

struct Icono {
    const char *id;
    const char *nombre;
    const char *trazo;
};

// Iconos propios, dibujados en una cuadrícula de 24 por 24.
const QList<Icono> &iconos();
// Vacío si el icono no existe.
QPainterPath caminoIcono(const QString &id);
// El mismo camino en la notación de SVG, para la interfaz. Se rellena con la regla par-impar.
QString svgDeCamino(const QPainterPath &c);

} // namespace mf
