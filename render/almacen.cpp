// SPDX-License-Identifier: GPL-3.0-or-later
#include "almacen.h"
#include "iconos.h"
#include "medios/ff.h"

#include <QColorSpace>
#include <QFloat16>
#include <QGlyphRun>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QRawFont>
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
    double renglon = 0, primero = 0; // altura de un renglón y dónde empieza el primero
    struct Trozo {
        QPainterPath camino;
        QRectF caja; // con su margen
    };
    QList<Trozo> trozos[3]; // letras, palabras y renglones
};

Acomodo acomodar(const EstiloTexto &e, QSizeF lienzo)
{
    const double ancho = altoReferencia * lienzo.width() / lienzo.height() * 0.9;
    QFont f(e.fuente);
    f.setPixelSize(std::max(1, int(std::lround(e.tamano * altoReferencia))));
    f.setWeight(e.negrita ? QFont::Bold : QFont::Normal);
    f.setItalic(e.cursiva);
    f.setLetterSpacing(QFont::AbsoluteSpacing, e.espaciado * f.pixelSize());
    f.setHintingPreference(QFont::PreferNoHinting);
    f.setStyleStrategy(QFont::NoSubpixelAntialias);

    if (!e.icono.isEmpty()) {
        Acomodo r;
        const double lado = e.tamano * altoReferencia;
        r.margen = lado * (0.08 + e.contorno);
        r.renglon = lado;
        r.primero = r.margen;
        r.tamano = QSizeF(lado + 2 * r.margen, lado + 2 * r.margen);
        r.letras = (QTransform::fromScale(lado / 24, lado / 24) * QTransform::fromTranslate(r.margen, r.margen)).map(caminoIcono(e.icono));
        r.letras.setFillRule(Qt::OddEvenFill);
        for (auto &q : r.trozos)
            q = {{r.letras, QRectF({0, 0}, r.tamano)}};
        return r;
    }

    QTextOption op;
    op.setWrapMode(e.corrido ? QTextOption::NoWrap : QTextOption::WrapAtWordBoundaryOrAnywhere);
    Acomodo r;
    const QFontMetricsF fm(f);
    double y = 0, mayor = 1;
    struct Renglon {
        QPainterPath camino;
        double ancho;
        QPointF en;
        struct Corte {
            double izq, der;
            QPainterPath camino;
        };
        QList<Corte> letras, palabras;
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
            // El espacio que sigue a la última letra no cuenta: descentraría el renglón.
            const double largo = std::max(1.0, linea.naturalTextWidth() - e.espaciado * f.pixelSize());
            Renglon g{c, largo, {0, y + fm.ascent()}, {}, {}};
            auto cortar = [&](QTextBoundaryFinder::BoundaryType tipo, auto &lista) {
                QTextBoundaryFinder b(tipo, texto);
                for (qsizetype a = 0, z = b.toNextBoundary(); z >= 0; a = z, z = b.toNextBoundary()) {
                    if (texto.mid(a, z - a).trimmed().isEmpty())
                        continue;
                    // De los signos ya acomodados, para no perder las ligaduras ni los enlaces de cada escritura.
                    QPainterPath trozo;
                    for (const QGlyphRun &g : linea.glyphRuns(int(linea.textStart() + a), int(z - a))) {
                        const auto numeros = g.glyphIndexes();
                        const auto lugares = g.positions();
                        for (qsizetype i = 0; i < numeros.size(); ++i)
                            trozo.addPath(g.rawFont().pathForGlyph(numeros[i]).translated(lugares[i].x(), lugares[i].y() - linea.y() - linea.ascent()));
                    }
                    const double xa = linea.cursorToX(int(linea.textStart() + a)), xz = linea.cursorToX(int(linea.textStart() + z));
                    // Un signo va con la palabra que tiene pegada.
                    if (tipo == QTextBoundaryFinder::Word && a > 0 && !texto[a - 1].isSpace() && !lista.isEmpty()) {
                        lista.last().der = std::max(xa, xz);
                        lista.last().camino.addPath(trozo);
                    } else {
                        lista.append({std::min(xa, xz), std::max(xa, xz), trozo});
                    }
                }
            };
            cortar(QTextBoundaryFinder::Grapheme, g.letras);
            cortar(QTextBoundaryFinder::Word, g.palabras);
            renglones.append(g);
            mayor = std::max(mayor, largo);
            y += fm.height();
        }
        tl.endLayout();
    }
    // Espacio para la sombra y para letras que sobresalen de su caja.
    r.margen = f.pixelSize() * (0.25 + e.contorno);
    r.renglon = fm.height();
    r.primero = r.margen;
    for (Renglon &g : renglones) {
        const double x = (mayor - g.ancho) * e.alineacion / 2;
        r.letras.addPath(g.camino.translated(r.margen + x, r.margen + g.en.y()));
    }
    r.letras.setFillRule(Qt::WindingFill);
    r.tamano = QSizeF(mayor + 2 * r.margen, y + 2 * r.margen);
    for (qsizetype i = 0; i < renglones.size(); ++i) {
        const Renglon &g = renglones[i];
        const double x = r.margen + (mayor - g.ancho) * e.alineacion / 2;
        const auto agregar = [&](QList<Acomodo::Trozo> &a, double izq, double der, QPainterPath c) {
            c.setFillRule(Qt::WindingFill);
            a.append({c.translated(x, r.margen + g.en.y()),
                      QRectF(x + izq - r.margen, r.renglon * double(i), der - izq + 2 * r.margen, r.renglon + 2 * r.margen)});
        };
        for (const auto &c : g.letras)
            agregar(r.trozos[0], c.izq, c.der - e.espaciado * f.pixelSize(), c.camino);
        for (const auto &c : g.palabras)
            agregar(r.trozos[1], c.izq, c.der - e.espaciado * f.pixelSize(), c.camino);
        if (!g.letras.isEmpty())
            agregar(r.trozos[2], 0, g.ancho, g.camino);
    }
    return r;
}

