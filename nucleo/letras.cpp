// SPDX-License-Identifier: GPL-3.0-or-later
// Cómo se mueven los títulos: pieza por pieza y completos.
#include "proyecto.h"

#include <QtMath>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mf {

namespace {

constexpr double pi = std::numbers::pi;

// Un azar fijo de 0 a 1: la exportación debe verse igual que la vista previa.
double azar(int a, int b)
{
    quint32 h = quint32(a) * 374761393u + quint32(b) * 668265263u + 1274126177u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return double((h ^ (h >> 16)) & 0xFFFFFFu) / double(0xFFFFFF);
}

// Llega, se pasa un poco y regresa.
double pasarse(double a)
{
    const double x = a - 1;
    return 1 + 2.7 * x * x * x + 1.7 * x * x;
}
double resorte(double a) { return a <= 0 ? 0 : a >= 1 ? 1 : 1 + std::pow(2, -9 * a) * std::sin((a * 8 - 0.75) * 2 * pi / 3); }
double rebote(double a)
{
    if (a < 0.45)
        return a * a / 0.2025;
    if (a < 0.8) {
        const double x = (a - 0.625) / 0.175;
        return 0.82 + 0.18 * x * x;
    }
    const double x = (a - 0.9) / 0.1;
    return 0.96 + 0.04 * x * x;
}

// `falta` va de 1, fuera de lugar, a 0, en su lugar. `sentido` es 1 al entrar y -1 al salir.
void mover(EstadoPieza &r, MovimientoTexto m, double falta, double sentido, const TurnoPieza &p)
{
    using M = MovimientoTexto;
    if (falta <= 0 || m == M::Ninguno)
        return;
    const double f = falta * falta, avance = 1 - falta;
    const bool entra = sentido > 0;
    const auto rnd = [&](int k) { return azar(p.indice, k) - 0.5; };
    const auto ver = [&](double aprisa) { r.opacidad *= std::min(1.0, avance * aprisa); };
    switch (m) {
    case M::Ninguno: return;
    case M::Aparecer: ver(1); break;
    case M::Subir: r.dy += 0.8 * f * sentido; ver(1); break;
    case M::Bajar: r.dy -= 0.8 * f * sentido; ver(1); break;
    case M::Lateral: r.dx += 1.2 * f * sentido; ver(1); break;
    case M::Crecer: r.escala *= 1 - f; ver(1); break;
    case M::Girar:
        r.giro += 90 * f * sentido;
        r.escala *= 1 - 0.5 * f;
        ver(1);
        break;
    case M::Escribir: r.opacidad = 0; break;
    case M::Enfoque: r.desenfoque += 0.55 * f; ver(1); break;
    case M::Cine:
        r.desenfoque += 0.22 * f;
        r.escala *= 1 + 0.3 * f * sentido;
        r.dx -= 0.22 * p.lugar.x() * f * sentido;
        ver(1);
        break;
    case M::Caer: r.dy += entra ? -2.6 * (1 - rebote(avance)) : 3 * f; ver(4); break;
    case M::Rebotar: r.escala *= std::max(0.0, entra ? pasarse(avance) : 1 - f); ver(4); break;
    case M::Estampar:
        r.escala *= 1 + 3 * f * falta;
        r.desenfoque += 0.12 * f;
        ver(2.2);
        break;
    case M::Resorte: r.dy += entra ? 1.2 * (1 - resorte(avance)) : -1.4 * f; ver(3); break;
    case M::Voltear: r.giroX += 100 * f * sentido; ver(2); break;
    case M::Puerta: r.giroY += 100 * f * sentido; ver(2); break;
    case M::Rodar:
        r.giro -= 360 * f * sentido;
        r.dx -= 3 * f * sentido;
        ver(2);
        break;
    case M::Ola: r.dy += 0.9 * falta * std::sin(avance * 2.5 * pi + 1.2) * sentido; ver(1.6); break;
    case M::Remolino:
        r.giro += 300 * f * sentido;
        r.dx += 2.2 * f * std::cos(5 * falta + p.indice);
        r.dy += 2.2 * f * std::sin(5 * falta + p.indice);
        r.escala *= 1 - 0.7 * f;
        ver(1.5);
        break;
    case M::Reunir:
        r.dx += 10 * rnd(1) * f;
        r.dy += 7 * rnd(2) * f;
        r.giro += 400 * rnd(3) * f;
        r.escala *= 1 + 1.2 * rnd(4) * f;
        ver(1.6);
        break;
    case M::Descubrir: r.parte = entra ? QRectF(0, 0, 1 - f, 1) : QRectF(f, 0, 1 - f, 1); break;
    case M::Asomar:
        // Sale de detrás de su propio renglón: se corta lo que aún no llega.
        r.parte = entra ? QRectF(0, 0, 1, 1 - f) : QRectF(0, f, 1, 1 - f);
        r.corre = f * sentido;
        break;
    case M::Abrir: r.parte = QRectF(0, f / 2, 1, 1 - f); break;
    case M::Destello:
        r.tinta = QColor::fromRgbF(1, 1, 1, float(falta));
        r.luz = std::sqrt(falta);
        r.escala *= 1 + 0.15 * f;
        ver(4);
        break;
    case M::Incandescente:
        r.tinta = QColor::fromRgbF(1.f, float(0.25 + 0.55 * falta), float(0.05 + 0.4 * f), float(std::pow(falta, 0.6)));
        r.luz = std::sqrt(falta);
        r.desenfoque += 0.05 * f;
        ver(2.5);
        break;
    case M::Neon:
        // Los tubos prenden y fallan hasta que se quedan encendidos.
        r.opacidad *= azar(int(avance * 11), p.indice * 7 + 3) < avance * avance * 1.3 ? 1 : 0.1;
        r.luz = 0.6 * falta;
        break;
    case M::Falla: {
        const int paso = int(avance * 12);
        r.dx += 1.6 * (azar(paso, p.indice + 11) - 0.5) * falta;
        r.dy += 0.3 * (azar(paso, p.indice + 29) - 0.5) * falta;
        r.separacion = falta;
        r.ancho *= 1 + 0.8 * (azar(paso, p.indice + 47) - 0.5) * falta;
        r.opacidad *= azar(paso, p.indice + 61) < 0.25 + avance ? 1 : 0;
        break;
    }
    case M::Rafaga:
        r.dx += 8 * f * sentido;
        r.ancho *= 1 + 2.2 * f;
        r.desenfoque += 0.1 * falta;
        ver(1.6);
        break;
    case M::CaidaLibre:
        r.dy -= 2.6 * f * sentido;
        r.giro += 260 * rnd(5) * f;
        ver(2);
        break;
    case M::Lejos:
        r.escala *= 1 - 0.94 * f;
        r.desenfoque += 0.1 * falta;
        ver(1.4);
        break;
    case M::Humo:
        r.desenfoque += 0.45 * f;
        r.dy -= (0.5 + 0.8 * azar(p.indice, 6)) * f;
        r.dx += 1.2 * rnd(7) * f;
        r.escala *= 1 + 0.5 * f;
        r.giro += 50 * rnd(8) * f;
        r.opacidad *= avance * avance;
        break;
    case M::Polvo:
        r.ruido = 1;
        r.borrado = falta;
        r.dx += 0.5 * f;
        r.dy -= 0.15 * f;
        break;
    case M::Tinta:
        r.ruido = 2;
        r.borrado = falta;
        break;
    case M::Persiana: r.alto *= 1 - f; break;
    case M::Acordeon: r.ancho *= 1 - f; break;
    }
}

} // namespace

