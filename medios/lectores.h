// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "nucleo/proyecto.h"

#include <QImage>

#include <climits>
#include <memory>

namespace mf {

constexpr int muestreo = 48000; // estéreo, flotante, en toda la app

// Averigua tipo, tamaño y duración de un archivo. Devuelve vacío si no se puede usar.
std::optional<Medio> analizarMedio(const QString &ruta, QString *error);

// Cuándo se tomó: lo que anotó la cámara o, si no hay nada, la fecha del archivo.
QDateTime fechaDe(const QString &ruta);

// Fotos HEIC de los teléfonos, que Qt no abre en todos los sistemas. Vacía si no se puede leer.
bool esHeif(const QString &ruta);
QImage leerHeif(const QString &ruta, QString *error = nullptr);

// Fotos sin revelar de las cámaras (CR3, NEF, ARW, DNG y más). Se revelan con el balance de blancos de la cámara.
bool esRaw(const QString &ruta);
QSize medirRaw(const QString &ruta); // rápido: no revela
QImage leerRaw(const QString &ruta, int lado = INT_MAX, bool gamaAmplia = false); // a mitad de tamaño si con eso alcanza para `lado`

// Entrega el cuadro visible en un instante. Leer hacia adelante es rápido; retroceder busca.
class LectorVideo {
public:
    explicit LectorVideo(const QString &ruta); // lanza ff::Error
    ~LectorVideo();
    // Entrega los videos HDR o de gama amplia en Display P3 (y la imagen lo dice) en lugar de sRGB.
    void usarGamaAmplia(bool si);
    // Imagen RGBA que cabe en `maximo`. `cambio` indica si difiere de la entrega anterior.
    const QImage &en(qint64 t, QSize maximo, bool *cambio);
    // Igual, pero funde el cuadro con el siguiente según lo que falte para llegar a él.
    const QImage &entre(qint64 t, QSize maximo, bool *cambio);

private:
    struct Interno;
    std::unique_ptr<Interno> d;
};

// Audio de cualquier archivo convertido a 48 kHz estéreo, con acceso por número de muestra.
class LectorAudio {
public:
    explicit LectorAudio(const QString &ruta); // lanza ff::Error
    ~LectorAudio();
    // Escribe `n` muestras estéreo; rellena con silencio fuera del archivo.
    void leer(qint64 desde, int n, float *salida);

private:
    struct Interno;
    std::unique_ptr<Interno> d;
};

} // namespace mf
