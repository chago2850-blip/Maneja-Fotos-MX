// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>
#include <QString>

#include <memory>
#include <vector>

namespace mf {

enum class Disco { Ninguno, Dvd, BluRay };

struct AjustesVideo {
    QSize tamano;
    int cuadrosNum = 30;
    int cuadrosDen = 1;
    int calidad = 20;           // CRF de x264: menor es mejor
    QString velocidad = QStringLiteral("medium");
    bool av1 = false;           // archivos más chicos con la misma calidad, y tarda más
    bool gamaAmplia = false;    // los cuadros vienen en Display P3
    bool desenfoqueMovimiento = false; // promedia varios instantes en cada cuadro, como una cámara
    // Para un disco: MPEG-2 o H.264 con sus límites, y AC-3. El video llena `cuadro`, que siempre se ve en 16:9,
    // y si su forma es otra lleva franjas negras.
    Disco disco = Disco::Ninguno;
    QSize cuadro;
    double segundos = 0;        // con lo que dura se calcula cuánto puede ocupar
    std::vector<qint64> cortes; // cuadros a los que se debe poder saltar
    bool preferirEquipo = false; // el del teléfono o la tarjeta gráfica, si lo hay
};

// Escribe un MP4 con H.264 o AV1, y AAC, o el video de un disco. Primero en un archivo temporal: el nombre final
// aparece solo cuando el video quedó completo.
class Codificador {
public:
    Codificador(const QString &ruta, const AjustesVideo &a); // lanza ff::Error
    ~Codificador();                                          // descarta el temporal si no se terminó
    void video(const uchar *rgba, int paso, bool invertido);
    void audio(const float *estereo, int n);
    void terminar();
    QString nombreCodificador() const;

private:
    struct Interno;
    std::unique_ptr<Interno> d;
};

} // namespace mf