// Las piezas separadas, para que al moverse ninguna lleve un pedazo de su vecina.
struct Suelto {
    Acomodo a;
    QList<QRectF> fuentes; // de cada trozo, en fracciones
};
Suelto soltar(const Acomodo &a, PiezaTexto pieza)
{
    Suelto r;
    const QList<Acomodo::Trozo> &trozos = a.trozos[int(pieza)];
    double area = 0, ancho = 1;
    for (const auto &t : trozos) {
        area += t.caja.width();
        ancho = std::max(ancho, t.caja.width());
    }
    // Los renglones de la hoja caen en múltiplos del renglón del título, para que el degradado coincida.
    const double alto = trozos.isEmpty() ? 1 : trozos.first().caja.height();
    const double paso = a.renglon * std::ceil(alto / a.renglon - 1e-6);
    ancho = std::max(ancho, std::sqrt(area * paso));
    double x = 0, y = 0;
    QList<QPointF> lugares;
    for (const auto &t : trozos) {
        if (x > 0 && x + t.caja.width() > ancho + 1) {
            x = 0;
            y += paso;
        }
        lugares.append({x, y});
        r.a.letras.addPath(t.camino.translated(QPointF(x, y) - t.caja.topLeft()));
        x += t.caja.width();
    }
    r.a.letras.setFillRule(a.letras.fillRule());
    r.a.tamano = QSizeF(ancho, y + alto);
    r.a.margen = a.margen;
    r.a.renglon = a.renglon;
    r.a.primero = a.primero;
    for (qsizetype i = 0; i < trozos.size(); ++i)
        r.fuentes.append(QRectF(lugares[i].x() / r.a.tamano.width(), lugares[i].y() / r.a.tamano.height(),
                                trozos[i].caja.width() / r.a.tamano.width(), trozos[i].caja.height() / r.a.tamano.height()));
    return r;
}

} // namespace

