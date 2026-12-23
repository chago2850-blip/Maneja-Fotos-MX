// SPDX-License-Identifier: GPL-3.0-or-later
#include "ritmo.h"
#include "ff.h"
#include "lectores.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <numeric>
#include <vector>

namespace mf {

namespace {

constexpr int paso = muestreo / 100; // la fuerza se mide cada 10 ms

// Cuánto crece la energía en cada instante, sumando graves, medios y agudos por separado
// para que un bombo se note aunque una voz sostenida lo tape.
std::vector<double> ataques(const QString &ruta, qint64 duracion)
{
    LectorAudio lector(ruta);
    const auto n = size_t(aSegundos(duracion) * muestreo / paso);
    std::vector<double> r(n);
    std::vector<float> b(size_t(paso) * 2);
    const std::array cortes{150.0, 2000.0};
    std::array<double, 2> k{}, memoria{};
    for (size_t c = 0; c < cortes.size(); ++c)
        k[c] = 1 - std::exp(-2 * std::numbers::pi * cortes[c] / muestreo);
    std::array<double, 3> antes{};
    for (size_t i = 0; i < n; ++i) {
        lector.leer(qint64(i) * paso, paso, b.data());
        std::array<double, 3> energia{};
        for (int m = 0; m < paso; ++m) {
            const double x = (double(b[size_t(m) * 2]) + double(b[size_t(m) * 2 + 1])) / 2;
            for (size_t c = 0; c < cortes.size(); ++c)
                memoria[c] += k[c] * (x - memoria[c]);
            const std::array banda{memoria[0], memoria[1] - memoria[0], x - memoria[1]};
            for (size_t c = 0; c < banda.size(); ++c)
                energia[c] += banda[c] * banda[c];
        }
        for (size_t c = 0; c < energia.size(); ++c) {
            const double nivel = std::log10(1e-6 + energia[c] / paso);
            if (i > 0)
                r[i] += std::max(0.0, nivel - antes[c]);
            antes[c] = nivel;
        }
    }
    return r;
}

// Quita el promedio de cada segundo y deja la variación en 1, para comparar partes suaves y fuertes.
bool normalizar(std::vector<double> &v)
{
    std::vector<double> suma(v.size() + 1);
    std::partial_sum(v.begin(), v.end(), suma.begin() + 1);
    double cuadrados = 0;
    for (size_t i = 0; i < v.size(); ++i) {
        const size_t a = i > 50 ? i - 50 : 0, b = std::min(v.size(), i + 50);
        v[i] = std::max(0.0, v[i] - (suma[b] - suma[a]) / double(b - a));
        cuadrados += v[i] * v[i];
    }
    const double desvio = std::sqrt(cuadrados / double(v.size()));
    if (desvio < 1e-3)
        return false;
    for (double &x : v)
        x = std::min(x / desvio, 8.0);
    return true;
}

// Pasos entre golpes: lo que más se repite entre 50 y 200 golpes por minuto, con preferencia por 120.
double periodo(const std::vector<double> &v)
{
    constexpr int menor = 30, mayor = 120;
    std::vector<double> parecido(mayor + 2);
    for (int d = menor - 1; d <= mayor + 1 && size_t(d) < v.size(); ++d) {
        double s = 0;
        for (size_t i = size_t(d); i < v.size(); ++i)
            s += v[i] * v[i - size_t(d)];
        const double octavas = std::log2(d / 50.0);
        parecido[size_t(d)] = s / double(v.size() - size_t(d)) * std::exp(-0.5 * octavas * octavas);
    }
    const auto m = std::max_element(parecido.begin() + menor, parecido.begin() + mayor + 1);
    if (*m <= 0)
        return 0;
    // El máximo real cae entre dos pasos: se busca con la parábola que pasa por los tres vecinos.
    const double a = m[-1], c = m[1], curva = a - 2 * *m + c;
    const double ajuste = curva < 0 ? std::clamp((a - c) / (2 * curva), -0.5, 0.5) : 0;
    return double(m - parecido.begin()) + ajuste;
}

} // namespace

QList<qint64> golpesDe(const QString &ruta)
{
    std::vector<double> v;
    try {
        const auto m = analizarMedio(ruta, nullptr);
        if (!m || !m->tieneAudio || m->duracion < 4 * baseTiempo)
            return {};
        v = ataques(ruta, m->duracion);
    } catch (const ff::Error &e) {
        qWarning("Ritmo: %s", e.what());
        return {};
    }
    if (v.empty() || !normalizar(v))
        return {};
    const double p = periodo(v);
    if (p <= 0)
        return {};

    // Programación dinámica (Ellis, 2007): la cadena de golpes que cae en más ataques
    // sin apartarse del compás.
    constexpr double rigidez = 100;
    std::vector<double> puntos(v);
    std::vector<int> previo(v.size(), -1);
    const int cerca = int(std::lround(p / 2)), lejos = int(std::lround(p * 2));
    for (int i = cerca; i < int(v.size()); ++i) {
        double mejor = 0;
        for (int j = std::max(0, i - lejos); j <= i - cerca; ++j) {
            const double desvio = std::log((i - j) / p);
            const double x = puntos[size_t(j)] - rigidez * desvio * desvio;
            if (x > mejor) {
                mejor = x;
                previo[size_t(i)] = j;
            }
        }
        puntos[size_t(i)] += mejor;
    }
    const auto cola = puntos.end() - std::min<qsizetype>(qsizetype(puntos.size()), lejos);
    QList<qint64> r;
    for (int i = int(std::max_element(cola, puntos.end()) - puntos.begin()); i >= 0; i = previo[size_t(i)])
        r.prepend(qint64(i) * baseTiempo / 100);
    return r;
}

} // namespace mf
