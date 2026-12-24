// SPDX-License-Identifier: GPL-3.0-or-later
#include "miniaturas.h"
#include "render/exportador.h"

#include <cmath>

namespace mf {

namespace {
class Respuesta : public QQuickImageResponse {
public:
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_imagen); }
    void terminar(const QImage &im)
    {
        m_imagen = im;
        emit finished();
    }

private:
    QImage m_imagen;
};
} // namespace

// Las miniaturas salen del mismo motor que el video, así que muestran todos los efectos.
struct Miniaturas::Pintor {
    Almacen almacen;
    std::unique_ptr<Dibujante> dibujante;
    QSize tamano;
};

Miniaturas::Miniaturas() : m_superficie(superficieOculta())
{
    // El motor gráfico pertenece al hilo que lo creó: uno solo, que no caduca.
    m_hilos.setMaxThreadCount(1);
    m_hilos.setExpiryTimeout(-1);
}

Miniaturas::~Miniaturas()
{
    m_hilos.clear();
    m_hilos.start([this] { m_pintor.reset(); });
    m_hilos.waitForDone();
}

void Miniaturas::fijar(const Proyecto &p)
{
    QMutexLocker l(&m_mutex);
    m_proyecto = p;
}

QQuickImageResponse *Miniaturas::requestImageResponse(const QString &id, const QSize &tamano)
{
    auto *r = new Respuesta;
    m_hilos.start([this, r, id = id.section(u'/', 0, 0), alto = tamano.height() > 0 ? tamano.height() : 180] {
        r->terminar(pintar(id, alto));
    });
    return r;
}

QImage Miniaturas::pintar(const QString &id, int alto)
{
    m_mutex.lock();
    Proyecto p = m_proyecto;
    m_mutex.unlock();
    const QSize tamano(std::max(1, int(std::lround(double(p.lienzo.width()) * alto / p.lienzo.height()))), alto);
    QImage vacia(tamano, QImage::Format_RGB32);
    vacia.fill(Qt::black);
    const auto d = std::find_if(p.diapositivas.cbegin(), p.diapositivas.cend(), [&](auto &x) { return x.id == id; });
    if (d == p.diapositivas.cend())
        return vacia;
    vacia.fill(d->fondo);
    Diapositiva sola = *d;
    // Los datos automáticos se llenan antes de quedarse sin las demás: así cuentan bien.
    for (Capa &c : sola.capas)
        c.texto.contenido = textoResuelto(p, sola, c.texto.contenido);
    p.diapositivas = {sola};
    try {
        if (!m_pintor || m_pintor->tamano != tamano) {
            m_pintor.reset();
            auto nuevo = std::make_unique<Pintor>();
            nuevo->tamano = tamano;
            nuevo->dibujante = std::make_unique<Dibujante>(m_superficie.get(), &nuevo->almacen, tamano);
            m_pintor = std::move(nuevo);
        }
        QImage r = m_pintor->dibujante->imagen(p, p.duracion() / 2);
        if (p.gamaAmplia)
            r.convertToColorSpace(QColorSpace(QColorSpace::SRgb));
        return r;
    } catch (const std::exception &e) {
        qWarning("Miniatura: %s", e.what());
        m_pintor.reset();
        return vacia;
    }
}

} // namespace mf
