// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "lectores.h"

#include <vector>

namespace mf {

// Cambia la velocidad del sonido sin cambiar su tono: une trozos cortos del original que se
// traslapan, y mueve cada uno un poco para que su onda continúe la del anterior (método WSOLA).
class Estirador {
public:
    // `entrada` es la muestra del archivo donde empieza; `velocidad` 2 dura la mitad.
    Estirador(LectorAudio *lector, qint64 entrada, double velocidad);
    // Muestras estéreo contadas desde `entrada`, ya con la velocidad nueva.
    void leer(qint64 desde, int n, float *salida);

private:
    const float *pedir(qint64 desde, int n); // muestras del archivo, desde la memoria si se puede
    void trozo(qint64 k);                    // deja listo m_salto muestras a partir de k * m_salto
    qint64 lugar(qint64 k) const { return m_entrada + qint64(double(k) * salto * m_velocidad); }

    static constexpr int salto = 1024;   // 21 ms; cada trozo mide el doble
    static constexpr int busqueda = 512; // cuánto se puede mover un trozo a cada lado
    LectorAudio *m_lector;
    qint64 m_entrada;
    double m_velocidad;
    qint64 m_hecho = -1;                 // último trozo calculado
    qint64 m_previo = 0;                 // de dónde se tomó, en el archivo
    std::vector<float> m_listo;
    std::vector<float> m_memoria;
    qint64 m_inicio = 0;                 // muestra del archivo donde empieza la memoria
};

} // namespace mf
