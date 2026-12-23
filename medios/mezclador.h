// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "lectores.h"

#include <map>

namespace mf {

// Suma la música y el sonido de los videos. Igual que la imagen, el resultado
// depende solo del proyecto y de la muestra pedida.
class Mezclador {
public:
    explicit Mezclador(const Proyecto &p);
    void leer(qint64 desde, int n, float *salida); // estéreo intercalado, limitado a ±1
    qint64 total() const { return m_total; }

private:
    struct Tramo {
        QString ruta;
        qint64 inicio, fin;   // muestras en el pase
        qint64 entrada;       // muestra en el archivo
        qint64 vuelta;        // largo de la repetición, 0 si no se repite
        qint64 subida, bajada;
        double volumen;
        std::unique_ptr<LectorAudio> lector;
        bool falla = false;
    };
    std::vector<Tramo> m_tramos;
    std::vector<float> m_buf;
    qint64 m_total = 0;
};

} // namespace mf
