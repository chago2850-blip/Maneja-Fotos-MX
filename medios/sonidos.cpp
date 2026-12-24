// SPDX-License-Identifier: GPL-3.0-or-later
#include "sonidos.h"
#include "lectores.h"

#include <QCoreApplication>
#include <QFile>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace mf {

namespace {

constexpr double dosPi = 2 * std::numbers::pi;

// Azar siempre igual, para que el mismo efecto sea el mismo archivo en todos los equipos.
class Azar {
public:
    explicit Azar(quint32 semilla) : m(semilla) {}
    double uno() // de 0 a 1
    {
        m = m * 1664525u + 1013904223u;
        return (m >> 8) / double(1 << 24);
    }
    double ruido() { return uno() * 2 - 1; }

private:
    quint32 m;
};

// Filtro de estado variable (forma de Simper): deja pasar los graves, una banda o los agudos.
class Filtro {
public:
    enum Tipo { Graves, Banda, Agudos };
    double paso(double x, double hz, double q, Tipo tipo)
    {
        const double g = std::tan(std::numbers::pi * std::min(hz, muestreo * 0.45) / muestreo), k = 1 / q;
        const double a = 1 / (1 + g * (g + k)), v3 = x - ic2;
        const double v1 = a * ic1 + g * a * v3, v2 = ic2 + g * v1;
        ic1 = 2 * v1 - ic1;
        ic2 = 2 * v2 - ic2;
        return tipo == Graves ? v2 : tipo == Banda ? v1 * k : x - k * v1 - v2;
    }

private:
    double ic1 = 0, ic2 = 0;
};

struct Pista {
    std::vector<float> b;
    explicit Pista(double segundos) : b(size_t(segundos * muestreo) * 2) {}
    size_t cuadros() const { return b.size() / 2; }
    // Suma una muestra; `lado` va de -1, a la izquierda, a 1, a la derecha.
    void sumar(size_t i, double v, double lado = 0)
    {
        if (i >= cuadros())
            return;
        const double a = (lado + 1) * std::numbers::pi / 4;
        b[i * 2] += float(v * std::cos(a));
        b[i * 2 + 1] += float(v * std::sin(a));
    }
    // Deja el máximo en `tope` y apaga el final para que no truene.
    std::vector<float> lista(double tope, double salida = 0.02)
    {
        float m = 1e-6f;
        for (float v : b)
            m = std::max(m, std::abs(v));
        const auto n = cuadros(), fin = std::min(n, size_t(salida * muestreo));
        for (size_t i = 0; i < n; ++i) {
            const double g = tope / m * (n - i < fin ? double(n - i) / double(fin) : 1.0);
            b[i * 2] = float(b[i * 2] * g);
            b[i * 2 + 1] = float(b[i * 2 + 1] * g);
        }
        return std::move(b);
    }
    // Une el final con el principio, para repetirse sin que se note.
    std::vector<float> vuelta(double cruce, double tope)
    {
        const auto n = cuadros(), k = size_t(cruce * muestreo);
        for (size_t i = 0; i < k; ++i) {
            const double x = double(i) / double(k);
            for (size_t c = 0; c < 2; ++c)
                b[i * 2 + c] = float(b[i * 2 + c] * std::sqrt(x) + b[(n - k + i) * 2 + c] * std::sqrt(1 - x));
        }
        b.resize((n - k) * 2);
        return lista(tope, 0);
    }
};

// Un golpe de campana: parciales que no son múltiplos exactos y se apagan más pronto cuanto más agudos.
void campana(Pista &p, double cuando, double hz, double dura, double fuerza, double lado = 0)
{
    constexpr double parciales[] = {0.5, 1, 1.19, 1.5, 2, 2.74, 3.76, 5.1};
    constexpr double niveles[] = {0.35, 1, 0.5, 0.35, 0.6, 0.35, 0.2, 0.12};
    const auto desde = size_t(cuando * muestreo);
    for (size_t k = 0; k < std::size(parciales); ++k)
        for (size_t i = 0; i < size_t(dura * muestreo); ++i) {
            const double t = double(i) / muestreo;
            p.sumar(desde + i, fuerza * niveles[k] * std::exp(-t * (4 / dura) * (0.6 + parciales[k] * 0.5))
                                   * std::min(1.0, t * 800) * std::sin(dosPi * hz * parciales[k] * t), lado);
        }
}

// Ruido por una banda, con un apagado exponencial: palmadas, golpes secos, tambores.
void chasquido(Pista &p, Azar &azar, double cuando, double hz, double q, double caida, double fuerza, double lado = 0)
{
    Filtro f;
    const auto desde = size_t(cuando * muestreo);
    for (size_t i = 0; i < size_t(5 / caida * muestreo); ++i)
        p.sumar(desde + i, fuerza * std::exp(-double(i) / muestreo * caida) * f.paso(azar.ruido(), hz, q, Filtro::Banda), lado);
}

} // namespace

