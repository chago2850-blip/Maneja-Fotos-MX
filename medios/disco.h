// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QIODevice>
#include <QString>

#include <functional>
#include <vector>

namespace mf {

// `capitulos`: en qué cuadro del video empieza cada uno; el primero es 0. Lanzan ff::Error.

// Del .vob recién codificado a la imagen ISO de un DVD-Video que empieza solo, con capítulos y sin menú.
void armarDvd(const QString &vob, QIODevice *iso, const QString &nombre, const std::vector<qint64> &capitulos, bool pal,
              const std::function<bool(double)> &avance);
// Del .m2ts recién codificado a la carpeta BDMV que leen los reproductores Blu-ray y AVCHD. Mueve el video adentro.
void armarBluRay(const QString &m2ts, const QString &carpeta, const std::vector<qint64> &capitulos, int alto, int cuadrosNum,
                 int cuadrosDen, const std::function<bool(double)> &avance);

} // namespace mf
