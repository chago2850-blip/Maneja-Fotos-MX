// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proyecto.h"

namespace mf {

// Un .mfmx es un ZIP con proyecto.json adentro.
bool guardarProyecto(const Proyecto &p, const QString &ruta, QString *error);
std::optional<Proyecto> abrirProyecto(const QString &ruta, QString *error);

// Identifica un archivo sin leerlo completo: tamaño más el principio y el final.
QString huellaDe(const QString &ruta);

// Busca en una carpeta (y sus subcarpetas) los medios que ya no están en su lugar.
// Devuelve cuántos encontró.
int buscarPerdidos(Proyecto &p, const QString &carpeta);
QStringList mediosPerdidos(const Proyecto &p);

} // namespace mf