const std::vector<EfectoSonido> &efectosSonido()
{
    static const std::vector<EfectoSonido> lista = {
        {"campanita", QT_TRANSLATE_NOOP("Sonidos", "Campanita"), false},
        {"campanas", QT_TRANSLATE_NOOP("Sonidos", "Campanas"), false},
        {"brillo", QT_TRANSLATE_NOOP("Sonidos", "Brillo"), false},
        {"camara", QT_TRANSLATE_NOOP("Sonidos", "Cámara"), false},
        {"burbuja", QT_TRANSLATE_NOOP("Sonidos", "Burbuja"), false},
        {"barrido", QT_TRANSLATE_NOOP("Sonidos", "Barrido"), false},
        {"golpe", QT_TRANSLATE_NOOP("Sonidos", "Golpe"), false},
        {"redoble", QT_TRANSLATE_NOOP("Sonidos", "Redoble"), false},
        {"matraca", QT_TRANSLATE_NOOP("Sonidos", "Matraca"), false},
        {"cohetes", QT_TRANSLATE_NOOP("Sonidos", "Cohetes"), false},
        {"aplausos", QT_TRANSLATE_NOOP("Sonidos", "Aplausos"), false},
        {"reloj", QT_TRANSLATE_NOOP("Sonidos", "Reloj"), true},
        {"olas", QT_TRANSLATE_NOOP("Sonidos", "Olas"), true},
        {"lluvia", QT_TRANSLATE_NOOP("Sonidos", "Lluvia"), true},
        {"viento", QT_TRANSLATE_NOOP("Sonidos", "Viento"), true},
    };
    return lista;
}

