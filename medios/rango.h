// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>

extern "C" {
#include <libavutil/frame.h>
}

#include <vector>

namespace mf {

// Lleva los colores de un video HDR, o de gama más amplia que sRGB, a los de una imagen común.
// Las luces que no caben en una pantalla común se comprimen; lo demás conserva su claridad.
class Rango {
public:
    // Falso si el cuadro ya viene en sRGB o Rec. 709 y no hay nada que convertir.
    static bool hace(const AVFrame *c);
    // `im` trae RGBA de 16 bits con la curva y los primarios del cuadro.
    QImage convertir(const AVFrame *c, const QImage &im, bool gamaAmplia);

private:
    int m_curva = -1;
    std::vector<float> m_luz; // de los 16 bits, sin los 4 últimos, a luz: 1 es el blanco de una pantalla común
};

} // namespace mf
