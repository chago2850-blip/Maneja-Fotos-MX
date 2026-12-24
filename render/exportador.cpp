// SPDX-License-Identifier: GPL-3.0-or-later
#include "exportador.h"
#include "compositor.h"
#include "medios/ff.h"
#include "medios/mezclador.h"
#include "nucleo/archivo.h"

#include <QBuffer>
#include <QColorSpace>
#include <QCoreApplication>
#include <QFile>
#include <QImageWriter>
#include <QSaveFile>
#include <QStandardPaths>

#include <rhi/qrhi_platform.h>

#include <array>
#include <cmath>
#include <optional>
#include <utility>

namespace mf {

std::unique_ptr<QOffscreenSurface> superficieOculta()
{
#if QT_CONFIG(opengl) && !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
    return std::unique_ptr<QOffscreenSurface>(QRhiGles2InitParams::newFallbackSurface());
#else
    return nullptr;
#endif
}

std::unique_ptr<QRhi> crearRhi([[maybe_unused]] QOffscreenSurface *superficie)
{
    QRhi *r = nullptr;
#if defined(Q_OS_WIN)
    QRhiD3D11InitParams p;
    r = QRhi::create(QRhi::D3D11, &p);
    if (!r) // sin tarjeta gráfica utilizable: WARP, el dibujo por procesador de Windows
        r = QRhi::create(QRhi::D3D11, &p, QRhi::PreferSoftwareRenderer);
#elif defined(Q_OS_MACOS)
    QRhiMetalInitParams p;
    r = QRhi::create(QRhi::Metal, &p);
#else
    QRhiGles2InitParams p;
    p.fallbackSurface = superficie;
    r = QRhi::create(QRhi::OpenGLES2, &p);
#endif
    return std::unique_ptr<QRhi>(r);
}

struct Dibujante::Interno {
    // El orden importa: al destruir, QRhi debe ser el último.
    std::unique_ptr<QRhi> rhi;
    std::unique_ptr<QRhiTexture> textura;
    std::unique_ptr<QRhiRenderPassDescriptor> pase;
    std::unique_ptr<QRhiTextureRenderTarget> destino;
    std::unique_ptr<Compositor> compositor;
    QRhiReadbackResult lectura;
    QSize tamano;
};

Dibujante::Dibujante(QOffscreenSurface *superficie, Almacen *almacen, QSize tamano) : d(std::make_unique<Interno>())
{
    d->tamano = tamano;
    d->rhi = crearRhi(superficie);
    if (!d->rhi)
        throw ff::Error("No se pudo iniciar el motor gráfico");
    const int tope = d->rhi->resourceLimit(QRhi::TextureSizeMax);
    if (tamano.width() > tope || tamano.height() > tope)
        throw ff::Error("La tarjeta gráfica de este equipo no admite un video tan grande");
    d->textura.reset(d->rhi->newTexture(QRhiTexture::RGBA8, tamano, 1,
                                        QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource));
    if (!d->textura->create())
        throw ff::Error("No hay memoria de video suficiente");
    d->destino.reset(d->rhi->newTextureRenderTarget({QRhiColorAttachment(d->textura.get())}));
    d->pase.reset(d->destino->newCompatibleRenderPassDescriptor());
    d->destino->setRenderPassDescriptor(d->pase.get());
    d->destino->create();
    d->compositor = std::make_unique<Compositor>(d->rhi.get(), almacen, true);
}

Dibujante::~Dibujante() = default;

void Dibujante::mostrarEn(const QColorSpace &perfil) { d->compositor->mostrarEn(perfil); }

QString Dibujante::motor() const
{
    return QStringLiteral("%1 (%2)").arg(QLatin1String(d->rhi->backendName()),
                                         QString::fromUtf8(d->rhi->driverInfo().deviceName));
}

const QByteArray &Dibujante::cuadro(const Proyecto &p, qint64 t, bool *invertido)
{
    QRhiCommandBuffer *cb = nullptr;
    if (d->rhi->beginOffscreenFrame(&cb) != QRhi::FrameOpSuccess)
        throw ff::Error("El motor gráfico dejó de responder");
    d->compositor->componer(cb, p, t, d->destino.get());
    QRhiResourceUpdateBatch *u = d->rhi->nextResourceUpdateBatch();
    u->readBackTexture(QRhiReadbackDescription(d->textura.get()), &d->lectura);
    cb->resourceUpdate(u);
    d->rhi->endOffscreenFrame();
    if (d->compositor->falla())
        throw ff::Error("La tarjeta gráfica de este equipo no pudo preparar el dibujo");
    if (d->lectura.data.size() < qsizetype(d->tamano.width()) * d->tamano.height() * 4)
        throw ff::Error("El motor gráfico no entregó el cuadro");
    *invertido = d->rhi->isYUpInFramebuffer();
    return d->lectura.data;
}

QImage Dibujante::imagen(const Proyecto &p, qint64 t)
{
    bool invertido = false;
    const QByteArray &b = cuadro(p, t, &invertido);
    const QImage im(reinterpret_cast<const uchar *>(b.constData()), d->tamano.width(), d->tamano.height(),
                    d->tamano.width() * 4, QImage::Format_RGBX8888);
    QImage r = invertido ? im.flipped(Qt::Vertical) : im.copy();
    r.setColorSpace(espacioDeTrabajo(p.gamaAmplia));
    return r;
}

// Junta varios instantes en un cuadro. Suma en luz lineal: así un punto brillante deja una estela brillante.
class Exposicion {
public:
    explicit Exposicion(QSize tamano) : m_suma(size_t(tamano.width()) * tamano.height() * 4), m_salida(qsizetype(m_suma.size()), '\0')
    {
        for (int i = 0; i < 256; ++i) {
            const double c = i / 255.0;
            m_lineal[size_t(i)] = quint32(std::lround((c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4)) * 65535));
        }
        for (size_t i = 0; i < m_srgb.size(); ++i) {
            const double c = double(i) / 65535;
            m_srgb[i] = uchar(std::lround((c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1 / 2.4) - 0.055) * 255));
        }
    }
    void sumar(const QByteArray &b)
    {
        const auto *p = reinterpret_cast<const uchar *>(b.constData());
        for (size_t i = 0; i < m_suma.size(); ++i)
            m_suma[i] += m_lineal[p[i]];
        ++m_veces;
    }
    const QByteArray &terminar()
    {
        auto *s = reinterpret_cast<uchar *>(m_salida.data());
        for (size_t i = 0; i < m_suma.size(); ++i)
            s[i] = m_srgb[std::exchange(m_suma[i], 0) / m_veces];
        m_veces = 0;
        return m_salida;
    }