EstadoPieza estadoDePieza(const AnimacionTexto &a, const TurnoPieza &p, int total, qint64 t, qint64 duracion)
{
    EstadoPieza r;
    const auto seguro = [&](qint64 d) { return double(std::clamp<qint64>(d, 1, std::max<qint64>(1, duracion / 2))); };
    // Las piezas se mueven una tras otra, pero cada una empieza antes de que termine la anterior.
    const auto una = [&](MovimientoTexto m, double d) {
        return m == MovimientoTexto::Escribir ? d / total : total > 1 ? d * std::max(0.35, 1.0 / total) : d;
    };
    const auto falta = [&](MovimientoTexto m, double pasado, double d) {
        if (m == MovimientoTexto::Ninguno)
            return 0.0;
        const double avance = (pasado - (d - una(m, d)) * p.turno) / una(m, d);
        return m == MovimientoTexto::Escribir ? (avance > 0 ? 0.0 : 1.0) : 1 - std::clamp(avance, 0.0, 1.0);
    };
    const double entrada = seguro(a.duraEntrada), salida = seguro(a.duraSalida);
    mover(r, a.entra, falta(a.entra, double(t), entrada), 1, p);
    // Salen en el mismo orden en que entraron; la última termina justo al final.
    double yaSalio = 0;
    if (a.sale != MovimientoTexto::Ninguno && double(t) > double(duracion) - salida)
        yaSalio = 1 - falta(a.sale, double(t) - (double(duracion) - salida), salida);
    mover(r, a.sale, yaSalio, -1, p);
    // Los tubos apagados se alcanzan a ver, pero no aparecen ni se van de golpe.
    if (a.entra == MovimientoTexto::Neon)
        r.opacidad *= std::clamp(double(t) / (0.25 * entrada), 0.0, 1.0);
    if (a.sale == MovimientoTexto::Neon)
        r.opacidad *= std::clamp(double(duracion - t) / (0.25 * salida), 0.0, 1.0);
    if (a.queda == Permanencia::Ninguna || a.queda > Permanencia::Espaciar)
        return r;

    // Arranca poco a poco cuando la pieza llega, y se calma al salir.
    const double llega = a.entra == MovimientoTexto::Ninguno ? 0 : (entrada - una(a.entra, entrada)) * p.turno + una(a.entra, entrada);
    const double calma = std::clamp((double(t) - llega) / (0.5 * baseTiempo), 0.0, 1.0) * (1 - yaSalio);
    const double s = aSegundos(t), fase = s * a.ritmo * 2 * pi, f = a.fuerza * calma;
    switch (a.queda) {
    case Permanencia::Ola: r.dy -= 0.5 * f * std::sin(fase - p.lugar.x() * 0.9); break;
    case Permanencia::Saltos: {
        const double u = std::fmod(s * a.ritmo + 1 - 0.7 * p.turno, 1.0);
        if (u < 0.28)
            r.dy -= 1.1 * f * std::sin(u / 0.28 * pi);
        break;
    }
    case Permanencia::Mecer: r.giro += 32 * f * std::sin(fase + p.indice * 0.9); break;
    case Permanencia::Temblor:
        r.dx += 0.14 * f * (std::sin(fase * 17.3 + p.indice * 2.1) + std::sin(fase * 25.9 + p.indice * 4.7)) / 2;
        r.dy += 0.14 * f * (std::sin(fase * 19.7 + p.indice * 3.3) + std::sin(fase * 28.1 + p.indice * 1.3)) / 2;
        r.giro += 7 * f * std::sin(fase * 21.7 + p.indice * 5.9);
        break;
    case Permanencia::Flotar:
        r.dx += 0.3 * f * std::sin(fase * (0.6 + 0.5 * azar(p.indice, 1)) + 6.3 * azar(p.indice, 2));
        r.dy += 0.4 * f * std::sin(fase * (0.6 + 0.5 * azar(p.indice, 3)) + 6.3 * azar(p.indice, 4));
        r.giro += 14 * f * std::sin(fase * 0.7 + 6.3 * azar(p.indice, 5));
        break;
    case Permanencia::Latido: r.escala *= 1 + 0.6 * f * std::pow(0.5 + 0.5 * std::sin(fase - 4 * p.turno), 4); break;
    case Permanencia::Vueltas: {
        const double u = std::fmod(s * a.ritmo * 0.6 + 1 - 0.55 * p.turno, 1.0) / 0.4;
        if (u < 1 && calma >= 1 && a.fuerza > 0)
            r.giroY += 360 * u * u * (3 - 2 * u);
        break;
    }
    case Permanencia::Neon:
        r.luz = std::max(r.luz, 0.5 * calma);
        if (azar(int(s * a.ritmo * 24), p.indice * 13 + 5) < 0.12 * f)
            r.opacidad *= 0.3;
        break;
    case Permanencia::Falla:
        if (azar(int(s * a.ritmo * 6), 77) < 0.35) {
            const int paso = int(s * 18);
            r.dx += 0.9 * f * (azar(paso, p.indice + 3) - 0.5);
            r.dy += 0.25 * f * (azar(paso, p.indice + 9) - 0.5);
            r.separacion = std::max(r.separacion, 0.8 * f);
        }
        break;
    case Permanencia::Espaciar: r.dx += 0.3 * a.fuerza * p.lugar.x() * double(t) / double(std::max<qint64>(1, duracion)); break;
    default: break;
    }
    return r;
}