std::vector<float> generarSonido(const QString &id)
{
    Azar azar(20261223);
    if (id == u"campanita") {
        Pista p(2);
        campana(p, 0, 1568, 1.9, 1);
        return p.lista(0.7);
    }
    if (id == u"campanas") {
        Pista p(7);
        constexpr double notas[] = {523.25, 440, 392, 523.25, 392, 440, 523.25, 392};
        for (size_t i = 0; i < std::size(notas); ++i)
            campana(p, double(i) * 0.42, notas[i], 3.5, 1, i % 2 ? 0.35 : -0.35);
        return p.lista(0.75, 0.5);
    }
    if (id == u"brillo") {
        Pista p(2.2);
        for (int i = 0; i < 14; ++i)
            campana(p, i * 0.07, 1046.5 * std::pow(2, (std::array{0, 2, 4, 7, 9}[size_t(i % 5)] + 12 * (i / 5)) / 12.0), 0.9, 0.7,
                    std::sin(i * 1.3) * 0.7);
        return p.lista(0.55, 0.3);
    }
    if (id == u"camara") {
        Pista p(0.45);
        for (const auto [t, hz, fuerza] : {std::array{0.0, 3200.0, 1.0}, {0.02, 1500.0, 0.7}, {0.13, 2600.0, 0.9}, {0.155, 1100.0, 0.6}})
            chasquido(p, azar, t, hz, 1.2, 160, fuerza);
        return p.lista(0.8);
    }
    if (id == u"burbuja") {
        Pista p(0.25);
        double fase = 0;
        for (size_t i = 0; i < p.cuadros(); ++i) {
            const double t = double(i) / muestreo;
            fase += dosPi * (280 + 900 * std::min(1.0, t * 12)) / muestreo;
            p.sumar(i, std::sin(fase) * std::exp(-t * 26) * std::min(1.0, t * 400));
        }
        return p.lista(0.7);
    }
    if (id == u"barrido") {
        Pista p(1.1);
        Filtro f;
        for (size_t i = 0; i < p.cuadros(); ++i) {
            const double x = double(i) / double(p.cuadros()), alto = std::pow(std::sin(std::numbers::pi * x), 2.0);
            p.sumar(i, alto * f.paso(azar.ruido(), 300 + 4200 * alto, 1.4, Filtro::Banda), x * 1.6 - 0.8);
        }
        return p.lista(0.7);
    }
    if (id == u"golpe") {
        Pista p(1.6);
        double fase = 0;
        for (size_t i = 0; i < p.cuadros(); ++i) {
            const double t = double(i) / muestreo;
            fase += dosPi * (42 + 90 * std::exp(-t * 22)) / muestreo;
            p.sumar(i, std::sin(fase) * std::exp(-t * 3.2) * std::min(1.0, t * 900));
        }
        chasquido(p, azar, 0, 900, 0.7, 45, 0.7);
        return p.lista(0.9, 0.2);
    }
    if (id == u"redoble") {
        Pista p(3.2);
        double t = 0;
        for (int i = 0; t < 2.4; ++i, t += 0.032 + 0.006 * azar.uno())
            chasquido(p, azar, t, 1900, 0.6, 30, 0.25 + 0.55 * t / 2.4, i % 2 ? 0.2 : -0.2);
        chasquido(p, azar, 2.5, 1500, 0.5, 14, 1.6);
        chasquido(p, azar, 2.5, 6500, 0.6, 5, 1.1);
        return p.lista(0.85, 0.2);
    }
    if (id == u"matraca") {
        Pista p(1.7);
        double t = 0;
        for (int i = 0; t < 1.55; ++i, t += 0.021 + 0.006 * std::sin(i * 0.35)) {
            chasquido(p, azar, t, 1350 + 250 * azar.ruido(), 3.5, 130, 1);
            chasquido(p, azar, t, 3400, 2, 220, 0.5);
        }
        return p.lista(0.8);
    }
    if (id == u"cohetes") {
        Pista p(4.6);
        for (int k = 0; k < 3; ++k) {
            const double inicio = k * 0.75, lado = std::array{-0.6, 0.5, 0.0}[size_t(k)];
            double fase = 0;
            for (size_t i = 0; i < size_t(0.8 * muestreo); ++i) {
                const double x = double(i) / (0.8 * muestreo);
                fase += dosPi * (900 + 1700 * x + 40 * std::sin(x * 90)) / muestreo;
                p.sumar(size_t(inicio * muestreo) + i, 0.12 * std::sin(fase) * std::sin(std::numbers::pi * x), lado);
            }
            chasquido(p, azar, inicio + 0.85, 140, 0.5, 5, 3, lado);
            chasquido(p, azar, inicio + 0.85, 900, 0.5, 9, 0.9, lado);
            for (int i = 0; i < 45; ++i)
                chasquido(p, azar, inicio + 1.05 + azar.uno() * 1.2, 2500 + 4000 * azar.uno(), 2, 200, 0.5 * azar.uno(), lado + azar.ruido() * 0.35);
        }
        return p.lista(0.85, 0.6);
    }
    if (id == u"aplausos") {
        Pista p(5.5);
        // Cada persona aplaude a su paso, y todas se van callando.
        for (int persona = 0; persona < 36; ++persona) {
            const double hz = 900 + 1500 * azar.uno(), ritmo = 0.17 + 0.1 * azar.uno(), lado = azar.ruido() * 0.9;
            const double fuerza = 0.35 + 0.65 * azar.uno(), hasta = 3.2 + 2.1 * azar.uno();
            for (double t = azar.uno() * 0.5; t < hasta; t += ritmo * (0.9 + 0.2 * azar.uno()))
                chasquido(p, azar, t, hz * (0.9 + 0.2 * azar.uno()), 1.1, 75, fuerza * std::min(1.0, (hasta - t) * 1.2 + 0.1), lado);
        }
        return p.lista(0.8, 0.3);
    }
    if (id == u"reloj") {
        Pista p(2);
        for (int i = 0; i < 2; ++i) {
            chasquido(p, azar, i, i ? 1900 : 2500, 6, 90, 1);
            chasquido(p, azar, i + 0.012, i ? 3800 : 5000, 4, 160, 0.4);
        }
        return p.lista(0.55);
    }
    if (id == u"olas" || id == u"viento" || id == u"lluvia") {
        constexpr double cruce = 1.5;
        Pista p(12 + cruce);
        Filtro f[2], g[2];
        for (size_t i = 0; i < p.cuadros(); ++i) {
            const double t = double(i) / muestreo;
            for (int c = 0; c < 2; ++c) {
                const double r = azar.ruido();
                double v = 0;
                if (id == u"olas") {
                    // Dos olas de distinto paso: cada una crece despacio y rompe más aguda.
                    const double a = std::pow(0.5 + 0.5 * std::sin(dosPi * t / 6 - 1.2 + c * 0.3), 2.5),
                                 b = std::pow(0.5 + 0.5 * std::sin(dosPi * t / 4 + 1.9 - c * 0.2), 3.0);
                    v = (0.12 + a) * f[c].paso(r, 350 + 1500 * a, 0.6, Filtro::Graves)
                        + 0.35 * b * g[c].paso(r, 1200 + 2600 * b, 0.7, Filtro::Banda);
                } else if (id == u"viento") {
                    const double a = 0.5 + 0.3 * std::sin(dosPi * t / 6 + c * 0.4) + 0.2 * std::sin(dosPi * t / 2.4 + 1);
                    v = (0.25 + a) * f[c].paso(r, 260 + 520 * a, 3.5, Filtro::Banda) + 0.15 * g[c].paso(r, 200, 0.7, Filtro::Graves);
                } else {
                    v = 0.55 * f[c].paso(r, 1400, 0.6, Filtro::Agudos) * (0.9 + 0.1 * std::sin(dosPi * t / 3));
                }
                p.b[i * 2 + size_t(c)] += float(v);
            }
        }
        if (id == u"lluvia")
            for (int i = 0; i < 900; ++i) // gotas cercanas
                chasquido(p, azar, azar.uno() * (12 + cruce), 1800 + 5200 * azar.uno(), 5, 260, 1.6 * azar.uno(), azar.ruido());
        return p.vuelta(cruce, id == u"lluvia" ? 0.5 : 0.6);
    }
    return {};
}

