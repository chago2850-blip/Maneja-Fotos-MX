// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "lectores.h"

#include <functional>
#include <vector>

namespace mf {

// Cambia la velocidad del sonido sin cambiar su tono: une trozos cortos del original que se
// traslapan, y mueve cada uno un poco para que su onda continúe la del anterior (método WSOLA).
class Estirador {
public:
    // `entrada` es la muestra del archivo donde empieza; `velocidad` 2 dura la mitad.
    Estirador(LectorAudio *lector, qint64 entrada, double velocidad);
    // `lugar` dice qué muestra del archivo toca en cada muestra de salida; sirve para velocidades que cambian.
    Estirador(LectorAudio *lector, std::function<qint64(qint64)> lugar);
    // Muestras estéreo contadas desde `entrada`, ya con la velocidad nueva.
    void leer(qint64 desde, int n, float *salida);

private:
    const float *pedir(qint64 desde, int n); // muestras del archivo, desde la memoria si se puede
    void trozo(qint64 k);                    // deja listo m_salto muestras a partir de k * m_salto
    qint64 lugar(qint64 k) const { return m_lugar(k * salto); }

    static constexpr int salto = 1024;   // 21 ms; cada trozo mide el doble
    static constexpr int busqueda = 512; // cuánto se puede mover un trozo a cada lado
    LectorAudio *m_lector;
    std::function<qint64(qint64)> m_lugar;
    qint64 m_hecho = -1;                 // último trozo calculado
    qint64 m_previo = 0;                 // de dónde se tomó, en el archivo
    std::vector<float> m_listo;
    std::vector<float> m_memoria;
    qint64 m_inicio = 0;                 // muestra del archivo donde empieza la memoria
};

} // namespace mf