EstadoTitulo estadoDeTitulo(const AnimacionTexto &a, qint64 t, qint64 duracion)
{
    EstadoTitulo r;
    const double s = aSegundos(t), tope = double(std::max<qint64>(1, duracion / 2));
    if (a.entra != MovimientoTexto::Ninguno)
        r.entrada = std::clamp(double(t) / std::clamp(double(a.duraEntrada) * 0.3, 1.0, tope), 0.0, 1.0);
    if (a.sale != MovimientoTexto::Ninguno)
        r.entrada = std::min(r.entrada, std::clamp(double(duracion - t) / std::clamp(double(a.duraSalida) * 0.4, 1.0, tope), 0.0, 1.0));
    r.entrada = 1 - (1 - r.entrada) * (1 - r.entrada);
    switch (a.queda) {
    case Permanencia::Acercar: r.escala = 1 + 0.4 * a.fuerza * double(t) / double(std::max<qint64>(1, duracion)); break;
    case Permanencia::Brillo:
        r.luz = 1;
        r.lugar = -0.3 + 1.6 * std::min(1.0, std::fmod(s * a.ritmo, 1.0) * 1.5);
        r.ancho = 0.09;
        r.fuerza = 0.35 + 0.65 * a.fuerza;
        break;
    case Permanencia::Reflector:
        r.luz = 2;
        r.lugar = 0.5 - 0.55 * std::cos(s * a.ritmo * pi);
        r.ancho = 0.22;
        r.fuerza = 0.3 + 0.7 * a.fuerza;
        break;
    case Permanencia::Arcoiris:
        r.luz = 3;
        r.lugar = s * a.ritmo * 0.6;
        r.fuerza = 0.3 + 0.7 * a.fuerza;
        break;
    case Permanencia::Fuego:
        r.luz = 4;
        r.lugar = s * a.ritmo * 5;
        r.fuerza = 0.3 + 0.7 * a.fuerza;
        break;
    default: break;
    }
    if (a.recorrido == Recorrido::Infinito)
        r.luz = 5;
    return r;
}

