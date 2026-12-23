// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

namespace mf {

// Prueba de principio a fin que cualquier copia instalada puede correr con --autoprueba:
// crea medios sintéticos y un proyecto, lo guarda, lo abre, lo exporta y revisa el video.
// Devuelve 0 si todo salió bien.
int autoprueba(const QString &carpeta);

} // namespace mf
