// SPDX-License-Identifier: GPL-3.0-or-later
#include "exportador.h"
#include "compositor.h"
#include "medios/ff.h"
#include "medios/mezclador.h"

#include <QCoreApplication>
#include <QFile>
#include <QStandardPaths>

#include <rhi/qrhi_platform.h>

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
    return invertido ? im.flipped(Qt::Vertical) : im.copy();
}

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
        Almacen almacen;
        Dibujante dibujante(superficie, &almacen, ajustes.tamano);
        r.motor = dibujante.motor();
        Codificador cod(local, ajustes);
        r.codificador = cod.nombreCodificador();
        Mezclador mezcla(p);
        std::vector<float> sonido;
        const qint64 total = p.totalCuadros();
        qint64 muestras = 0;
        for (qint64 n = 0; n < total; ++n) {
            bool invertido = false;
            const QByteArray &b = dibujante.cuadro(p, p.tiempoDeCuadro(n), &invertido);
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

HiloExportacion::HiloExportacion(const Proyecto &p, const QString &ruta, const AjustesVideo &a, QObject *padre)
    : QThread(padre), m_proyecto(p), m_ruta(ruta), m_ajustes(a), m_superficie(superficieOculta())
{
}

HiloExportacion::~HiloExportacion()
{
    m_cancelar = true;
    wait();
}

void HiloExportacion::run()
{
    double previo = -1;
    resultado = exportar(m_proyecto, m_ruta, m_ajustes, m_superficie.get(), [&](double f) {
        if (f - previo >= 0.002 || f >= 1) {
            previo = f;
            emit avance(f);
        }
        return !m_cancelar;
    });
}

} // namespace mf