QTransform enPerspectiva(double x, double y, double lejos)
{
    const double a = qDegreesToRadians(y), b = qDegreesToRadians(x);
    return QTransform(std::cos(a), std::sin(a) * std::sin(b), std::sin(a) * std::cos(b) / lejos,
                      0, std::cos(b), -std::sin(b) / lejos,
                      0, 0, 1);
}

QTransform recorridoDeTitulo(Recorrido r, double avance, QSizeF medida, QSizeF lienzo)
{
    const double alto = (lienzo.height() + medida.height()) / 2, ancho = (lienzo.width() + medida.width()) / 2, k = 2 * avance - 1;
    switch (r) {
    case Recorrido::Ninguno: break;
    case Recorrido::Sube: return QTransform::fromTranslate(0, -alto * k);
    case Recorrido::Baja: return QTransform::fromTranslate(0, alto * k);
    case Recorrido::Izquierda: return QTransform::fromTranslate(-ancho * k, 0);
    case Recorrido::Derecha: return QTransform::fromTranslate(ancho * k, 0);
    case Recorrido::Infinito: {
        // El texto va acostado sobre un piso que se aleja; empieza bajo la orilla de abajo.
        const double lejos = 1.5 * lienzo.height(), fondo = 2.1 * lienzo.height();
        const double y = medida.height() / 2 + 0.05 * lienzo.height() - (medida.height() + fondo) * avance;
        return QTransform::fromTranslate(0, y) * enPerspectiva(54, 0, lejos) * QTransform::fromTranslate(0, 0.5 * lienzo.height());
    }
    }
    return {};
}

} // namespace mf
