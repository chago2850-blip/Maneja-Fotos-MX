// SPDX-License-Identifier: GPL-3.0-or-later
#include "almacen.h"
#include "iconos.h"
#include "medios/ff.h"

#include <QColorSpace>
#include <QFloat16>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QTextBoundaryFinder>
#include <QTextLayout>
#include <QThread>

#include <array>
#include <bit>
#include <cmath>

namespace mf {

namespace {

double aLineal(double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }

// Lo que tiene transparencia se guarda en luz lineal, premultiplicado y en 16 bits flotantes:
// es la única forma de que las orillas de letras y recortes no se vean oscuras al suavizarse.
QImage premultiplicadaLineal(const QImage &im)
{
    static const auto lineal = [] {
        std::array<float, 256> t;
        for (int i = 0; i < 256; ++i)
            t[size_t(i)] = float(aLineal(i / 255.0));
        return t;
    }();
    QImage r(im.size(), QImage::Format_RGBA16FPx4_Premultiplied);
    r.setColorSpace(im.colorSpace()); // solo por sus primarios
    for (int y = 0; y < im.height(); ++y) {
        const uchar *p = im.constScanLine(y);
        auto *q = reinterpret_cast<qfloat16 *>(r.scanLine(y));
        for (int x = 0; x < im.width(); ++x, p += 4, q += 4) {
            const float a = p[3] / 255.f;
            for (int k = 0; k < 3; ++k)
                q[k] = qfloat16(lineal[p[k]] * a);
            q[3] = qfloat16(a);
        }
    }
    return r;
}

} // namespace

QColorSpace espacioDeTrabajo(bool gamaAmplia) { return gamaAmplia ? QColorSpace::DisplayP3 : QColorSpace::SRgb; }

QImage leerImagen(const QString &ruta, int lado, bool lineal, bool gamaAmplia)
{
    QImageReader r(ruta);
    r.setDecideFormatFromContent(true);
    r.setAutoTransform(true);
    const QSize t = r.size();
    if (t.isValid() && std::max(t.width(), t.height()) > lado)
        r.setScaledSize(t.scaled(lado, lado, Qt::KeepAspectRatio).expandedTo({1, 1}));
    QImage im = esRaw(ruta) ? leerRaw(ruta, lado, gamaAmplia) : r.read();
    if (im.isNull() && esHeif(ruta))
        im = leerHeif(ruta);
    if (im.isNull()) {
        qWarning("Imagen: %s: %s", qPrintable(ruta), qPrintable(r.errorString()));
        return {};
    }
    if (std::max(im.width(), im.height()) > lado)
        im = im.scaled(lado, lado, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    // Una foto sRGB se queda como está también en gama amplia: la tarjeta gráfica la convierte con más precisión.
    if (const QColorSpace destino = espacioDeTrabajo(gamaAmplia);
        im.colorSpace().isValid() && im.colorSpace() != QColorSpace(QColorSpace::SRgb) && im.colorSpace() != destino)
        im = im.convertedToColorSpace(destino, QImage::Format_RGBA8888);
    const bool alfa = im.hasAlphaChannel();
    im.convertTo(alfa ? QImage::Format_RGBA8888 : QImage::Format_RGBX8888);
    return alfa && lineal ? premultiplicadaLineal(im) : im;
}

// Lector de video de una capa. En la vista previa solo hay una lectura en curso;
// si la pantalla pide otra mientras tanto, se conserva la última petición.
struct Almacen::Lector {
    QMutex uso; // protege `video`
    std::unique_ptr<LectorVideo> video;
    // Protegido por m_mutex del almacén:
    Textura ultima;
    qint64 pedido = -1;
    QSize maximo;
    bool ocupado = false, falla = false;
};

Almacen::Almacen(QObject *padre) : QObject(padre)
{
#ifdef Q_OS_ANDROID
    m_limite = 256ll << 20;
#else
    m_limite = 1024ll << 20;
#endif
    // Sin tope artificial para fotos de muchos megapíxeles: se leen ya reducidas.
    QImageReader::setAllocationLimit(0);
    m_hilos.setMaxThreadCount(std::max(2, QThread::idealThreadCount() - 1));
}

Almacen::~Almacen() { m_hilos.waitForDone(); }

void Almacen::guardar(const QString &clave, const Textura &t)
{
    if (auto it = m_cache.find(clave); it != m_cache.end())
        m_bytes -= it->t.imagen.sizeInBytes();
    m_cache[clave] = {t, ++m_reloj};
    m_bytes += t.imagen.sizeInBytes();
    while (m_bytes > m_limite && m_cache.size() > 1) {
        auto viejo = m_cache.begin();
        for (auto it = m_cache.begin(); it != m_cache.end(); ++it)
            if (it->uso < viejo->uso)
                viejo = it;
        m_bytes -= viejo->t.imagen.sizeInBytes();
        m_cache.erase(viejo);
    }
}

Textura Almacen::imagen(const Medio &m, int lado, bool esperar, bool gamaAmplia)
{
    // Se agrupa en potencias de dos para no releer la foto en cada cambio de tamaño.
    lado = int(std::bit_ceil(unsigned(std::clamp(lado, 128, 16384))));
    auto claveDe = [&](int lado) { return m.ruta + u'@' + QString::number(lado) + (gamaAmplia ? u"p3" : u""); };
    const QString clave = claveDe(lado);
    QMutexLocker l(&m_mutex);
    if (auto it = m_cache.find(clave); it != m_cache.end()) {
        it->uso = ++m_reloj;
        return it->t;
    }
    auto cargar = [this, clave, ruta = m.ruta, lado, gamaAmplia] {
        Textura t{leerImagen(ruta, lado, true, gamaAmplia), 0};
        QMutexLocker l(&m_mutex);
        t.version = ++m_version;
        guardar(clave, t);
        m_pendientes.remove(clave);
        return t;
    };
    if (esperar) {
        l.unlock();
        return cargar();
    }
    if (!m_pendientes.contains(clave)) {
        m_pendientes.insert(clave);
        m_hilos.start([this, cargar] {
            cargar();
            emit listo();
        });
    }
    for (int menor = lado * 2; menor <= 16384; menor *= 2)
        if (auto it = m_cache.constFind(claveDe(menor)); it != m_cache.cend())
            return it->t;
    for (int menor = lado / 2; menor >= 128; menor /= 2)
        if (auto it = m_cache.constFind(claveDe(menor)); it != m_cache.cend())
            return it->t;
    return {};
}

void Almacen::decodificar(const std::shared_ptr<Lector> &lector, const Medio &m, qint64 t, QSize maximo, bool fundir, bool gamaAmplia)
{
    QMutexLocker uso(&lector->uso);
    try {
        if (!lector->video)
            lector->video = std::make_unique<LectorVideo>(m.ruta);
        lector->video->usarGamaAmplia(gamaAmplia);
        bool cambio = false;
        const QImage im = fundir ? lector->video->entre(t, maximo, &cambio) : lector->video->en(t, maximo, &cambio);
        QMutexLocker l(&m_mutex);
        if (cambio || lector->ultima.imagen.isNull())
            lector->ultima = {im, ++m_version};
    } catch (const ff::Error &e) {
        qWarning("Video: %s: %s", qPrintable(m.ruta), e.what());
        QMutexLocker l(&m_mutex);
        lector->falla = true;
    }
}

Textura Almacen::video(const QString &capa, const Medio &m, qint64 t, QSize maximo, bool esperar, bool fundir, bool gamaAmplia)
{
    const QString clave = capa + u'@' + m.ruta + (gamaAmplia ? u"p3" : u"");
    QMutexLocker l(&m_mutex);
    std::shared_ptr<Lector> &r = m_videos[clave];
    if (!r)
        r = std::make_shared<Lector>();
    const std::shared_ptr<Lector> lector = r;
    if (lector->falla)
        return lector->ultima;
    if (esperar) {
        l.unlock();
        decodificar(lector, m, t, maximo, fundir, gamaAmplia);
        l.relock();
        return lector->ultima;
    }
    if (lector->pedido != t || lector->maximo != maximo) {
        lector->pedido = t;
        lector->maximo = maximo;
        if (!lector->ocupado) {
            lector->ocupado = true;
            m_hilos.start([this, lector, m, fundir, gamaAmplia] {
                while (true) {
                    m_mutex.lock();
                    const qint64 t = lector->pedido;
                    const QSize maximo = lector->maximo;
                    m_mutex.unlock();
                    decodificar(lector, m, t, maximo, fundir, gamaAmplia);
                    QMutexLocker l(&m_mutex);
                    if (lector->falla || (lector->pedido == t && lector->maximo == maximo)) {
                        lector->ocupado = false;
                        break;
                    }
                }
                emit listo();
            });
        }
    }
    return lector->ultima;
}

void Almacen::olvidarVideos()
{
    QMutexLocker l(&m_mutex);
    m_videos.clear();
}

void Almacen::olvidar(const QString &ruta)
{
    QMutexLocker l(&m_mutex);
    for (auto it = m_cache.begin(); it != m_cache.end();) {
        if (it.key().startsWith(ruta + u'@')) {
            m_bytes -= it->t.imagen.sizeInBytes();
            it = m_cache.erase(it);
        } else {
            ++it;
        }
    }
}

// ---------------------------------------------------------------- Texto
//
// El acomodo se calcula siempre para un lienzo de 1080 de alto y luego se escala.
// Así los renglones se cortan igual en la vista previa, en 1080p y en 4K.

namespace {

constexpr double altoReferencia = 1080;

struct Acomodo {
    QPainterPath letras;
    QSizeF tamano;
    double margen;
    QList<QRectF> piezas[3]; // letras, palabras y renglones
};

Acomodo acomodar(const EstiloTexto &e, QSizeF lienzo)
{
    const double ancho = altoReferencia * lienzo.width() / lienzo.height() * 0.9;
    QFont f(e.fuente);
    f.setPixelSize(std::max(1, int(std::lround(e.tamano * altoReferencia))));
    f.setWeight(e.negrita ? QFont::Bold : QFont::Normal);
    f.setItalic(e.cursiva);
    f.setHintingPreference(QFont::PreferNoHinting);
    f.setStyleStrategy(QFont::NoSubpixelAntialias);

    if (!e.icono.isEmpty()) {
        Acomodo r;
        const double lado = e.tamano * altoReferencia;
        r.margen = lado * 0.08;
        r.tamano = QSizeF(lado + 2 * r.margen, lado + 2 * r.margen);
        r.letras = (QTransform::fromScale(lado / 24, lado / 24) * QTransform::fromTranslate(r.margen, r.margen)).map(caminoIcono(e.icono));
        r.letras.setFillRule(Qt::OddEvenFill);
        for (auto &p : r.piezas)
            p = {QRectF(0, 0, 1, 1)};
        return r;
    }

    QTextOption op;
    op.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    Acomodo r;
    const QFontMetricsF fm(f);
    double y = 0, mayor = 1;
    struct Renglon {
        QPainterPath camino;
        double ancho;
        QPointF en;
        QList<std::pair<double, double>> letras, palabras; // desde y hasta, en horizontal
    };
    QList<Renglon> renglones;
    const QString contenido = e.contenido.isEmpty() ? QStringLiteral(" ") : e.contenido;
    for (const QString &parrafo : contenido.split(u'\n')) {
        QTextLayout tl(parrafo, f);
        tl.setTextOption(op);
        tl.beginLayout();
        for (QTextLine linea = tl.createLine(); linea.isValid(); linea = tl.createLine()) {
            linea.setLineWidth(ancho);
            QPainterPath c;
            const QString texto = parrafo.mid(linea.textStart(), linea.textLength());
            c.addText(0, 0, f, texto.trimmed());
            Renglon g{c, linea.naturalTextWidth(), {0, y + fm.ascent()}, {}, {}};
            auto cortar = [&](QTextBoundaryFinder::BoundaryType tipo, auto &lista) {
                QTextBoundaryFinder b(tipo, texto);
                for (qsizetype a = 0, z = b.toNextBoundary(); z >= 0; a = z, z = b.toNextBoundary()) {
                    if (texto.mid(a, z - a).trimmed().isEmpty())
                        continue;
                    const double xa = linea.cursorToX(int(linea.textStart() + a)), xz = linea.cursorToX(int(linea.textStart() + z));
                    // Un signo va con la palabra que tiene pegada.
                    if (tipo == QTextBoundaryFinder::Word && a > 0 && !texto[a - 1].isSpace() && !lista.isEmpty())
                        lista.last().second = std::max(xa, xz);
                    else
                        lista.append({std::min(xa, xz), std::max(xa, xz)});
                }
            };
            cortar(QTextBoundaryFinder::Grapheme, g.letras);
            cortar(QTextBoundaryFinder::Word, g.palabras);
            renglones.append(g);
            mayor = std::max(mayor, linea.naturalTextWidth());
            y += fm.height();
        }
        tl.endLayout();
    }
    // Espacio para la sombra y para letras que sobresalen de su caja.
    r.margen = f.pixelSize() * 0.25;
    for (Renglon &g : renglones) {
        const double x = (mayor - g.ancho) * e.alineacion / 2;
        r.letras.addPath(g.camino.translated(r.margen + x, r.margen + g.en.y()));
    }
    r.letras.setFillRule(Qt::WindingFill);
    r.tamano = QSizeF(mayor + 2 * r.margen, y + 2 * r.margen);
    // Entre todas las piezas de un renglón cubren todo su ancho, y entre los renglones, todo el alto.
    for (qsizetype i = 0; i < renglones.size(); ++i) {
        const Renglon &g = renglones[i];
        const double x = r.margen + (mayor - g.ancho) * e.alineacion / 2;
        const double arriba = i ? r.margen + fm.height() * double(i) : 0;
        const double abajo = i + 1 < renglones.size() ? r.margen + fm.height() * double(i + 1) : r.tamano.height();
        auto agregar = [&](QList<QRectF> &a, const QList<std::pair<double, double>> &cortes) {
            for (qsizetype k = 0; k < cortes.size(); ++k) {
                const double izq = k ? x + (cortes[k - 1].second + cortes[k].first) / 2 : 0;
                const double der = k + 1 < cortes.size() ? x + (cortes[k].second + cortes[k + 1].first) / 2 : r.tamano.width();
                a.append(QRectF(izq / r.tamano.width(), arriba / r.tamano.height(), (der - izq) / r.tamano.width(),
                                (abajo - arriba) / r.tamano.height()));
            }
        };
        agregar(r.piezas[0], g.letras);
        agregar(r.piezas[1], g.palabras);
        if (!g.letras.isEmpty())
            agregar(r.piezas[2], {{0, g.ancho}});
    }
    return r;
}

void desenfocar(QImage &im, int radio)
{
    // Tres pasadas de promedio móvil se aproximan a un desenfoque gaussiano.
    const int w = im.width(), h = im.height();
    std::vector<uchar> linea(size_t(std::max(w, h)));
    auto pasar = [&](uchar *p, int paso, int n) {
        for (int i = 0; i < n; ++i)
            linea[size_t(i)] = p[qsizetype(i) * paso];
        int suma = 0;
        for (int i = -radio; i <= radio; ++i)
            suma += i >= 0 && i < n ? linea[size_t(i)] : 0;
        for (int i = 0; i < n; ++i) {
            p[qsizetype(i) * paso] = uchar(suma / (2 * radio + 1));
            suma += (i + radio + 1 < n ? linea[size_t(i + radio + 1)] : 0) - (i - radio >= 0 ? linea[size_t(i - radio)] : 0);
        }
    };
    for (int k = 0; k < 3; ++k) {
        for (int y = 0; y < h; ++y)
            pasar(im.scanLine(y), 1, w);
        for (int x = 0; x < w; ++x)
            pasar(im.bits() + x, int(im.bytesPerLine()), h);
    }
}

} // namespace

static QImage pintar(const EstiloTexto &e, const Acomodo &a, double escala)
{
    const QSize px = (a.tamano * escala).toSize().expandedTo({1, 1});
    auto trazar = [&](QImage &im, QColor color, double dy) {
        QPainter p(&im);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(px.width() / a.tamano.width(), px.height() / a.tamano.height());
        p.translate(0, dy);
        p.fillPath(a.letras, color);
    };
    QImage im(px, QImage::Format_ARGB32_Premultiplied);
    im.fill(Qt::transparent);
    if (e.sombra) {
        QImage sombra(px, QImage::Format_Alpha8);
        sombra.fill(0);
        trazar(sombra, Qt::black, a.margen * 0.16);
        desenfocar(sombra, std::max(1, int(a.margen * 0.16 * escala)));
        QImage negra(px, QImage::Format_ARGB32_Premultiplied);
        negra.fill(QColor(0, 0, 0, 190));
        negra.setAlphaChannel(sombra);
        QPainter p(&im);
        p.setOpacity(0.75);
        p.drawImage(0, 0, negra);
    }
    trazar(im, e.color, 0);
    return im;
}

QList<QRectF> piezasTexto(const EstiloTexto &e, QSizeF lienzo, PiezaTexto pieza)
{
    return acomodar(e, lienzo).piezas[int(pieza)];
}

QImage pintarTexto(const EstiloTexto &e, QSizeF lienzo, double escala)
{
    return pintar(e, acomodar(e, lienzo), escala);
}

QSizeF Almacen::medirTexto(const EstiloTexto &e, QSizeF lienzo)
{
    return acomodar(e, lienzo).tamano * (lienzo.height() / altoReferencia);
}

QSizeF tamanoNatural(const Proyecto &p, const Diapositiva &d, const Capa &c)
{
    if (c.tipo == TipoCapa::Texto) {
        EstiloTexto e = c.texto;
        e.contenido = textoResuelto(p, d, e.contenido);
        return Almacen::medirTexto(e, p.lienzo);
    }
    if (c.tipo == TipoCapa::Color || c.tipo == TipoCapa::Ajuste || c.tipo == TipoCapa::Grupo)
        return p.lienzo;
    const Medio *m = p.medio(c.medio);
    return m ? QSizeF(m->tamano) : QSizeF();
}

Textura Almacen::texto(const EstiloTexto &e, QSizeF lienzo, double detalle)
{
    const Acomodo a = acomodar(e, lienzo);
    double escala = lienzo.height() / altoReferencia * detalle;
    escala = std::min(escala, 8192 / std::max(a.tamano.width(), a.tamano.height()));
    const QString clave = QStringLiteral("texto@%1|%2|%3|%4|%5%6%7|%8|%9")
                              .arg(e.contenido, e.fuente, e.color.name(QColor::HexArgb))
                              .arg(e.tamano)
                              .arg(e.alineacion)
                              .arg(e.negrita)
                              .arg(e.cursiva)
                              .arg(e.sombra)
                              .arg(escala, 0, 'f', 3)
                          + QString::number(lienzo.width() / lienzo.height(), 'f', 4) + u'|' + e.icono;
    {
        QMutexLocker l(&m_mutex);
        if (auto it = m_cache.find(clave); it != m_cache.end()) {
            it->uso = ++m_reloj;
            return it->t;
        }
    }
    QImage im = pintar(e, a, escala);
    im.convertTo(QImage::Format_RGBA8888);
    const QImage lineal = premultiplicadaLineal(im);

    QMutexLocker l(&m_mutex);
    const Textura t{lineal, ++m_version};
    guardar(clave, t);
    return t;
}

} // namespace mf