private:
    std::vector<quint32> m_suma;
    QByteArray m_salida;
    std::array<quint32, 256> m_lineal;
    std::array<uchar, 65536> m_srgb;
    quint32 m_veces = 0;
};

static ResultadoExportacion intentar(const Proyecto &p, const QString &ruta, AjustesVideo ajustes,
                                     QOffscreenSurface *superficie, const std::function<bool(double)> &avance)
{
    ResultadoExportacion r;
    // En Android el destino elegido es un content://, donde FFmpeg no puede escribir directamente.
    const bool uri = ruta.startsWith(u"content:");
    const QString local = uri ? QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/exportacion.mp4")
                              : ruta;
    try {
        if (p.diapositivas.isEmpty())
            throw ff::Error("El pase no tiene diapositivas");
        ajustes.cuadrosNum = p.cuadrosNum;
        ajustes.cuadrosDen = p.cuadrosDen;
        ajustes.gamaAmplia = p.gamaAmplia;
        Almacen almacen;
        Dibujante dibujante(superficie, &almacen, ajustes.tamano);
        r.motor = dibujante.motor();
        Codificador cod(local, ajustes);
        r.codificador = cod.nombreCodificador();
        Mezclador mezcla(p);
        std::vector<float> sonido;
        std::optional<Exposicion> exposicion;
        if (ajustes.desenfoqueMovimiento)
            exposicion.emplace(ajustes.tamano);
        const qint64 total = p.totalCuadros();
        qint64 muestras = 0;
        for (qint64 n = 0; n < total; ++n) {
            bool invertido = false;
            const qint64 t = p.tiempoDeCuadro(n);
            if (exposicion) {
                // El obturador queda abierto la mitad del cuadro. No pasa de un corte a otra diapositiva.
                constexpr int veces = 8;
                const qint64 abierto = (p.tiempoDeCuadro(n + 1) - t) / 2;
                const Instante aqui = p.en(t);
                for (int k = 0; k < veces; ++k) {
                    const qint64 tk = t + abierto * k / veces;
                    const Instante otro = p.en(tk);
                    if (k == 0 || (otro.a == aqui.a && otro.b == aqui.b))
                        exposicion->sumar(dibujante.cuadro(p, tk, &invertido));
                }
            }
            const QByteArray &b = exposicion ? exposicion->terminar() : dibujante.cuadro(p, t, &invertido);
            cod.video(reinterpret_cast<const uchar *>(b.constData()), ajustes.tamano.width() * 4, invertido);
            const qint64 hasta = std::min<qint64>(mezcla.total(), av_rescale(p.tiempoDeCuadro(n + 1), muestreo, baseTiempo));
            const int k = int(hasta - muestras);
            if (k > 0) {
                sonido.resize(size_t(k) * 2);
                mezcla.leer(muestras, k, sonido.data());
                cod.audio(sonido.data(), k);
                muestras = hasta;
            }
            ++r.cuadros;
            if (!avance(double(n + 1) / total)) {
                r.cancelada = true;
                return r;
            }
        }
        cod.terminar();
        if (uri) {
            QFile de(local), a(ruta);
            if (!de.open(QIODevice::ReadOnly) || !a.open(QIODevice::WriteOnly))
                throw ff::Error("No se pudo escribir en la carpeta elegida");
            while (!de.atEnd()) {
                const QByteArray trozo = de.read(1 << 20);
                if (trozo.isEmpty() || a.write(trozo) != trozo.size())
                    throw ff::Error("No se pudo escribir en la carpeta elegida");
            }
            a.close();
            de.remove();
        }
        r.bien = true;
    } catch (const std::exception &e) {
        r.error = QString::fromUtf8(e.what());
        if (uri)
            QFile::remove(local);
    }
    return r;
}