static QImage pintar(const EstiloTexto &e, const Acomodo &a, double escala)
{
    const QSize px = (a.tamano * escala).toSize().expandedTo({1, 1});
    const double lado = e.tamano * altoReferencia;
    auto trazar = [&](QImage &im, const QBrush &relleno, const QColor &borde) {
        QPainter p(&im);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(px.width() / a.tamano.width(), px.height() / a.tamano.height());
        // El contorno va detrás: así no adelgaza las letras.
        if (const double grueso = std::max(e.contorno, e.acabado == 3 ? 0.015 : 0.0); grueso > 0)
            p.strokePath(a.letras, QPen(borde, 2 * grueso * lado, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (e.acabado == 3) {
            p.setCompositionMode(QPainter::CompositionMode_Clear);
            p.fillPath(a.letras, Qt::black);
        } else {
            p.fillPath(a.letras, relleno);
        }
    };
    QImage im(px, QImage::Format_ARGB32_Premultiplied);
    im.fill(Qt::transparent);
    QBrush relleno(e.color);
    if (e.acabado == 1 || e.acabado == 2) {
        // El degradado se repite en cada renglón.
        QLinearGradient g(0, a.primero + a.renglon * 0.2, 0, a.primero + a.renglon * 1.2);
        g.setSpread(QGradient::RepeatSpread);
        if (e.acabado == 1) {
            g.setStops({{0, e.color}, {0.65, e.color2}, {0.8, e.color2}, {1, e.color}});
        } else {
            // Claro arriba, un corte oscuro a la mitad y otra vez claro: como un metal que refleja el horizonte.
            const auto mezcla = [](QColor x, QColor y, float k) {
                return QColor::fromRgbF(x.redF() + (y.redF() - x.redF()) * k, x.greenF() + (y.greenF() - x.greenF()) * k, x.blueF() + (y.blueF() - x.blueF()) * k, x.alphaF());
            };
            g.setStops({{0, mezcla(e.color, Qt::white, 0.75f)}, {0.18, e.color}, {0.33, mezcla(e.color, e.color2, 0.6f)}, {0.37, e.color2},
                        {0.52, e.color}, {0.62, mezcla(e.color, Qt::white, 0.6f)}, {0.75, e.color2}, {1, mezcla(e.color, Qt::white, 0.75f)}});
        }
        relleno = g;
    }
    trazar(im, relleno, e.acabado == 3 ? e.color : e.colorContorno);
    return im;
}

QList<PiezaSuelta> piezasTexto(const EstiloTexto &e, QSizeF lienzo, PiezaTexto pieza)
{
    const Acomodo a = acomodar(e, lienzo);
    const Suelto s = soltar(a, pieza);
    QList<PiezaSuelta> r;
    for (qsizetype i = 0; i < s.fuentes.size(); ++i) {
        const QRectF c = a.trozos[int(pieza)][i].caja;
        r.append({QRectF(c.x() / a.tamano.width(), c.y() / a.tamano.height(), c.width() / a.tamano.width(), c.height() / a.tamano.height()), s.fuentes[i]});
    }
    return r;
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

Textura Almacen::texto(const EstiloTexto &e, QSizeF lienzo, double detalle, std::optional<PiezaTexto> sueltas)
{
    Acomodo a = acomodar(e, lienzo);
    if (sueltas)
        a = soltar(a, *sueltas).a;
    double escala = lienzo.height() / altoReferencia * detalle;
    escala = std::min(escala, 8192 / std::max(a.tamano.width(), a.tamano.height()));
    const QString clave = QStringLiteral("texto@%1|%2|%3|%4|%5%6%7|%8")
                              .arg(e.contenido, e.fuente, e.color.name(QColor::HexArgb))
                              .arg(e.tamano)
                              .arg(e.alineacion)
                              .arg(e.negrita)
                              .arg(e.cursiva)
                              .arg(escala, 0, 'f', 3)
                          + QString::number(lienzo.width() / lienzo.height(), 'f', 4) + u'|' + e.icono
                          + (e.corrido ? u'c' : u'-') + QStringLiteral("|%1|%2|%3|%4|%5|%6").arg(sueltas ? int(*sueltas) : -1).arg(e.acabado).arg(e.color2.name(QColor::HexArgb)).arg(e.contorno).arg(e.colorContorno.name(QColor::HexArgb)).arg(e.espaciado);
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
