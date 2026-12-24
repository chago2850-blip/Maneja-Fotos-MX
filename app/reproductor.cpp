// SPDX-License-Identifier: GPL-3.0-or-later
#include "reproductor.h"
#include "medios/mezclador.h"
#include "miniaudio_config.h"

#include <QElapsedTimer>

#include <atomic>
#include <chrono>
#include <thread>

namespace mf {

struct Reproductor::Interno {
    ma_context contexto{};
    ma_device salida{};
    ma_pcm_rb cola{};
    bool hayContexto = false, haySalida = false, activo = false;

    std::unique_ptr<Mezclador> mezcla;
    std::thread hilo;
    std::atomic_bool parar = false;

    qint64 desde = 0;                      // muestra inicial
    std::atomic<qint64> sonadas = 0;       // muestras entregadas a la salida
    std::atomic<qint64> ultimaEntrega = 0; // ns del reloj en la última entrega
    QElapsedTimer reloj;
    mutable qint64 mayor = 0;

    static void entregar(ma_device *dispositivo, void *destino, const void *, ma_uint32 cuadros)
    {
        auto *d = static_cast<Interno *>(dispositivo->pUserData);
        auto *s = static_cast<float *>(destino);
        ma_uint32 faltan = cuadros;
        while (faltan > 0) {
            ma_uint32 n = faltan;
            void *p = nullptr;
            if (ma_pcm_rb_acquire_read(&d->cola, &n, &p) != MA_SUCCESS || n == 0)
                break; // la mezcla no llegó a tiempo: silencio, y el reloj no avanza
            std::copy_n(static_cast<const float *>(p), size_t(n) * 2, s);
            ma_pcm_rb_commit_read(&d->cola, n);
            s += size_t(n) * 2;
            faltan -= n;
        }
        std::fill_n(s, size_t(faltan) * 2, 0.f);
        d->sonadas += cuadros - faltan;
        d->ultimaEntrega = d->reloj.nsecsElapsed();
    }

    void mezclar()
    {
        qint64 pos = desde;
        while (!parar) {
            ma_uint32 n = 1024;
            void *p = nullptr;
            if (ma_pcm_rb_acquire_write(&cola, &n, &p) == MA_SUCCESS && n > 0) {
                mezcla->leer(pos, int(n), static_cast<float *>(p));
                ma_pcm_rb_commit_write(&cola, n);
                pos += n;
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        }
    }
};

Reproductor::Reproductor() : d(std::make_unique<Interno>()) {}

Reproductor::~Reproductor()
{
    detener();
    if (d->hayContexto)
        ma_context_uninit(&d->contexto);
}

void Reproductor::iniciar(const Proyecto &p, qint64 desde)
{
    detener();
    d->desde = desde * muestreo / baseTiempo;
    d->mayor = desde;
    d->sonadas = 0;
    d->ultimaEntrega = 0;
    d->parar = false;
    d->activo = true;
    d->mezcla = std::make_unique<Mezclador>(p);
    d->reloj.start();

    if (!d->hayContexto) {
        ma_context_config c = ma_context_config_init();
        c.pulse.pApplicationName = "Maneja-Fotos-MX";
        d->hayContexto = ma_context_init(nullptr, 0, &c, &d->contexto) == MA_SUCCESS;
    }
    if (!d->hayContexto || ma_pcm_rb_init(ma_format_f32, 2, muestreo / 4, nullptr, nullptr, &d->cola) != MA_SUCCESS)
        return;
    ma_device_config c = ma_device_config_init(ma_device_type_playback);
    c.playback.format = ma_format_f32;
    c.playback.channels = 2;
    c.sampleRate = muestreo;
    c.dataCallback = &Interno::entregar;
    c.pUserData = d.get();
    if (ma_device_init(&d->contexto, &c, &d->salida) != MA_SUCCESS) {
        ma_pcm_rb_uninit(&d->cola);
        return;
    }
    d->haySalida = true;
    d->hilo = std::thread([this] { d->mezclar(); });
    if (ma_device_start(&d->salida) != MA_SUCCESS) {
        const bool activo = d->activo;
        detener();
        d->activo = activo;
        d->reloj.restart();
    }
}

void Reproductor::detener()
{
    d->activo = false;
    d->parar = true;
    if (d->haySalida)
        ma_device_uninit(&d->salida); // espera a que termine la última entrega
    if (d->hilo.joinable())
        d->hilo.join();
    if (d->haySalida)
        ma_pcm_rb_uninit(&d->cola);
    d->haySalida = false;
    d->mezcla.reset();
}

bool Reproductor::activo() const { return d->activo; }

qint64 Reproductor::posicion() const
{
    qint64 ns = d->reloj.isValid() ? d->reloj.nsecsElapsed() : 0;
    qint64 muestras = d->desde;
    if (d->haySalida) {
        // Entre dos entregas se avanza con el reloj, para que el movimiento sea continuo.
        muestras += d->sonadas;
        const qint64 callada = ns - d->ultimaEntrega, espera = 2'000'000'000;
        ns = d->ultimaEntrega > 0 ? std::min<qint64>(callada, 100'000'000) : 0;
        // Una salida de sonido trabada ya no pide nada (unos audífonos que se fueron, por ejemplo): el pase sigue con el reloj.
        ns += std::max<qint64>(0, callada - espera);
    }
    const qint64 t = muestras * baseTiempo / muestreo + ns * (baseTiempo / 1000) / 1'000'000;
    return d->mayor = std::max(d->mayor, t);
}

} // namespace mf
