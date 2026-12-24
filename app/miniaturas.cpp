// SPDX-License-Identifier: GPL-3.0-or-later
#include "miniaturas.h"
#include "nucleo/plantillas.h"
#include "nucleo/titulos.h"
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

void Miniaturas::fijarTexto(const Capa &capa, const QString &linea1, const QString &linea2)
{
    QMutexLocker l(&m_mutex);
    m_capa = capa;
    m_linea1 = linea1;
    m_linea2 = linea2;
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

namespace {
// La capa elegida, sola y centrada, con una de las animaciones de la galería.
Diapositiva muestraDeTexto(Capa c, const QString &clase, int cual, QList<qint64> &momentos)
{
    const double alCuadro = 0.09; // la galería avanza a este paso, así que se ve a su velocidad real
    Diapositiva d;
    d.id = nuevoId();
    d.duracion = desdeSegundos(alCuadro * Muestra::texto);
    if (c.tipo != TipoCapa::Texto)
        c = {};
    c.tipo = TipoCapa::Texto;
    QString t = c.texto.contenido.simplified();
    if (t.isEmpty() && c.texto.icono.isEmpty())
        t = QCoreApplication::translate("Titulos", "Tu título");
    if (t.size() > 14) {
        const qsizetype corte = t.lastIndexOf(u' ', 14);
        t = t.left(corte > 3 ? corte : 14);
    }
    Capa k;
    k.id = nuevoId();
    k.tipo = TipoCapa::Texto;
    k.texto = c.texto;
    k.texto.contenido = t;
    k.texto.anclado = false;
    k.texto.tamano = c.texto.icono.isEmpty() ? std::min(0.34, 2.9 / double(t.size())) : 0.6;
    AnimacionTexto &a = k.animaTexto;
    a = c.animaTexto;
    a.recorrido = Recorrido::Ninguno;
    a.entra = a.sale = MovimientoTexto::Ninguno;
    a.queda = Permanencia::Ninguna;
    a.duraEntrada = a.duraSalida = desdeSegundos(1.35);
    if (clase == u"texto-entra")
        a.entra = MovimientoTexto(std::clamp(cual, 0, cuantosMovimientosTexto - 1));
    else if (clase == u"texto-sale")
        a.sale = MovimientoTexto(std::clamp(cual, 0, cuantosMovimientosTexto - 1));
    else
        a.queda = Permanencia(std::clamp(cual, 0, cuantasPermanencias - 1));
    d.fondo = c.texto.color.lightnessF() < 0.35 && c.texto.caja.alpha() == 0 ? QColor("#E9DFD2") : QColor("#241420");
    d.capas = {k};
    for (int i = 0; i < Muestra::texto; ++i)
        momentos.append(d.duracion * i / Muestra::texto);
    return d;
}
} // namespace

QImage Miniaturas::muestra(const QString &clase, const QString &id, int alto, const std::function<bool()> &seguir)
{
    m_mutex.lock();
    Proyecto p = m_proyecto;
    const QString actual = m_actual, linea1 = m_linea1, linea2 = m_linea2;
    const Capa elegida = m_capa;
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
    } else if (clase.startsWith(u"texto-")) {
        p.lienzo = QSize(1920, 960);
        p.diapositivas = {muestraDeTexto(elegida, clase, id.toInt(), momentos)};
    } else if (clase == u"titulo" || clase == u"titulo-foto") {
        const auto &todos = titulos();
        const auto k = std::find_if(todos.begin(), todos.end(), [&](const TipoTitulo &x) { return id == QLatin1String(x.id); });
        if (k == todos.end())
            return {};
        const auto ejemplo = [](const char *x) { return *x ? QCoreApplication::translate("Titulos", x) : QString(); };
        const bool propio = !linea1.trimmed().isEmpty();
        const QString uno = propio ? linea1 : ejemplo(k->linea1), dos = propio || !linea2.trimmed().isEmpty() ? linea2 : ejemplo(k->linea2);
        Titulo r = armarTitulo(id, uno, dos, p.lienzo, 0, 6 * baseTiempo);
        const bool pasa = r.capas[r.principal].animaTexto.recorrido != Recorrido::Ninguno;
        const qint64 dura = pasa ? desdeSegundos(r.segundos) : 6 * baseTiempo;
        if (pasa)
            r = armarTitulo(id, uno, dos, p.lienzo, 0, dura);
        Diapositiva d;
        if (clase == u"titulo-foto" && !con.isEmpty()) {
            const auto esta = std::find_if(con.cbegin(), con.cend(), [&](const Diapositiva &x) { return x.id == actual; });
            const Diapositiva &foto = esta == con.cend() ? con.first() : *esta;
            d.fondo = foto.fondo;
            d.capas = {*principalDe(foto)};
            d.duracion = foto.duracion;
            d.cambiarDuracion(dura);
            d.capas += r.velo;
        } else {
            d.capas = r.fondo;
        }
        d.id = nuevoId();
        d.duracion = dura;
        d.capas += r.capas;
        p.diapositivas = {d};
        // Los que cruzan la pantalla se ven completos; de los demás, cómo entran y cómo salen.
        const int entran = 31;
        for (int i = 0; i < Muestra::titulo; ++i)
            momentos.append(pasa ? dura * i / Muestra::titulo
                                 : i < entran ? desdeSegundos(3.1 * i / entran) : dura - desdeSegundos(1.5 * (Muestra::titulo - i) / (Muestra::titulo - entran)));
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
