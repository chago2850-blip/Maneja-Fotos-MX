// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QString>

namespace mf {

// Los golpes del ritmo de una canción, en unidades de baseTiempo desde el inicio del archivo.
// Vacío si no hay sonido o no se nota un ritmo. Lee todo el archivo: no llamar desde el hilo principal.
QList<qint64> golpesDe(const QString &ruta);

} // namespace mf
