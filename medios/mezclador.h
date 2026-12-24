// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "estirador.h"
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
        Animable curva = 1.0;
        double atenuar = 0;
        double velocidad = 1;
        Animable ritmo = 1.0; // cambia la velocidad; con el video casi detenido no hay sonido
        std::unique_ptr<LectorAudio> lector;
        std::unique_ptr<Estirador> estirador; // si la velocidad no es la normal
        bool falla = false;
    };
    float ganancia(const Tramo &t, qint64 muestra) const; // curva y atenuación, sin las rampas

    std::vector<Tramo> m_tramos;
    std::vector<std::pair<qint64, qint64>> m_voces; // cuándo suena un video o una voz, para bajar la música
    std::vector<float> m_buf;
    qint64 m_total = 0;
};

} // namespace mf
