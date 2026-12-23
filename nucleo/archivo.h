// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proyecto.h"
#include "zip.h"

namespace mf {

// Un .mfmx es un ZIP con proyecto.json adentro.
bool guardarProyecto(const Proyecto &p, const QString &ruta, QString *error);
std::optional<Proyecto> abrirProyecto(const QString &ruta, QString *error);

// Un respaldo es un ZIP con el pase y copias de todo lo que usa, para llevarlo a otro equipo.
bool guardarRespaldo(const Proyecto &p, QIODevice *a, const std::function<bool(double)> &avance, QString *error);
bool esRespaldo(const QString &ruta);
// Lo descomprime en una carpeta vacía y devuelve la ruta del .mfmx, o vacío si falló.
QString restaurarRespaldo(QIODevice *de, const QString &carpeta, QString *error);

// Identifica un archivo sin leerlo completo: tamaño más el principio y el final.
QString huellaDe(const QString &ruta);

// Busca en una carpeta (y sus subcarpetas) los medios que ya no están en su lugar.
// Devuelve cuántos encontró.
int buscarPerdidos(Proyecto &p, const QString &carpeta);
QStringList mediosPerdidos(const Proyecto &p);

} // namespace mf
