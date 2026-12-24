// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proyecto.h"

namespace mf {

enum class ClaseTitulo { Apertura, Rotulo, Frase, Creditos, Cierre };

struct TipoTitulo {
    const char *id;
    const char *nombre; // traducibles en el contexto «Titulos»
    const char *nota;
    ClaseTitulo clase;
    const char *linea1, *linea2; // lo que dice mientras la persona no escribe lo suyo
};
const std::vector<TipoTitulo> &titulos();

struct Titulo {
    QList<Capa> capas; // de atrás hacia adelante
    int principal = -1; // la que lleva la primera línea
    // Para cuando va sobre una foto: la oscurece un poco para que se lea. Los rótulos no lo llevan.
    QList<Capa> velo;
    // Para cuando va en su propia diapositiva.
    QList<Capa> fondo;
    double segundos = 6;
};
// Un título de cine ya diseñado y animado. `linea2` puede ir vacía. Los tiempos van en unidades del pase.
Titulo armarTitulo(const QString &id, const QString &linea1, const QString &linea2, QSize lienzo, qint64 desde, qint64 duracion);

} // namespace mf