ResultadoExportacion exportar(const Proyecto &p, const QString &ruta, const AjustesVideo &ajustes,
                              QOffscreenSurface *superficie, const std::function<bool(double)> &avance)
{
    ResultadoExportacion r = intentar(p, ruta, ajustes, superficie, avance);
    if (r.bien || r.cancelada || r.codificador.isEmpty() || r.codificador == u"libx264")
        return r;
    // Cada fabricante trae su propio codificador; si falla a medio camino, x264 siempre está.
    const QString aviso = r.codificador + QStringLiteral(": ") + r.error;
    AjustesVideo seguro = ajustes;
    seguro.preferirEquipo = false;
    r = intentar(p, ruta, seguro, superficie, avance);
    r.aviso = aviso;
    return r;
}

void escribirArchivo(const QString &ruta, const std::function<void(QIODevice *)> &llenar)
{
    if (ruta.startsWith(u"content:")) {
        QFile f(ruta);
        if (!f.open(QIODevice::WriteOnly))
            throw ff::Error("No se pudo escribir en el lugar elegido");
        llenar(&f);
        if (!f.flush())
            throw ff::Error("No se pudo escribir en el lugar elegido");
        return;
    }
    QSaveFile f(ruta);
    if (!f.open(QIODevice::WriteOnly))
        throw ff::Error("No se pudo escribir en el lugar elegido");
    llenar(&f);
    if (!f.commit())
        throw ff::Error("No se pudo escribir en el lugar elegido");
}

