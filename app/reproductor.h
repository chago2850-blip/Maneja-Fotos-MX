// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "nucleo/proyecto.h"

#include <memory>

namespace mf {

// Suena el pase y marca el tiempo: durante la vista previa la imagen sigue al audio.
// Si el equipo no tiene salida de sonido, el tiempo lo marca el reloj del sistema.
class Reproductor {
public:
    Reproductor();
    ~Reproductor();
    void iniciar(const Proyecto &p, qint64 desde);
    void detener();
    bool activo() const;
    qint64 posicion() const;

private:
    struct Interno;
    std::unique_ptr<Interno> d;
};

} // namespace mf
