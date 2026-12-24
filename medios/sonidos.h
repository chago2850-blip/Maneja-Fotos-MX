// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

#include <vector>

namespace mf {

// Efectos de sonido que la app calcula desde cero: no hay grabaciones de nadie.
struct EfectoSonido {
    const char *id;
    const char *nombre; // se traduce al mostrarse
    bool ambiente;      // largo y parejo, pensado para repetirse de fondo
};
const std::vector<EfectoSonido> &efectosSonido();

// Muestras estéreo intercaladas, entre -1 y 1. Siempre el mismo resultado; vacío si no existe.
std::vector<float> generarSonido(const QString &id);

// WAV de 16 bits a 48 kHz.
bool escribirWav(const QString &ruta, const std::vector<float> &muestras, int canales);
// El encabezado de un WAV con esa cantidad de bytes de sonido.
QByteArray encabezadoWav(quint32 bytes, int canales);

} // namespace mf