ResultadoExportacion exportarImagenes(const Proyecto &p, const QString &ruta, const AjustesImagenes &ajustes,
                                      QOffscreenSurface *superficie, const std::function<bool(double)> &avance)
{
    ResultadoExportacion r;
    try {
        if (p.diapositivas.isEmpty())
            throw ff::Error("El pase no tiene diapositivas");
        Almacen almacen;
        Dibujante dibujante(superficie, &almacen, ajustes.tamano);
        r.motor = dibujante.motor();
        const int n = int(p.diapositivas.size());
        // Entrega cada imagen ya codificada. Devuelve falso si se canceló.
        auto todas = [&](const std::function<bool(const QString &, const QByteArray &)> &guardar) {
            for (int i = 0; i < n; ++i) {
                const QImage im = dibujante.imagen(p, p.momentoDe(i));
                QBuffer b;
                b.open(QIODevice::WriteOnly);
                QImageWriter w(&b, ajustes.formato.toLatin1());
                if (ajustes.formato == u"jpg")
                    w.setQuality(ajustes.calidad);
                const QString nombre = QStringLiteral("%1.%2").arg(i + 1, 3, 10, QLatin1Char('0')).arg(ajustes.formato);
                if (!w.write(im) || !guardar(nombre, b.data()))
                    throw ff::Error("No se pudo escribir en el lugar elegido");
                ++r.cuadros;
                if (!avance(double(i + 1) / n))
                    return false;
            }
            return true;
        };
        if (ruta.startsWith(u"content:") || ruta.endsWith(u".zip", Qt::CaseInsensitive)) {
            escribirArchivo(ruta, [&](QIODevice *f) {
                EscritorZip zip(f);
                r.cancelada = !todas([&](const QString &nombre, const QByteArray &b) { return zip.agregar(nombre, b); });
                if (r.cancelada || !zip.cerrar())
                    throw ff::Error("No se pudo escribir en el lugar elegido");
            });
        } else {
            r.cancelada = !todas([&](const QString &nombre, const QByteArray &b) {
                QFile f(ruta + u'/' + nombre);
                return f.open(QIODevice::WriteOnly) && f.write(b) == b.size() && f.flush();
            });
        }
        r.bien = !r.cancelada;
    } catch (const std::exception &e) {
        r.error = QString::fromUtf8(e.what());
    }
    return r;
}

ResultadoExportacion exportarRespaldo(const Proyecto &p, const QString &ruta, const std::function<bool(double)> &avance)
{
    ResultadoExportacion r;
    try {
        escribirArchivo(ruta, [&](QIODevice *f) {
            QString error;
            const bool bien = guardarRespaldo(p, f, [&](double v) { return !(r.cancelada = !avance(v)); }, &error);
            if (!bien)
                throw ff::Error(error.toStdString());
        });
        r.bien = true;
    } catch (const std::exception &e) {
        r.error = QString::fromUtf8(e.what());
    }
    return r;
}

HiloExportacion::HiloExportacion(Trabajo t, QObject *padre)
    : QThread(padre), m_trabajo(std::move(t)), m_superficie(superficieOculta())
{
}

void HiloExportacion::cancelar()
{
    QMutexLocker l(&m_mutex);
    m_cancelar = true;
    m_seguir.wakeAll();
}

void HiloExportacion::pausar(bool si)
{
    QMutexLocker l(&m_mutex);
    m_pausa = si;
    m_seguir.wakeAll();
}

HiloExportacion::~HiloExportacion()
{
    cancelar();
    wait();
}

void HiloExportacion::run()
{
    double previo = -1;
    resultado = m_trabajo(m_superficie.get(), [&](double f) {
        if (f - previo >= 0.002 || f >= 1) {
            previo = f;
            emit avance(f);
        }
        QMutexLocker l(&m_mutex);
        while (m_pausa && !m_cancelar)
            m_seguir.wait(&m_mutex);
        return !m_cancelar;
    });
}

} // namespace mf
