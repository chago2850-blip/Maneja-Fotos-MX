// SPDX-License-Identifier: GPL-3.0-or-later
#include "estirador.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mf {

Estirador::Estirador(LectorAudio *lector, qint64 entrada, double velocidad)
    : Estirador(lector, [=](qint64 n) { return entrada + qint64(double(n) * velocidad); })
{
}

Estirador::Estirador(LectorAudio *lector, std::function<qint64(qint64)> lugar)
    : m_lector(lector), m_lugar(std::move(lugar)), m_listo(size_t(salto) * 2)
{
}

const float *Estirador::pedir(qint64 desde, int n)
{
    const qint64 fin = m_inicio + qint64(m_memoria.size() / 2);
    if (m_memoria.empty() || desde < m_inicio || desde > fin) {
        m_memoria.clear();
        m_inicio = desde;
    } else if (desde - m_inicio > muestreo) {
        // Solo se guarda lo reciente: los trozos avanzan siempre hacia adelante.
        const qint64 sobra = desde - m_inicio - muestreo / 2;
        m_memoria.erase(m_memoria.begin(), m_memoria.begin() + sobra * 2);
        m_inicio += sobra;
    }
    const qint64 hay = m_inicio + qint64(m_memoria.size() / 2);
    if (desde + n > hay) {
        const int faltan = int(std::max<qint64>(desde + n - hay, 4096));
        m_memoria.resize(m_memoria.size() + size_t(faltan) * 2);
        m_lector->leer(hay, faltan, m_memoria.data() + (hay - m_inicio) * 2);
    }
    return m_memoria.data() + (desde - m_inicio) * 2;
}

void Estirador::trozo(qint64 k)
{
    if (k == m_hecho)
        return;
    if (k != m_hecho + 1 || m_hecho < 0)
        m_previo = lugar(k - 1);
    // Lo que seguiría de forma natural después del trozo anterior.
    const qint64 sigue = m_previo + salto;
    const qint64 ideal = lugar(k);
    const qint64 base = std::min(sigue, ideal - busqueda);
    const float *m = pedir(base, int(std::max(sigue + salto, ideal + busqueda + salto) - base));
    const float *natural = m + (sigue - base) * 2, *candidatos = m + (ideal - busqueda - base) * 2;
    auto parecido = [&](int mover, int cada) {
        double cruz = 0, energia = 1e-9;
        const float *c = candidatos + mover * 2;
        for (int i = 0; i < salto; i += cada) {
            const double x = natural[i * 2] + natural[i * 2 + 1], y = c[i * 2] + c[i * 2 + 1];
            cruz += x * y;
            energia += y * y;
        }
        return cruz / std::sqrt(energia);
    };
    int mejor = busqueda;
    double maximo = parecido(busqueda, 8);
    for (int i = 0; i <= busqueda * 2; i += 8)
        if (const double p = parecido(i, 8); p > maximo) {
            maximo = p;
            mejor = i;
        }
    const int cerca = mejor;
    maximo = parecido(mejor, 2);
    for (int i = std::max(0, cerca - 7); i <= std::min(busqueda * 2, cerca + 7); ++i)
        if (const double p = parecido(i, 2); p > maximo) {
            maximo = p;
            mejor = i;
        }
    const float *nuevo = candidatos + mejor * 2;
    for (int i = 0; i < salto; ++i) {
        const float g = float(0.5 - 0.5 * std::cos(std::numbers::pi * (i + 0.5) / salto));
        for (int c : {0, 1})
            m_listo[size_t(i * 2 + c)] = natural[i * 2 + c] * (1 - g) + nuevo[i * 2 + c] * g;
    }
    m_previo = ideal - busqueda + mejor;
    m_hecho = k;
}

void Estirador::leer(qint64 desde, int n, float *salida)
{
    while (n > 0) {
        const qint64 k = desde / salto;
        const int en = int(desde % salto), cuantas = std::min(n, salto - en);
        trozo(k);
        std::copy_n(m_listo.data() + en * 2, size_t(cuantas) * 2, salida);
        salida += cuantas * 2;
        desde += cuantas;
        n -= cuantas;
    }
}

} // namespace mf
