// SPDX-License-Identifier: GPL-3.0-or-later
#include "grabador.h"
#include "medios/lectores.h"
#include "medios/sonidos.h"
#include "miniaudio_config.h"

#include <QFile>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>

namespace mf {

struct Grabador::Interno {
    ma_device entrada{};
    ma_pcm_rb cola{};
    QFile archivo;
    std::thread hilo;
    std::atomic_bool parar = false, falla = false;
    std::atomic<float> pico = 0;
    quint32 bytes = 0;
    bool activo = false;

    static void recibir(ma_device *dispositivo, void *, const void *origen, ma_uint32 cuadros)
    {
        auto *d = static_cast<Interno *>(dispositivo->pUserData);
        auto *s = static_cast<const qint16 *>(origen);
        int mayor = 0;
        for (ma_uint32 i = 0; i < cuadros; ++i)
            mayor = std::max(mayor, std::abs(int(s[i])));
        d->pico = std::max(d->pico * 0.85f, float(mayor) / 32768.f);
        while (cuadros > 0) {
            ma_uint32 n = cuadros;
            void *p = nullptr;
            if (ma_pcm_rb_acquire_write(&d->cola, &n, &p) != MA_SUCCESS || n == 0)
                break;
            std::copy_n(s, n, static_cast<qint16 *>(p));
            ma_pcm_rb_commit_write(&d->cola, n);
            s += n;
            cuadros -= n;
        }
    }

    void vaciar()
    {
        while (true) {
            ma_uint32 n = 4096;
            void *p = nullptr;
            if (ma_pcm_rb_acquire_read(&cola, &n, &p) != MA_SUCCESS || n == 0)
                return;
            const qint64 b = qint64(n) * 2;
            if (!falla && archivo.write(static_cast<const char *>(p), b) == b)
                bytes += quint32(b);
            else
                falla = true;
            ma_pcm_rb_commit_read(&cola, n);
        }
    }
};

Grabador::Grabador() : d(std::make_unique<Interno>()) {}
Grabador::~Grabador() { detener(); }

bool Grabador::iniciar(const QString &ruta)
{
    detener();
    d->archivo.setFileName(ruta);
    d->bytes = 0;
    d->pico = 0;
    d->parar = d->falla = false;
    if (!d->archivo.open(QIODevice::WriteOnly) || d->archivo.write(encabezadoWav(0, 1)) <= 0)
        return false;
    auto deshacer = [&] {
        d->archivo.close();
        d->archivo.remove();
        return false;
    };
    // Dos segundos de margen, por si el disco tarda.
    if (ma_pcm_rb_init(ma_format_s16, 1, muestreo * 2, nullptr, nullptr, &d->cola) != MA_SUCCESS)
        return deshacer();
    ma_device_config c = ma_device_config_init(ma_device_type_capture);
    c.capture.format = ma_format_s16;
    c.capture.channels = 1;
    c.sampleRate = muestreo;
    c.dataCallback = &Interno::recibir;
    c.pUserData = d.get();
    if (ma_device_init(nullptr, &c, &d->entrada) != MA_SUCCESS) {
        ma_pcm_rb_uninit(&d->cola);
        return deshacer();
    }
    // Sin micrófono, miniaudio ofrece uno simulado que solo da silencio.
    if (d->entrada.pContext->backend == ma_backend_null || ma_device_start(&d->entrada) != MA_SUCCESS) {
        ma_device_uninit(&d->entrada);
        ma_pcm_rb_uninit(&d->cola);
        return deshacer();
    }
    d->activo = true;
    d->hilo = std::thread([this] {
        while (!d->parar) {
            d->vaciar();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
    });
    return true;
}

double Grabador::detener()
{
    if (!d->activo)
        return 0;
    ma_device_uninit(&d->entrada); // espera a que termine la última entrega
    d->parar = true;
    d->hilo.join();
    d->vaciar();
    ma_pcm_rb_uninit(&d->cola);
    d->activo = false;
    d->archivo.seek(0);
    d->archivo.write(encabezadoWav(d->bytes, 1));
    d->archivo.close();
    return double(d->bytes) / 2 / muestreo;
}

bool Grabador::activo() const { return d->activo; }
double Grabador::nivel() const { return d->pico; }

} // namespace mf
