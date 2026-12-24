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
        if (!m || a.silencio || a.volumen <= 0)
            continue;
        const qint64 salida = a.salida > 0 ? std::min(a.salida, m->duracion) : m->duracion;
        const qint64 largo = aMuestras(salida - a.entrada);
        const qint64 inicio = aMuestras(a.inicio);
        const qint64 fin = std::min(m_total, inicio + aMuestras(p.duracion(a)));
        if (largo <= 0 || fin <= inicio)
            continue;
        m_tramos.push_back({m->ruta, inicio, fin, aMuestras(a.entrada), a.repetir ? largo : 0,
                            std::max(minimo, aMuestras(a.subida)), std::max(minimo, aMuestras(a.bajada)), a.volumen,
                            a.curva, a.atenuar, 1, 1.0, {}, {}});
        if (a.voz)
            m_voces.emplace_back(inicio, fin);
    }

    const QList<qint64> inicios = p.inicios();
    for (int i = 0; i < p.diapositivas.size(); ++i) {
        const Diapositiva &d = p.diapositivas[i];
        for (const Capa &c : d.capas) {
            const Medio *m = c.tipo == TipoCapa::Video ? p.medio(c.medio) : nullptr;
            if (!m || !m->tieneAudio || c.silencio || !c.visible || c.volumen <= 0)
                continue;
            const qint64 dura = std::min(d.duracion, c.duracionVideo(m->duracion));
            if (dura <= 0)
                continue;
            m_tramos.push_back({m->ruta, aMuestras(inicios[i]), aMuestras(inicios[i] + dura), aMuestras(c.entrada), 0,
                                std::max(minimo, aMuestras(p.solape(i))), std::max(minimo, aMuestras(p.solape(i + 1))),
                                c.volumen, 1.0, 0, c.velocidad, c.ritmo, {}, {}});
            m_voces.emplace_back(m_tramos.back().inicio, m_tramos.back().fin);
        }
    }
}

float Mezclador::ganancia(const Tramo &t, qint64 muestra) const
{
    double g = t.volumen;
    if (t.curva.animado() || t.curva.inicial() != 1)
        g *= std::max(0.0, t.curva.en(av_rescale(muestra - t.inicio, baseTiempo, muestreo)));
    if (t.ritmo.animado() || t.ritmo.inicial() != 1)
        g *= std::clamp((t.ritmo.en(av_rescale(muestra - t.inicio, baseTiempo, muestreo)) - 0.1) / 0.15, 0.0, 1.0);
    if (t.atenuar > 0) {
        // Baja medio segundo antes de que empiece la voz y vuelve medio segundo después.
        double cerca = 0;
        for (const auto &[a, b] : m_voces) {
            const double lejos = double(std::max({a - muestra, muestra - b, qint64(0)})) / (muestreo / 2);
            cerca = std::max(cerca, 1 - lejos);
        }
        cerca = cerca * cerca * (3 - 2 * cerca);
        g *= 1 - t.atenuar * cerca;
    }
    return float(g);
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
            if (desde >= t.fin || desde + n + muestreo < t.inicio) {
                t.estirador.reset();
                t.lector.reset();
            }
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
                const bool cambia = t.ritmo.animado() || t.ritmo.inicial() != 1;
                if (t.velocidad == 1 && !cambia) {
                    t.lector->leer(t.entrada + rel, int(k), m_buf.data());
                } else {
                    if (!t.estirador && cambia)
                        t.estirador = std::make_unique<Estirador>(t.lector.get(), [entrada = t.entrada, v = t.velocidad, ritmo = t.ritmo](qint64 n) {
                            const double s = ritmo.integral(av_rescale(n, baseTiempo, muestreo));
                            return entrada + qint64(v * s * muestreo / double(baseTiempo));
                        });
                    else if (!t.estirador)
                        t.estirador = std::make_unique<Estirador>(t.lector.get(), t.entrada, t.velocidad);
                    t.estirador->leer(rel, int(k), m_buf.data());
                }
                float *s = salida + (a - desde) * 2;
                // La curva cambia despacio: se calcula cada tantas muestras y se une con rectas.
                constexpr qint64 paso = 128;
                float g0 = 0, g1 = 0;
                for (qint64 i = 0; i < k; ++i) {
                    const qint64 en = (a + i) % paso;
                    if (i == 0 || en == 0) {
                        g0 = ganancia(t, a + i - en);
                        g1 = ganancia(t, a + i - en + paso);
                    }
                    const float g = (g0 + (g1 - g0) * float(en) / paso) * rampa(a + i - t.inicio, t.subida) * rampa(t.fin - a - i, t.bajada);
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
