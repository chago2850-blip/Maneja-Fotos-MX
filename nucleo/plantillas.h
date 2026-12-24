// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proyecto.h"

#include <vector>

namespace mf {

// Diseños que vienen con la app para vestir un pase completo; se aplican con vestir().
struct InfoPlantilla {
    const char *id;
    const char *nombre, *nota; // se traducen al mostrarse
};
const std::vector<InfoPlantilla> &plantillas();
// Una portada, varios diseños de foto que se van turnando y un cierre. La portada y el cierre solo van
// si traen texto. `lienzo` es el del pase que se va a vestir. Con un id desconocido no trae diapositivas.
Proyecto plantilla(const QString &id, const QString &titulo, const QString &cierre, QSize lienzo);

// El pase vestido con una plantilla. Una foto que perdería casi la mitad al llenar el lienzo, como un retrato en un
// pase horizontal, se muestra completa sobre un fondo borroso. Con `conservar`, cada diapositiva dura lo mismo que antes.
Proyecto conPlantilla(const Proyecto &p, const QString &id, const QString &titulo, const QString &cierre, bool conservar);

} // namespace mf