QByteArray encabezadoWav(quint32 bytes, int canales)
{
    QByteArray r;
    auto texto = [&](const char *t) { r.append(t, 4); };
    auto numero = [&](quint32 v, int n) {
        const quint32 le = qToLittleEndian(v);
        r.append(reinterpret_cast<const char *>(&le), n);
    };
    texto("RIFF");
    numero(bytes + 36, 4);
    texto("WAVE");
    texto("fmt ");
    numero(16, 4);
    numero(1, 2);
    numero(quint32(canales), 2);
    numero(muestreo, 4);
    numero(quint32(muestreo * canales * 2), 4);
    numero(quint32(canales * 2), 2);
    numero(16, 2);
    texto("data");
    numero(bytes, 4);
    return r;
}

bool escribirWav(const QString &ruta, const std::vector<float> &muestras, int canales)
{
    QByteArray pcm(qsizetype(muestras.size() * 2), Qt::Uninitialized);
    for (size_t i = 0; i < muestras.size(); ++i)
        qToLittleEndian(qint16(std::lround(std::clamp(muestras[i], -1.f, 1.f) * 32767)), pcm.data() + i * 2);
    QFile f(ruta);
    return f.open(QIODevice::WriteOnly) && f.write(encabezadoWav(quint32(pcm.size()), canales)) > 0 && f.write(pcm) == pcm.size()
           && f.flush();
}

} // namespace mf
