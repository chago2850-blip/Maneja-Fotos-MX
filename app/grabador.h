// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

#include <memory>

namespace mf {

// Graba el micrófono en un WAV de un canal. El archivo se escribe mientras se graba,
// así que una grabación larga no llena la memoria.
class Grabador {
public:
    Grabador();
    ~Grabador();
    bool iniciar(const QString &ruta); // falso si no hay micrófono o no se puede escribir
    double detener();                  // segundos que quedaron grabados
    bool activo() const;
    double nivel() const; // el pico más reciente, de 0 a 1

private:
    struct Interno;
    std::unique_ptr<Interno> d;
};

} // namespace mf
