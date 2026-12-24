// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QIODevice>
#include <QString>

#include <functional>
#include <vector>

namespace mf {

// Un archivo dentro de la imagen. `escribir` debe entregar justo `tamano` bytes.
struct ArchivoDisco {
    QString nombre;
    qint64 tamano = 0;
    std::function<void(QIODevice *)> escribir;
    qint64 separacion = 0; // sectores que deben quedar libres antes de él
};

// Imagen ISO de un DVD-Video: UDF 1.02, que es lo que leen los reproductores, con ISO 9660 para lo demás.
// Todo va seguido, en el orden dado, dentro de VIDEO_TS. Escribe de principio a fin, sin regresar.
void escribirImagenDvd(QIODevice *salida, const QString &volumen, const std::vector<ArchivoDisco> &archivos); // lanza ff::Error

} // namespace mf
