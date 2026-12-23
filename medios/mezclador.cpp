// SPDX-License-Identifier: GPL-3.0-or-later
#include "mezclador.h"
#include "ff.h"

#include <QtLogging>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mf {

static qint64 aMuestras(qint64 t) { return av_rescale(t, muestreo, baseTiempo); }

// Curva de igual potencia, para que un cruce no baje de volumen a la mitad.
static float rampa(qint64 pos, qint64 largo)
{
    if (largo <= 0 || pos >= largo)
        return 1.f;
    return pos <= 0 ? 0.f : float(std::sin(double(pos) / largo * std::numbers::pi / 2));
}

Mezclador::Mezclador(const Proyecto &p)
{
    m_total = aMuestras(p.duracion());
    constexpr qint64 minimo = muestreo / 100; // 10 ms: evita chasquidos en los cortes

    for (const PistaAudio &a : p.audio) {
        const Medio *m = p.medio(a.medio);
        if (!m || a.volumen <= 0)
            continue;
        const qint64 largo = aMuestras(m->duracion - a.entrada);
        const qint64 inicio = aMuestras(a.inicio);
        const qint64 fin = a.repetir ? m_total : std::min(m_total, inicio + largo);
        if (largo <= 0 || fin <= inicio)
            continue;
        m_tramos.push_back({m->ruta, inicio, fin, aMuestras(a.entrada), a.repetir ? largo : 0,
                            std::max(minimo, aMuestras(a.subida)), std::max(minimo, aMuestras(a.bajada)), a.volumen, {}});
    }

    const QList<qint64> inicios = p.inicios();
    for (int i = 0; i < p.diapositivas.size(); ++i) {
        const Diapositiva &d = p.diapositivas[i];
        for (const Capa &c : d.capas) {
            const Medio *m = c.tipo == TipoCapa::Video ? p.medio(c.medio) : nullptr;
            if (!m || !m->tieneAudio || c.silencio || !c.visible || c.volumen <= 0)
                continue;
            const qint64 salida = c.salida > 0 ? std::min(c.salida, m->duracion) : m->duracion;
            const qint64 dura = std::min(d.duracion, salida - c.entrada);
            if (dura <= 0)
                continue;
            m_tramos.push_back({m->ruta, aMuestras(inicios[i]), aMuestras(inicios[i] + dura), aMuestras(c.entrada), 0,
                                std::max(minimo, aMuestras(p.solape(i))), std::max(minimo, aMuestras(p.solape(i + 1))),
                                c.volumen, {}});
        }
    }
}

void Mezclador::leer(qint64 desde, int n, float *salida)
{
    std::fill_n(salida, size_t(n) * 2, 0.f);
    m_buf.resize(size_t(n) * 2);
    for (Tramo &t : m_tramos) {
        qint64 a = std::max(desde, t.inicio);
        const qint64 b = std::min(desde + n, t.fin);
        if (a >= b || t.falla) {
            // Un tramo que ya pasó no necesita mantener su archivo abierto.
            if (desde >= t.fin || desde + n + muestreo < t.inicio)
                t.lector.reset();
            continue;
        }
        try {
            if (!t.lector)
                t.lector = std::make_unique<LectorAudio>(t.ruta);
            while (a < b) {
                qint64 rel = a - t.inicio;
                qint64 k = b - a;
                if (t.vuelta) {
                    rel %= t.vuelta;
                    k = std::min(k, t.vuelta - rel);
                }
                t.lector->leer(t.entrada + rel, int(k), m_buf.data());
                float *s = salida + (a - desde) * 2;
                for (qint64 i = 0; i < k; ++i) {
                    const float g = float(t.volumen) * rampa(a + i - t.inicio, t.subida) * rampa(t.fin - a - i, t.bajada);
                    s[i * 2] += m_buf[size_t(i) * 2] * g;
                    s[i * 2 + 1] += m_buf[size_t(i) * 2 + 1] * g;
                }
                a += k;
            }
        } catch (const ff::Error &e) {
            qWarning("Audio: %s", e.what());
            t.falla = true;
        }
    }
    // Límite suave por encima de 0.9, transparente en el resto.
    for (qint64 i = 0; i < qint64(n) * 2; ++i) {
        const float v = salida[i], m = std::abs(v);
        if (m > 0.9f)
            salida[i] = std::copysign(0.9f + 0.1f * std::tanh((m - 0.9f) / 0.1f), v);
    }
}

} // namespace mf
