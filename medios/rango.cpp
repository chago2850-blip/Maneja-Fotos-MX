// SPDX-License-Identifier: GPL-3.0-or-later
#include "rango.h"

extern "C" {
#include <libavutil/mastering_display_metadata.h>
}

#include <QColorSpace>

#include <algorithm>
#include <array>
#include <cmath>
#include <thread>

namespace mf {

namespace {

constexpr float blanco = 203; // cd/m² del blanco de un papel en HDR, según la recomendación UIT-R BT.2408
constexpr int pasos = 4096;

bool hdr(int curva) { return curva == AVCOL_TRC_SMPTE2084 || curva == AVCOL_TRC_ARIB_STD_B67; }

// PQ (SMPTE ST 2084): el valor dice cuántas cd/m² son.
double pq(double e)
{
    constexpr double m1 = 0.1593017578125, m2 = 78.84375, c1 = 0.8359375, c2 = 18.8515625, c3 = 18.6875;
    const double p = std::pow(e, 1 / m2);
    return 10000 * std::pow(std::max(p - c1, 0.0) / (c2 - c3 * p), 1 / m1);
}

// HLG (ARIB STD-B67): la luz de la escena, de 0 a 1.
double hlg(double e)
{
    constexpr double a = 0.17883277, b = 0.28466892, c = 0.55991073;
    return e <= 0.5 ? e * e / 3 : (std::exp((e - c) / a) + b) / 12;
}

// La luz más intensa del video, en veces el blanco de una pantalla común.
float maximo(const AVFrame *c)
{
    double n = 0;
    if (c->color_trc == AVCOL_TRC_SMPTE2084) {
        if (const AVFrameSideData *d = av_frame_get_side_data(c, AV_FRAME_DATA_CONTENT_LIGHT_LEVEL))
            n = reinterpret_cast<const AVContentLightMetadata *>(d->data)->MaxCLL;
        if (n <= 0)
            if (const AVFrameSideData *d = av_frame_get_side_data(c, AV_FRAME_DATA_MASTERING_DISPLAY_METADATA))
                if (const auto *m = reinterpret_cast<const AVMasteringDisplayMetadata *>(d->data); m->has_luminance)
                    n = av_q2d(m->max_luminance);
    }
    return float(std::clamp(n > 0 ? n : 1000.0, 300.0, 10000.0) / blanco);
}

using Matriz = std::array<float, 9>;
constexpr Matriz identidad{1, 0, 0, 0, 1, 0, 0, 0, 1};
constexpr Matriz de2020a709{1.6604910f, -0.5876411f, -0.0728499f, -0.1245505f, 1.1328999f, -0.0083494f, -0.0181508f, -0.1005789f, 1.1187297f};
constexpr Matriz de2020aP3{1.3435783f, -0.2821797f, -0.0613986f, -0.0652975f, 1.0757879f, -0.0104905f, 0.0028218f, -0.0195985f, 1.0167767f};
constexpr Matriz deP3a709{1.2249402f, -0.2249402f, 0, -0.0420569f, 1.0420569f, 0, -0.0196376f, -0.0786361f, 1.0982736f};
constexpr Matriz de709aP3{0.8224621f, 0.1775380f, 0, 0.0331941f, 0.9668058f, 0, 0.0170827f, 0.0723974f, 0.9105199f};

const Matriz &matriz(int primarios, bool gamaAmplia)
{
    if (primarios == AVCOL_PRI_BT2020)
        return gamaAmplia ? de2020aP3 : de2020a709;
    if (primarios == AVCOL_PRI_SMPTE432)
        return gamaAmplia ? identidad : deP3a709;
    return gamaAmplia ? de709aP3 : identidad;
}

} // namespace

bool Rango::hace(const AVFrame *c)
{
    return hdr(c->color_trc) || c->color_primaries == AVCOL_PRI_BT2020 || c->color_primaries == AVCOL_PRI_SMPTE432;
}

QImage Rango::convertir(const AVFrame *c, const QImage &im, bool gamaAmplia)
{
    const int curva = hdr(c->color_trc) ? int(c->color_trc) : 0;
    if (curva != m_curva) {
        m_curva = curva;
        m_luz.resize(pasos);
        for (int i = 0; i < pasos; ++i) {
            const double e = double(i) / (pasos - 1);
            m_luz[size_t(i)] = float(curva == AVCOL_TRC_SMPTE2084      ? pq(e) / blanco
                                     : curva == AVCOL_TRC_ARIB_STD_B67 ? hlg(e)
                                     : e <= 0.04045                    ? e / 12.92
                                                                       : std::pow((e + 0.055) / 1.055, 2.4));
        }
    }
    // De luz a sRGB, por raíz cuadrada: así los tonos oscuros conservan suficientes pasos.
    static const auto salida = [] {
        std::array<uchar, pasos> t;
        for (int i = 0; i < pasos; ++i) {
            const double v = std::pow(double(i) / (pasos - 1), 2);
            t[size_t(i)] = uchar(std::lround((v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow(v, 1 / 2.4) - 0.055) * 255));
        }
        return t;
    }();
    const Matriz &m = matriz(c->color_primaries, gamaAmplia);
    // Hasta `codo` no cambia nada; de ahí al máximo, la curva se acuesta poco a poco hasta llegar justo a 1.
    constexpr float codo = 0.6f;
    const float w = (maximo(c) - codo) / (1 - codo);
    QImage r(im.size(), QImage::Format_RGBA8888);
    r.setColorSpace(QColorSpace(gamaAmplia ? QColorSpace::DisplayP3 : QColorSpace::SRgb));
    r.detach();
    uchar *bits = r.bits();
    const qsizetype paso = r.bytesPerLine();
    auto franja = [&](int desde, int hasta) {
        for (int y = desde; y < hasta; ++y) {
            const auto *p = reinterpret_cast<const quint16 *>(im.constScanLine(y));
            uchar *q = bits + y * paso;
            for (int x = 0; x < im.width(); ++x, p += 4, q += 4) {
                float v[3] = {m_luz[p[0] >> 4], m_luz[p[1] >> 4], m_luz[p[2] >> 4]};
                if (curva) {
                    if (curva == AVCOL_TRC_ARIB_STD_B67) {
                        // El ajuste de una pantalla de 1000 cd/m² (UIT-R BT.2100).
                        const float k = 1000 / blanco * std::pow(std::max(0.2627f * v[0] + 0.678f * v[1] + 0.0593f * v[2], 1e-6f), 0.2f);
                        for (float &e : v)
                            e *= k;
                    }
                    if (const float mayor = std::max({v[0], v[1], v[2]}); mayor > codo) {
                        const float u = (mayor - codo) / (1 - codo);
                        const float k = std::min(1.f, codo + (1 - codo) * u * (1 + u / (w * w)) / (1 + u)) / mayor;
                        for (float &e : v)
                            e *= k;
                    }
                }
                for (int i = 0; i < 3; ++i) {
                    const float s = m[size_t(i * 3)] * v[0] + m[size_t(i * 3 + 1)] * v[1] + m[size_t(i * 3 + 2)] * v[2];
                    q[i] = salida[size_t(std::sqrt(std::clamp(s, 0.f, 1.f)) * (pasos - 1) + 0.5f)];
                }
                q[3] = 255;
            }
        }
    };
    const int hilos = int(std::clamp(std::thread::hardware_concurrency(), 1u, 8u)), alto = im.height();
    if (hilos == 1 || im.width() * alto < 1 << 17) {
        franja(0, alto);
        return r;
    }
    std::vector<std::thread> grupo;
    for (int i = 1; i < hilos; ++i)
        grupo.emplace_back(franja, alto * i / hilos, alto * (i + 1) / hilos);
    franja(0, alto / hilos);
    for (std::thread &h : grupo)
        h.join();
    return r;
}

} // namespace mf
