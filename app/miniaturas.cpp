// SPDX-License-Identifier: GPL-3.0-or-later
#include "miniaturas.h"
#include "medios/ff.h"
#include "medios/lectores.h"
#include "render/almacen.h"

#include <QPainter>

namespace mf {

namespace {
constexpr int ladoMedio = 480;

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

Miniaturas::Miniaturas() { m_hilos.setMaxThreadCount(2); }

Miniaturas::~Miniaturas()
{
    m_hilos.clear();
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

QImage Miniaturas::medio(const Medio &m, qint64 t)
{
    const QString clave = m.ruta + u'@' + QString::number(t);
    {
        QMutexLocker l(&m_mutex);
        if (const QImage *im = m_medios.object(clave))
            return *im;
    }
    QImage im;
    if (m.tipo == TipoMedio::Imagen) {
        im = leerImagen(m.ruta, ladoMedio, false);
    } else {
        try {
            bool cambio;
            im = LectorVideo(m.ruta).en(t, {ladoMedio, ladoMedio}, &cambio);
        } catch (const ff::Error &) {
            return {};
        }
    }
    QMutexLocker l(&m_mutex);
    m_medios.insert(clave, new QImage(im), std::max<qsizetype>(1, im.sizeInBytes() / 1024));
    return im;
}

QImage Miniaturas::pintar(const QString &id, int alto)
{
    m_mutex.lock();
    const Proyecto p = m_proyecto;
    m_mutex.unlock();
    const QSizeF lienzo(double(p.lienzo.width()) * alto / p.lienzo.height(), alto);
    QImage r(lienzo.toSize().expandedTo({1, 1}), QImage::Format_ARGB32_Premultiplied);
    r.fill(Qt::black);
    for (const Diapositiva &d : p.diapositivas) {
        if (d.id != id)
            continue;
        r.fill(d.fondo);
        QPainter q(&r);
        q.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
        const qint64 t = d.duracion / 2;
        for (const Capa &c : d.capas) {
            if (!c.visible)
                continue;
            QImage im;
            QSizeF natural;
            if (c.tipo == TipoCapa::Texto) {
                if (c.texto.contenido.isEmpty())
                    continue;
                im = pintarTexto(c.texto, lienzo, alto / 1080.0);
                natural = Almacen::medirTexto(c.texto, lienzo);
            } else if (const Medio *m = p.medio(c.medio)) {
                im = medio(*m, c.tipo == TipoCapa::Video ? c.entrada + std::min(t, m->duracion / 2) : 0);
                natural = m->tamano;
            }
            if (im.isNull())
                continue;
            const QRectF z = c.tipo == TipoCapa::Texto ? QRectF(0, 0, 1, 1) : c.recorte;
            q.setOpacity(std::clamp(c.opacidad.en(t), 0.0, 1.0));
            q.setTransform(transformar(c, t, natural, lienzo));
            q.drawImage(QRectF(0, 0, 1, 1), im,
                        QRectF(z.x() * im.width(), z.y() * im.height(), z.width() * im.width(), z.height() * im.height()));
        }
        break;
    }
    return r;
}

} // namespace mf
