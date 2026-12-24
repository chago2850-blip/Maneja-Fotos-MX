// SPDX-License-Identifier: GPL-3.0-or-later
#include "miniaturas.h"
#include "nucleo/plantillas.h"
#include "render/exportador.h"

#include <QCoreApplication>
#include <QPainter>

#include <atomic>
#include <cmath>

namespace mf {

namespace {
class Respuesta : public QQuickImageResponse {
public:
    void cancel() override { *cancelada = true; }
    const std::shared_ptr<std::atomic_bool> cancelada = std::make_shared<std::atomic_bool>(false);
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
    m_hilos.start([this] { for (auto &p : m_pintores) p.reset(); });
    m_hilos.waitForDone();
}

void Miniaturas::fijar(const Proyecto &p, const QString &actual)
{
    QMutexLocker l(&m_mutex);
    m_proyecto = p;
    m_actual = actual;
}

QQuickImageResponse *Miniaturas::requestImageResponse(const QString &id, const QSize &tamano)
{
    auto *r = new Respuesta;
    const QStringList partes = id.split(u'/');
    const bool muestra_ = partes.size() == 3;
    // Las miniaturas del pase van antes que las muestras.
    m_hilos.start([this, r, partes, muestra_, cancelada = r->cancelada, alto = tamano.height() > 0 ? tamano.height() : 180] {
        if (*cancelada)
            r->terminar({});
        else
            r->terminar(muestra_ ? muestra(partes[0], partes[1], alto, [&] { return !*cancelada; }) : pintar(partes[0], alto));
    }, muestra_ ? 0 : 1);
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
    const QImage r = dibujar(0, p, p.duracion() / 2, tamano);
    return r.isNull() ? vacia : r;
}

QImage Miniaturas::dibujar(int cual, const Proyecto &p, qint64 t, QSize tamano)
{
    auto &pintor = m_pintores[cual];
    try {
        if (!pintor || pintor->tamano != tamano) {
            pintor.reset();
            auto nuevo = std::make_unique<Pintor>();
            nuevo->tamano = tamano;
            nuevo->dibujante = std::make_unique<Dibujante>(m_superficie.get(), &nuevo->almacen, tamano);
            pintor = std::move(nuevo);
        }
        QImage r = pintor->dibujante->imagen(p, t);
        if (p.gamaAmplia)
            r.convertToColorSpace(QColorSpace(QColorSpace::SRgb));
        return r;
    } catch (const std::exception &e) {
        qWarning("Miniatura: %s", e.what());
        pintor.reset();
        return {};
    }
}

QImage Miniaturas::muestra(const QString &clase, const QString &id, int alto, const std::function<bool()> &seguir)
{
    m_mutex.lock();
    Proyecto p = m_proyecto;
    const QString actual = m_actual;
    m_mutex.unlock();
    p.audio.clear();
    p.marca = {};
    QList<Diapositiva> con;
    qsizetype desde = 0;
    for (const Diapositiva &d : std::as_const(p.diapositivas)) {
        if (!principalDe(d))
            continue;
        if (d.id == actual)
            desde = std::max<qsizetype>(0, con.size() - 1);
        con.append(d);
    }
    QList<qint64> momentos;
    if (clase == u"plantilla") {
        p.diapositivas = con.mid(0, 3);
        // Un título corto enseña la portada aunque la persona no quiera llevarla.
        p = conPlantilla(p, id, QCoreApplication::translate("Plantillas", "Tu título"), {}, false);
        const qint64 fin = p.diapositivas.size() > 1 ? p.inicio(p.diapositivas.size() - 1) + p.diapositivas.last().duracion / 2 : p.duracion();
        for (int i = 0; i < Muestra::plantilla; ++i)
            momentos.append(baseTiempo + (fin - baseTiempo) * i / Muestra::plantilla);
    } else {
        desde = std::min(desde, std::max<qsizetype>(0, con.size() - 2));
        p.diapositivas = con.mid(desde, 2);
        const QColor colores[] = {QColor("#FFC93C"), QColor("#D81E72")};
        while (p.diapositivas.size() < 2) {
            Diapositiva d;
            d.id = nuevoId();
            Capa c;
            c.id = nuevoId();
            c.tipo = TipoCapa::Color;
            c.relleno = {1, colores[p.diapositivas.size()], QColor("#3A1029"), 60};
            d.capas = {c};
            p.diapositivas.append(d);
        }
        for (Diapositiva &d : p.diapositivas)
            d.cambiarDuracion(4 * baseTiempo);
        Transicion &t = p.diapositivas[1].transicion;
        t.tipo = id;
        t.duracion = 2 * baseTiempo;
        // Un respiro en cada foto, para que se note de dónde a dónde va.
        for (int i = 0; i < Muestra::transicion; ++i)
            momentos.append(p.inicio(1) + p.solape(1) * std::clamp(i - 3, 0, Muestra::transicion - 6) / (Muestra::transicion - 6));
    }
    const QSize uno(std::max(1, int(std::lround(double(p.lienzo.width()) * alto / p.lienzo.height()))), alto);
    const int renglones = (int(momentos.size()) + Muestra::columnas - 1) / Muestra::columnas;
    QImage hoja(uno.width() * Muestra::columnas, uno.height() * renglones, QImage::Format_RGB32);
    hoja.fill(Qt::black);
    QPainter g(&hoja);
    for (int i = 0; i < momentos.size() && seguir(); ++i)
        g.drawImage(i % Muestra::columnas * uno.width(), i / Muestra::columnas * uno.height(), dibujar(1, p, momentos[i], uno));
    return hoja;
}

} // namespace mf
