// SPDX-License-Identifier: GPL-3.0-or-later
#include "compositor.h"

#include <QFloat16>
#include <QRgbaFloat>
#include <QFile>
#include <QMatrix4x4>
#include <QVarLengthArray>
#include <QtMath>

#include <cmath>
#include <cstring>

namespace mf {

constexpr int conPantalla = -1; // en enlazar(): la tabla de colores de la pantalla
constexpr int pasosTabla = 33;

const std::vector<TipoTransicion> &transiciones()
{
    static const std::vector<TipoTransicion> lista = {
        {"corte", QT_TRANSLATE_NOOP("Transiciones", "Corte directo"), 0},
        {"fundido", QT_TRANSLATE_NOOP("Transiciones", "Fundido"), 1},
        {"barrido", QT_TRANSLATE_NOOP("Transiciones", "Barrido suave"), 2},
        {"papel-picado", QT_TRANSLATE_NOOP("Transiciones", "Papel picado"), 3},
        {"biombo", QT_TRANSLATE_NOOP("Transiciones", "Biombo"), 4},
        {"oleaje", QT_TRANSLATE_NOOP("Transiciones", "Oleaje"), 5},
        {"acercamiento", QT_TRANSLATE_NOOP("Transiciones", "Acercamiento"), 6},
        {"fuga-de-luz", QT_TRANSLATE_NOOP("Transiciones", "Fuga de luz"), 10},
        {"destello", QT_TRANSLATE_NOOP("Transiciones", "Destello"), 11},
        {"luces-de-fiesta", QT_TRANSLATE_NOOP("Transiciones", "Luces de fiesta"), 13},
        {"polvo-de-oro", QT_TRANSLATE_NOOP("Transiciones", "Polvo de oro"), 17},
        {"fuegos-artificiales", QT_TRANSLATE_NOOP("Transiciones", "Fuegos artificiales"), 18},
        {"brasas", QT_TRANSLATE_NOOP("Transiciones", "Brasas"), 12},
        {"tinta", QT_TRANSLATE_NOOP("Transiciones", "Tinta"), 14},
        {"prisma", QT_TRANSLATE_NOOP("Transiciones", "Prisma"), 19},
        {"caleidoscopio", QT_TRANSLATE_NOOP("Transiciones", "Caleidoscopio"), 16},
        {"falla-digital", QT_TRANSLATE_NOOP("Transiciones", "Falla digital"), 15},
        {"exhibicion", QT_TRANSLATE_NOOP("Transiciones", "Sala de exhibición"), 25},
        {"cubo", QT_TRANSLATE_NOOP("Transiciones", "Cubo"), 20},
        {"puertas", QT_TRANSLATE_NOOP("Transiciones", "Puertas"), 22},
        {"voltear", QT_TRANSLATE_NOOP("Transiciones", "Voltear"), 26},
        {"latigazo", QT_TRANSLATE_NOOP("Transiciones", "Latigazo"), 23},
        {"torbellino", QT_TRANSLATE_NOOP("Transiciones", "Torbellino"), 24},
        {"remolino", QT_TRANSLATE_NOOP("Transiciones", "Remolino"), 29},
        {"mosaico", QT_TRANSLATE_NOOP("Transiciones", "Mosaico"), 27},
        {"burbujas", QT_TRANSLATE_NOOP("Transiciones", "Burbujas"), 28},
        {"pagina", QT_TRANSLATE_NOOP("Transiciones", "Vuelta de página"), 21},
        {"rasgado", QT_TRANSLATE_NOOP("Transiciones", "Papel rasgado"), 32},
        {"confeti", QT_TRANSLATE_NOOP("Transiciones", "Confeti"), 31},
        {"cempasuchil", QT_TRANSLATE_NOOP("Transiciones", "Cempasúchil"), 30},
        {"talavera", QT_TRANSLATE_NOOP("Transiciones", "Talavera"), 34},
        {"sarape", QT_TRANSLATE_NOOP("Transiciones", "Sarape"), 33},
        {"telon", QT_TRANSLATE_NOOP("Transiciones", "Telón"), 35},
        {"brochazos", QT_TRANSLATE_NOOP("Transiciones", "Brochazos"), 36},
        {"panal", QT_TRANSLATE_NOOP("Transiciones", "Panal"), 37},
    };
    return lista;
}

static int numeroDe(const QString &tipo)
{
    for (const TipoTransicion &t : transiciones())
        if (tipo == QLatin1String(t.id))
            return t.numero;
    if (tipo == u"propia")
        return 7;
    return 1; // una transición desconocida se muestra como fundido
}

static QShader sombreador(const char *nombre)
{
    QFile f(QStringLiteral(":/sombreadores/%1.qsb").arg(QLatin1String(nombre)));
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Falta el sombreador %s", nombre);
    return QShader::fromSerialized(f.readAll());
}

static float lineal(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

Compositor::Compositor(QRhi *rhi, Almacen *almacen, bool esperar) : m_rhi(rhi), m_almacen(almacen), m_esperar(esperar) {}
Compositor::~Compositor() = default;

quint32 Compositor::escribir(const Datos &d)
{
    const auto en = quint32(m_cola.size());
    m_cola.resize(en + m_paso);
    std::memcpy(m_cola.data() + en, &d, sizeof d);
    return en;
}

void Compositor::preparar(QRhiResourceUpdateBatch *u, QSize tamano, QRhiRenderTarget *destino, bool niveles, int familia)
{
    static const float cuadrado[] = {0, 0, 0, 1, 1, 0, 1, 1};
    if (!m_vertices) {
        m_vertices.reset(m_rhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, sizeof cuadrado));
        m_vertices->create();
        u->uploadStaticBuffer(m_vertices.get(), cuadrado);
        m_muestreo.reset(m_rhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::Linear,
                                           QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
        m_muestreo->create();
        m_directo.reset(m_rhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::None,
                                          QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge));
        m_directo->create();
        m_paso = quint32(m_rhi->ubufAligned(sizeof(Datos)));
        m_uniformes.reset(m_rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, m_paso * 32));
        m_uniformes->create();
        m_vacia.reset(m_rhi->newTexture(QRhiTexture::RGBA8, {1, 1}));
        m_vacia->create();
        m_tablaPantalla.reset(m_rhi->newTexture(m_rhi->isTextureFormatSupported(QRhiTexture::RGBA16F) ? QRhiTexture::RGBA16F
                                                                                                    : QRhiTexture::RGBA8,
                                                {pasosTabla * pasosTabla, pasosTabla}));
        m_tablaPantalla->create();
    }

    if (!m_lienzos[0].textura || m_lienzos[0].textura->pixelSize() != tamano || niveles != m_niveles) {
        m_niveles = niveles;
        m_enlacesLienzos.clear();
        for (Lienzo &l : m_lienzos)
            l = {};
        crearLienzo(0, tamano);
        crearLienzo(1, tamano);
    }

    auto tuberia = [&](const char *frag, QRhiShaderResourceBindings *enlaces, QRhiRenderPassDescriptor *pase,
                       bool transparencia) {
        std::unique_ptr<QRhiGraphicsPipeline> g(m_rhi->newGraphicsPipeline());
        g->setShaderStages({{QRhiShaderStage::Vertex, sombreador("cuadro.vert")},
                            {QRhiShaderStage::Fragment, sombreador(frag)}});
        QRhiVertexInputLayout entrada;
        entrada.setBindings({{2 * sizeof(float)}});
        entrada.setAttributes({{0, 0, QRhiVertexInputAttribute::Float2, 0}});
        g->setVertexInputLayout(entrada);
        g->setTopology(QRhiGraphicsPipeline::TriangleStrip);
        if (transparencia) {
            QRhiGraphicsPipeline::TargetBlend b; // por omisión: alfa premultiplicado
            b.enable = true;
            g->setTargetBlends({b});
        }
        g->setShaderResourceBindings(enlaces);
        g->setRenderPassDescriptor(pase);
        if (!g->create()) {
            qWarning("No se pudo crear el dibujo %s", frag);
            m_falla = true;
        }
        return g;
    };

    if (!m_dibujoCapa) {
        using E = QRhiShaderResourceBinding;
        m_enlacesCapa.reset(m_rhi->newShaderResourceBindings());
        m_enlacesCapa->setBindings({
            E::uniformBufferWithDynamicOffset(0, E::VertexStage | E::FragmentStage, m_uniformes.get(), sizeof(Datos)),
            E::sampledTexture(1, E::FragmentStage, m_vacia.get(), m_muestreo.get()),
        });
        m_enlacesCapa->create();
        m_dibujoCapa = tuberia("capa.frag", m_enlacesCapa.get(), m_paseLienzo.get(), true);
    }
    if (!m_paseFinal || !m_paseFinal->isCompatible(destino->renderPassDescriptor())) {
        m_dibujosMezcla = {};
        m_paseFinal.reset(destino->renderPassDescriptor()->newCompatibleRenderPassDescriptor());
    }
    // Cada familia de transiciones se prepara la primera vez que se usa: compilarlas todas al abrir tarda.
    static const char *const familias[] = {"mezcla.frag", "luces.frag", "espacio.frag", "papel.frag"};
    if (!m_dibujosMezcla[familia])
        m_dibujosMezcla[familia] = tuberia(familias[familia], enlazar({0, 1, 0, conPantalla}), m_paseFinal.get(), false);
    if (!m_dibujoFusion)
        m_dibujoFusion = tuberia("fusion.frag", enlazar({0, 0, 0}), m_paseLienzo.get(), false);
}

// De los colores del pase a los de la pantalla: una tabla de rojo y azul a lo ancho y verde a lo alto.
void Compositor::ajustarPantalla(QRhiResourceUpdateBatch *u, bool gamaAmplia)
{
    if (!m_pantallaCambio && gamaAmplia == m_tablaAmplia)
        return;
    m_pantallaCambio = false;
    m_tablaAmplia = gamaAmplia;
    const QColorSpace origen = espacioDeTrabajo(gamaAmplia);
    // Sin perfil, lo normal es que la pantalla muestre sRGB.
    const QColorSpace pantalla = m_pantalla.isValidTarget() ? m_pantalla : QColorSpace(QColorSpace::SRgb);
    m_ajuste = !m_enPantalla || pantalla == origen ? 0 : pantalla == QColorSpace(QColorSpace::SRgb) ? 2 : 1;
    if (m_ajuste != 1)
        return;
    const QColorTransform cambio = origen.transformationToColorSpace(pantalla);
    constexpr int n = pasosTabla;
    const bool flotante = m_tablaPantalla->format() == QRhiTexture::RGBA16F;
    QByteArray b(n * n * n * (flotante ? 8 : 4), Qt::Uninitialized);
    auto *f = reinterpret_cast<qfloat16 *>(b.data());
    auto *c = reinterpret_cast<uchar *>(b.data());
    for (int g = 0; g < n; ++g)
        for (int z = 0; z < n; ++z)
            for (int r = 0; r < n; ++r) {
                const QRgbaFloat32 q = cambio.map(QRgbaFloat32{float(r) / (n - 1), float(g) / (n - 1), float(z) / (n - 1), 1.f});
                for (float v : {q.r, q.g, q.b, 1.f}) {
                    if (flotante)
                        *f++ = qfloat16(v);
                    else
                        *c++ = uchar(std::lround(std::clamp(v, 0.f, 1.f) * 255));
                }
            }
    u->uploadTexture(m_tablaPantalla.get(), QRhiTextureUploadDescription({0, 0, QRhiTextureSubresourceUploadDescription(b)}));
}

void Compositor::crearLienzo(int i, QSize tamano)
{
    Lienzo &l = m_lienzos[i];
    if (l.textura)
        return;
    const auto formato = m_rhi->isTextureFormatSupported(QRhiTexture::RGBA16F, QRhiTexture::RenderTarget)
                             ? QRhiTexture::RGBA16F
                             : QRhiTexture::RGBA8;
    QRhiTexture::Flags usos = QRhiTexture::RenderTarget;
    if (m_niveles)
        usos |= QRhiTexture::MipMapped | QRhiTexture::UsedWithGenerateMips;
    l.textura.reset(m_rhi->newTexture(formato, tamano, 1, usos));
    l.textura->create();
    auto destino = [&](QRhiTextureRenderTarget::Flags f, std::unique_ptr<QRhiRenderPassDescriptor> &pase) {
        std::unique_ptr<QRhiTextureRenderTarget> d(m_rhi->newTextureRenderTarget({QRhiColorAttachment(l.textura.get())}, f));
        if (!pase)
            pase.reset(d->newCompatibleRenderPassDescriptor());
        d->setRenderPassDescriptor(pase.get());
        d->create();
        return d;
    };
    l.destino = destino({}, m_paseLienzo);
    l.conserva = destino(QRhiTextureRenderTarget::PreserveColorContents, m_paseConserva);
}

QRhiShaderResourceBindings *Compositor::enlazar(std::initializer_list<int> lienzos)
{
    auto &e = m_enlacesLienzos[lienzos];
    if (!e) {
        using E = QRhiShaderResourceBinding;
        QVarLengthArray<E, 5> lista{E::uniformBufferWithDynamicOffset(0, E::VertexStage | E::FragmentStage,
                                                                      m_uniformes.get(), sizeof(Datos))};
        int n = 1;
        for (int i : lienzos)
            lista.append(E::sampledTexture(n++, E::FragmentStage, i == conPantalla ? m_tablaPantalla.get() : m_lienzos[i].textura.get(), m_directo.get()));
        e.reset(m_rhi->newShaderResourceBindings());
        e->setBindings(lista.cbegin(), lista.cend());
        e->create();
    }
    return e.get();
}

// El lienzo como imagen de una capa de ajuste.
QRhiShaderResourceBindings *Compositor::enlazarFondo(int lienzo)
{
    auto &e = m_enlacesLienzos[{lienzo}];
    if (!e) {
        using E = QRhiShaderResourceBinding;
        e.reset(m_rhi->newShaderResourceBindings());
        e->setBindings({
            E::uniformBufferWithDynamicOffset(0, E::VertexStage | E::FragmentStage, m_uniformes.get(), sizeof(Datos)),
            E::sampledTexture(1, E::FragmentStage, m_lienzos[lienzo].textura.get(), m_niveles ? m_muestreo.get() : m_directo.get()),
        });
        e->create();
    }
    return e.get();
}

Compositor::Subida *Compositor::subir(QRhiResourceUpdateBatch *u, const QString &clave, const Textura &t)
{
    Subida &s = m_subidas[clave.toStdString()];
    s.uso = m_cuadro;
    if (s.version == t.version && s.textura)
        return &s;
    QImage im = t.imagen;
    const int tope = m_rhi->resourceLimit(QRhi::TextureSizeMax);
    if (im.width() > tope || im.height() > tope)
        im = im.scaled(tope, tope, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    constexpr auto usos = QRhiTexture::MipMapped | QRhiTexture::UsedWithGenerateMips;
    s.lineal = im.format() == QImage::Format_RGBA16FPx4_Premultiplied;
    auto formato = s.lineal ? QRhiTexture::RGBA16F : QRhiTexture::RGBA8;
    if (s.lineal && !m_rhi->isTextureFormatSupported(formato, usos)) {
        formato = QRhiTexture::RGBA8;
        im.convertTo(QImage::Format_RGBA8888_Premultiplied);
    }
    if (!s.textura || s.textura->pixelSize() != im.size() || s.textura->format() != formato) {
        s.enlaces.reset();
        s.textura.reset(m_rhi->newTexture(formato, im.size(), 1, usos));
        if (!s.textura->create()) {
            qWarning("Sin memoria de video para %dx%d", im.width(), im.height());
            s.textura.reset();
            return nullptr;
        }
        using E = QRhiShaderResourceBinding;
        s.enlaces.reset(m_rhi->newShaderResourceBindings());
        s.enlaces->setBindings({
            E::uniformBufferWithDynamicOffset(0, E::VertexStage | E::FragmentStage, m_uniformes.get(), sizeof(Datos)),
            E::sampledTexture(1, E::FragmentStage, s.textura.get(), m_muestreo.get()),
        });
        s.enlaces->create();
        s.bytes = im.sizeInBytes() * 4 / 3;
    }
    QRhiTextureSubresourceUploadDescription datos(im.constBits(), quint32(im.sizeInBytes()));
    datos.setDataStride(quint32(im.bytesPerLine()));
    u->uploadTexture(s.textura.get(), QRhiTextureUploadDescription({0, 0, datos}));
    u->generateMips(s.textura.get());
    s.version = t.version;
    return &s;
}

static void poner(float (&v)[4], double a, double b, double c, double d)
{
    v[0] = float(a);
    v[1] = float(b);
    v[2] = float(c);
    v[3] = float(d);
}

// Los colores se eligen en sRGB; en gama amplia los mismos se escriben con otros números.
static void ponerColor(float (&v)[4], const QColor &c, bool gamaAmplia)
{
    const float r = lineal(c.redF()), g = lineal(c.greenF()), b = lineal(c.blueF());
    if (gamaAmplia)
        poner(v, 0.8224621f * r + 0.1775380f * g, 0.0331941f * r + 0.9668058f * g, 0.0170827f * r + 0.0723974f * g + 0.9105199f * b, c.alphaF());
    else
        poner(v, r, g, b, c.alphaF());
}

const QList<PiezaSuelta> &Compositor::piezas(const QString &id, const EstiloTexto &e, PiezaTexto pieza, QSizeF lienzo)
{
    Piezas &p = m_piezas[id];
    if (p.zonas.isEmpty() || p.estilo != e || p.lienzo != lienzo || p.pieza != pieza)
        p = {e, lienzo, pieza, piezasTexto(e, lienzo, pieza)};
    return p.zonas;
}

std::vector<Compositor::Dibujo> Compositor::capa(QRhiResourceUpdateBatch *u, const Proyecto &p, const Diapositiva &d,
                                                 const Capa &c, qint64 t, QSizeF lienzo)
{
    const double opacidad = d.opacidad(c, t);
    if (c.tipo == TipoCapa::Grupo || opacidad <= 0)
        return {};
    Textura tex;
    QSizeF natural = lienzo;
    QString clave;
    EstiloTexto estilo = c.texto;
    const bool ajuste = c.tipo == TipoCapa::Ajuste;
    if (c.tipo == TipoCapa::Texto) {
        estilo.contenido = textoResuelto(p, d, c.texto.contenido);
        if (estilo.icono.isEmpty() && estilo.contenido.trimmed().isEmpty())
            return {};
        natural = Almacen::medirTexto(estilo, lienzo);
        tex = m_almacen->texto(estilo, lienzo, std::clamp(d.escalaMaxima(c), 0.1, 8.0));
        clave = c.id;
    } else if (c.tipo != TipoCapa::Color && !ajuste) {
        const Medio *m = p.medio(c.medio);
        if (!m)
            return {};
        natural = m->tamano;
        // Tamaño al que se verá el medio completo, contando lo que quede recortado.
        const QSizeF visto = tamanoBase(c, natural, lienzo) * std::max(0.01, d.escalaMaxima(c));
        const QSizeF completo(visto.width() / c.recorte.width(), visto.height() / c.recorte.height());
        if (c.tipo == TipoCapa::Video) {
            qint64 tm = c.momentoDeVideo(t);
            const qint64 fin = c.salida > 0 ? std::min(c.salida, m->duracion) : m->duracion;
            tm = std::clamp<qint64>(tm, 0, std::max<qint64>(0, fin - 1)); // al terminar, se queda el último cuadro
            tex = m_almacen->video(c.id, *m, tm, completo.toSize().expandedTo({2, 2}), m_esperar,
                                     c.mezclarCuadros && std::abs(c.velocidad * c.ritmo.en(t)) < 1, p.gamaAmplia);
            clave = c.id;
        } else {
            tex = m_almacen->imagen(*m, int(std::max(completo.width(), completo.height())), m_esperar, p.gamaAmplia);
            clave = m->id + u'@' + QString::number(tex.imagen.width()) + (p.gamaAmplia ? u"p3" : u"");
        }
    }
    QRhiShaderResourceBindings *enlaces = m_enlacesCapa.get();
    bool recortada = false; // tiene transparencia propia
    Datos x{};
    if (ajuste) {
        enlaces = nullptr; // se conoce hasta dibujar: es el lienzo con las capas de atrás
        poner(x.textura, lienzo.width(), lienzo.height(), 0, 0);
    } else if (c.tipo != TipoCapa::Color) {
        if (tex.imagen.isNull()) {
            m_incompleto = true;
            return {};
        }
        const Subida *s = subir(u, clave, tex);
        if (!s)
            return {};
        enlaces = s->enlaces.get();
        recortada = s->lineal;
        const QSize puntos = s->textura->pixelSize();
        poner(x.textura, puntos.width(), puntos.height(),
              p.gamaAmplia && tex.imagen.colorSpace().primaries() != QColorSpace::Primaries::DciP3D65, 0);
    }

    QMatrix4x4 orto = m_rhi->clipSpaceCorrMatrix();
    orto.ortho(0, float(lienzo.width()), float(lienzo.height()), 0, -1, 1);
    const QMatrix4x4 m = orto * QMatrix4x4(transformar(d, c, t, natural, lienzo));
    std::memcpy(x.matriz, m.constData(), sizeof x.matriz);
    const QSizeF base = tamanoBase(c, natural, lienzo);
    const double alto = lienzo.height();
    const bool conMedio = c.tipo == TipoCapa::Imagen || c.tipo == TipoCapa::Video;
    const QRectF z = conMedio ? c.recorte : QRectF(0, 0, 1, 1);
    const bool conSilueta = c.tipo != TipoCapa::Texto && (c.silueta.forma != Forma::Rectangulo || c.silueta.esquinas > 0
                                                          || c.silueta.suavizado > 0 || c.silueta.borde > 0);
    const Ajustes &a = c.ajustes;
    const double brillo = a.brillo.en(t), contraste = a.contraste.en(t), saturacion = a.saturacion.en(t),
                 enfoque = c.tipo == TipoCapa::Color ? 0 : std::clamp(a.enfoque.en(t), 0.0, 1.0),
                 rojo = a.rojo.en(t), verde = a.verde.en(t), azul = a.azul.en(t), mapa = std::clamp(a.mapa.en(t), 0.0, 1.0),
                 temperatura = a.temperatura.en(t), tinte = a.tinte.en(t), vineta = std::clamp(a.vineta.en(t), 0.0, 1.0);
    const double radio = c.tipo == TipoCapa::Color ? 0 : std::clamp(a.desenfoque.en(t), 0.0, 1.0) * 0.08 * alto;
    const double lado = std::min(base.width(), base.height()) / 2;

    poner(x.zona, z.x(), z.y(), z.width(), z.height());
    poner(x.datos, opacidad, recortada || ajuste ? 0 : 1, c.tipo == TipoCapa::Color ? 1 : ajuste ? 3 : 0,
          brillo != 0 || contraste != 0 || saturacion != 0 || temperatura != 0 || tinte != 0 || vineta != 0
              || rojo != 0 || verde != 0 || azul != 0 || mapa != 0);
    poner(x.canales, rojo, verde, azul, c.tipo == TipoCapa::Color ? 0 : std::clamp(a.separacion.en(t), 0.0, 1.0) * 0.03);
    ponerColor(x.mapa1, a.mapaOscuro, p.gamaAmplia);
    ponerColor(x.mapa2, a.mapaClaro, p.gamaAmplia);
    x.mapa1[3] = float(mapa);
    poner(x.pieza, 0, 0, 1, 1);
    poner(x.medida, 0, 0, base.width(), base.height());
    if (conSilueta)
        poner(x.forma, int(c.silueta.forma), c.silueta.esquinas * lado, c.silueta.suavizado * lado, c.silueta.borde * alto);

    std::vector<Dibujo> r;
    const bool conClave = conMedio && c.clave.activa;
    if (conClave) {
        // El color se compara por su tono, sin la claridad, para que las sombras del fondo también desaparezcan.
        float w[4];
        ponerColor(w, c.clave.color.toRgb(), p.gamaAmplia);
        auto curva = [](float v) { return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f; };
        const QColor k = QColor::fromRgbF(std::min(1.f, curva(w[0])), std::min(1.f, curva(w[1])), std::min(1.f, curva(w[2])));
        const double luz = 0.299 * k.redF() + 0.587 * k.greenF() + 0.114 * k.blueF();
        poner(x.color1, (k.blueF() - luz) * 0.564, (k.redF() - luz) * 0.713, c.clave.alcance * 0.4, 0.01 + c.clave.suavidad * 0.3);
        x.relleno[0] = 1;
    }
    if (c.silueta.sombra > 0 && c.tipo != TipoCapa::Texto && !ajuste && !(conClave && !conSilueta)) {
        Datos s = x;
        const double difusa = std::max(1.0, c.silueta.tamanoSombra * 0.08 * alto), baja = difusa * 0.6;
        s.datos[0] = float(opacidad * c.silueta.sombra);
        s.datos[1] = recortada && !conSilueta ? 0.f : 1.f;
        s.datos[2] = 2;
        poner(s.medida, (difusa + baja) / base.width(), (difusa + baja) / base.height(), base.width(), base.height());
        poner(s.efecto, 0, 0, difusa, baja);
        poner(s.color1, 0, 0, 0, 0);
        poner(s.relleno, 0, 0, 0, 0);
        r.push_back({enlaces, escribir(s)});
    }
    if (radio > 0 && recortada && !conSilueta) {
        x.medida[0] = float(radio / base.width());
        x.medida[1] = float(radio / base.height());
    }
    poner(x.tono, brillo, contraste, saturacion, temperatura);
    poner(x.efecto, tinte, vineta, radio, enfoque);
    ponerColor(x.borde, c.silueta.colorBorde, p.gamaAmplia);
    if (c.tipo == TipoCapa::Color) {
        const double g = qDegreesToRadians(c.relleno.angulo);
        auto premultiplicado = [&p](float (&v)[4], const QColor &q) {
            ponerColor(v, q, p.gamaAmplia);
            for (int i = 0; i < 3; ++i)
                v[i] *= v[3];
        };
        premultiplicado(x.color1, c.relleno.color1);
        premultiplicado(x.color2, c.relleno.color2);
        poner(x.relleno, c.relleno.tipo, std::cos(g), std::sin(g), 0);
    }
    const bool esTexto = c.tipo == TipoCapa::Texto;
    const qint64 dentro = t - c.desde, dura = c.termina(d.duracion) - c.desde;
    QTransform entera = transformar(d, c, t, natural, lienzo);
    // La capa completa o una de sus piezas, movida y teñida.
    const auto ponerMatriz = [&](Datos &q, const QTransform &w) {
        const QMatrix4x4 mp = orto * QMatrix4x4(w);
        std::memcpy(q.matriz, mp.constData(), sizeof q.matriz);
    };
    const EstadoTitulo titulo = ajuste ? EstadoTitulo() : estadoDeTitulo(c.animaTexto, dentro, dura);
    if (titulo.escala != 1) {
        entera = QTransform::fromTranslate(-0.5, -0.5) * QTransform::fromScale(titulo.escala, titulo.escala)
                 * QTransform::fromTranslate(0.5, 0.5) * entera;
        ponerMatriz(x, entera);
        if (!r.empty())
            std::memcpy(m_cola.data() + r.front().desplazamiento, x.matriz, sizeof x.matriz);
    }
    poner(x.brillo, titulo.luz, titulo.lugar, titulo.ancho, titulo.fuerza);
    if (esTexto && c.texto.caja.alpha() > 0 && titulo.entrada > 0) {
        // El recuadro se abre desde el lado en que está alineado el título.
        Datos q = x;
        const double desdeX = c.texto.alineacion / 2.0;
        ponerMatriz(q, QTransform::fromTranslate(-desdeX, 0) * QTransform::fromScale(titulo.entrada, 1) * QTransform::fromTranslate(desdeX, 0) * entera);
        poner(q.datos, opacidad, 0, 1, 0);
        poner(q.medida, 0, 0, base.width() * titulo.entrada, base.height());
        poner(q.canales, 0, 0, 0, 0);
        poner(q.relleno, 0, 0, 0, 0);
        poner(q.forma, 0, c.texto.esquinasCaja * base.height() / 2, 0, 0);
        poner(q.brillo, 0, 0, 0, 0);
        ponerColor(q.color1, c.texto.caja, p.gamaAmplia);
        for (int i = 0; i < 3; ++i)
            q.color1[i] *= q.color1[3];
        r.push_back({enlaces, escribir(q)});
    }
    const double em = c.texto.tamano * alto;
    const auto sombra = [&](const Datos &q, QSizeF px, double visto) {
        const double difusa = std::max(1.0, em * 0.075) + q.efecto[2], baja = em * 0.04;
        Datos g = q;
        g.datos[0] = float(q.datos[0] * visto * 0.6);
        g.datos[1] = g.datos[3] = 0;
        g.datos[2] = 2;
        poner(g.efecto, 0, 0, difusa, baja);
        g.medida[0] = float((difusa + baja) / px.width());
        g.medida[1] = float((difusa + baja) / px.height());
        poner(g.color1, 0, 0, 0, 0);
        poner(g.relleno, 0, 0, 0, 0);
        r.push_back({enlaces, escribir(g)});
    };
    // El resplandor es una copia borrosa y de color, detrás de las letras.
    const auto resplandor = [&](const Datos &q, QSizeF px, double fuerza, const QColor &color) {
        const double difusa = std::max(1.0, em * 0.34);
        Datos g = q;
        g.datos[0] = q.datos[0] * float(std::min(1.0, 0.35 + 0.65 * fuerza));
        g.datos[1] = 0;
        g.datos[2] = 2;
        g.datos[3] = 0;
        poner(g.efecto, 0, 0, difusa, 0);
        g.medida[0] = float(difusa / px.width());
        g.medida[1] = float(difusa / px.height());
        ponerColor(g.color1, color, p.gamaAmplia);
        poner(g.relleno, 0, 0, 0, 0.4 + 2.2 * fuerza);
        r.push_back({enlaces, escribir(g)});
    };
    if (!ajuste && c.animaTexto.activa()) {
        const QList<PiezaSuelta> sueltas = esTexto ? piezas(c.id, estilo, c.animaTexto.pieza, lienzo) : QList<PiezaSuelta>();
        QList<QRectF> zonas;
        for (const PiezaSuelta &q : sueltas)
            zonas.append(q.zona);
        if (!esTexto)
            zonas = cuadricula(c.animaTexto.columnas, c.animaTexto.filas);
        const QList<double> turnos = turnosDePiezas(c.animaTexto.orden, zonas);
        const double renglon = esTexto ? em : base.height() / c.animaTexto.filas;
        std::vector<EstadoPieza> estados;
        for (int i = 0; i < zonas.size(); ++i)
            estados.push_back(estadoDePieza(c.animaTexto,
                                            {turnos[i], i, {(zonas[i].center().x() - 0.5) * base.width() / renglon, (zonas[i].center().y() - 0.5) * base.height() / renglon}},
                                            int(zonas.size()), dentro, dura));
        // En reposo el título se dibuja entero, sin cortes entre letras.
        if (std::any_of(estados.begin(), estados.end(), [](const EstadoPieza &e) { return e != EstadoPieza(); })) {
            // La sombra va completándose conforme las piezas llegan a su lugar.
            if (!esTexto && !r.empty()) {
                const auto listas = std::count(estados.begin(), estados.end(), EstadoPieza());
                reinterpret_cast<Datos *>(m_cola.data() + r.front().desplazamiento)->datos[0] *= float(listas) / float(estados.size());
            }
            if (esTexto) {
                const Subida *s = subir(u, c.id + QStringLiteral("piezas"), m_almacen->texto(estilo, lienzo, std::clamp(d.escalaMaxima(c), 0.1, 8.0), c.animaTexto.pieza));
                if (!s)
                    return r;
                enlaces = s->enlaces.get();
                poner(x.textura, s->textura->pixelSize().width(), s->textura->pixelSize().height(), x.textura[2], 0);
            }
            std::vector<std::pair<Datos, QSizeF>> letras;
            for (int i = 0; i < zonas.size(); ++i) {
                const EstadoPieza &e = estados[size_t(i)];
                if (e.opacidad <= 0 || e.escala * e.ancho <= 0.001 || e.escala * e.alto <= 0.001 || e.parte.width() <= 0.001 || e.parte.height() <= 0.001)
                    continue;
                const QRectF z0 = zonas[i];
                const QRectF q(z0.x() + e.parte.x() * z0.width(), z0.y() + e.parte.y() * z0.height(), e.parte.width() * z0.width(), e.parte.height() * z0.height());
                const QSizeF px(q.width() * base.width(), q.height() * base.height());
                QTransform local = QTransform::fromTranslate(-0.5, -0.5) * QTransform::fromScale(px.width(), px.height());
                local *= QTransform::fromScale(e.escala * e.ancho, e.escala * e.alto) * QTransform().rotate(e.giro);
                if (e.giroX != 0 || e.giroY != 0)
                    local *= enPerspectiva(e.giroX, e.giroY, 5 * renglon);
                local *= QTransform::fromTranslate(q.center().x() * base.width() + e.dx * renglon,
                                                   (q.center().y() + e.corre * z0.height()) * base.height() + e.dy * renglon);
                local *= QTransform::fromScale(1 / base.width(), 1 / base.height());
                Datos y = x;
                ponerMatriz(y, local * entera);
                poner(y.pieza, q.x(), q.y(), q.width(), q.height());
                if (esTexto) {
                    // De su lugar en el título a su lugar en la imagen de piezas.
                    const QRectF w = sueltas[i].fuente;
                    const double kx = w.width() / z0.width(), ky = w.height() / z0.height();
                    poner(y.zona, w.x() - z0.x() * kx, w.y() - z0.y() * ky, kx, ky);
                }
                y.medida[0] = y.medida[1] = 0;
                y.datos[0] = float(opacidad * e.opacidad);
                if (e.tinta.isValid()) {
                    ponerColor(y.tinta, e.tinta, p.gamaAmplia);
                    y.tinta[3] = e.tinta.alphaF();
                }
                if (e.ruido > 0)
                    poner(y.ruido, e.ruido, e.borrado, renglon * (e.ruido == 1 ? 0.035 : 0.3), i);
                y.canales[3] = std::max(y.canales[3], float(e.separacion * 0.09 * renglon / base.width()));
                const double borroso = c.tipo == TipoCapa::Color ? 0 : e.desenfoque * renglon;
                if (borroso > 0.3) {
                    y.efecto[2] = std::hypot(y.efecto[2], float(borroso));
                    y.efecto[3] = 0;
                }
                // Lo borroso se sale de la pieza; lo que tiene orilla propia, como una foto cortada, no.
                if (esTexto && y.efecto[2] > 0) {
                    y.medida[0] = float(y.efecto[2] / px.width());
                    y.medida[1] = float(y.efecto[2] / px.height());
                }
                if (esTexto) {
                    const double visto = e.ruido ? 1 - e.borrado : 1;
                    if (c.texto.sombra)
                        sombra(y, px, visto);
                    if (c.texto.resplandor > 0) {
                        Datos g = y;
                        g.datos[0] *= float(visto);
                        resplandor(g, px, c.texto.resplandor, c.texto.colorResplandor);
                    }
                    if (e.luz > 0) {
                        Datos g = y;
                        g.datos[0] *= float(visto * e.luz);
                        resplandor(g, px, 0.8, e.tinta.isValid() ? QColor(e.tinta.rgb()) : c.texto.resplandor > 0 ? c.texto.colorResplandor : c.texto.color);
                    }
                }
                letras.emplace_back(y, px);
            }
            // Todas las luces quedan detrás de todas las letras.
            for (const auto &[y, px] : letras)
                r.push_back({enlaces, escribir(y)});
            return r;
        }
    }
    if (esTexto && c.texto.sombra)
        sombra(x, base, 1);
    if (esTexto && c.texto.resplandor > 0)
        resplandor(x, base, c.texto.resplandor, c.texto.colorResplandor);
    r.push_back({enlaces, escribir(x)});
    return r;
}

std::vector<Compositor::Paso> Compositor::capas(QRhiResourceUpdateBatch *u, const Proyecto &p, const Diapositiva &d,
                                                qint64 t, QSizeF lienzo)
{
    std::vector<Paso> r;
    for (const Capa &c : d.capas) {
        if (!d.visible(c) || d.esMascara(c))
            continue;
        Paso paso;
        paso.capa = capa(u, p, d, c, t, lienzo);
        if (paso.capa.empty())
            continue;
        const Capa *m = c.mascara == c.id ? nullptr : d.capa(c.mascara);
        if (m && m->tipo == TipoCapa::Ajuste)
            m = nullptr;
        paso.ajuste = c.tipo == TipoCapa::Ajuste;
        paso.conNiveles = paso.ajuste && c.ajustes.desenfoque.en(t) > 0;
        paso.aparte = paso.ajuste || m || c.fusion != Fusion::Normal;
        if (paso.aparte) {
            if (m)
                paso.mascara = capa(u, p, d, *m, t, lienzo);
            Datos f = pantallaCompleta();
            poner(f.datos, int(c.fusion), m ? (c.mascaraDesplaza ? 3 : c.mascaraLuz ? 2 : 1) : 0, c.mascaraInvertida ? 1 : 0,
                  std::clamp(c.desplaza.en(t), 0.0, 1.0) * 0.4);
            f.zona[0] = float(lienzo.height() / lienzo.width());
            paso.fusion = escribir(f);
        }
        r.push_back(std::move(paso));
    }
    return r;
}

Compositor::Datos Compositor::pantallaCompleta() const
{
    Datos f{};
    QMatrix4x4 orto = m_rhi->clipSpaceCorrMatrix();
    orto.ortho(0, 1, 1, 0, -1, 1);
    std::memcpy(f.matriz, orto.constData(), sizeof f.matriz);
    f.zona[1] = m_rhi->isYUpInFramebuffer() ? 1.f : 0.f;
    return f;
}

void Compositor::depurar()
{
    // Conserva lo usado hace poco; el resto se libera si ocupa demasiado.
#ifdef Q_OS_ANDROID
    constexpr qint64 limite = 192ll << 20;
#else
    constexpr qint64 limite = 768ll << 20;
#endif
    qint64 total = 0;
    for (auto &[k, s] : m_subidas)
        total += s.bytes;
    for (auto it = m_subidas.begin(); it != m_subidas.end() && total > limite;) {
        if (it->second.uso < m_cuadro) {
            total -= it->second.bytes;
            it = m_subidas.erase(it);
        } else {
            ++it;
        }
    }
}

void Compositor::componer(QRhiCommandBuffer *cb, const Proyecto &p, qint64 t, QRhiRenderTarget *destino)
{
    ++m_cuadro;
    m_incompleto = false;
    m_cola.clear();
    const QSize tamano = destino->pixelSize();
    QRhiResourceUpdateBatch *u = m_rhi->nextResourceUpdateBatch();
    const Instante ahora = p.en(t);
    // Según el proyecto y no el instante, para no rehacer los lienzos a media reproducción.
    const bool niveles = std::any_of(p.diapositivas.begin(), p.diapositivas.end(), [](const Diapositiva &d) {
        return std::any_of(d.capas.begin(), d.capas.end(), [](const Capa &c) {
            return c.tipo == TipoCapa::Ajuste && (c.ajustes.desenfoque.animado() || c.ajustes.desenfoque.inicial() > 0);
        });
    });
    const int numero = ahora.b >= 0 ? numeroDe(p.diapositivas[ahora.b].transicion.tipo) : 0;
    const int familia = numero / 10; // las decenas dicen en qué sombreador está cada transición
    preparar(u, tamano, destino, niveles, familia);
    ajustarPantalla(u, p.gamaAmplia);

    std::vector<Paso> pasos[2];
    if (ahora.a >= 0)
        pasos[0] = capas(u, p, p.diapositivas[ahora.a], ahora.ta, tamano);
    if (ahora.b >= 0)
        pasos[1] = capas(u, p, p.diapositivas[ahora.b], ahora.tb, tamano);
    const Diapositiva encima = p.capaDeMarca();
    const std::vector<Paso> marca = capas(u, p, encima, t, tamano);

    Datos f = pantallaCompleta();
    f.zona[0] = float(tamano.width()) / float(tamano.height());
    f.datos[0] = float(ahora.avance);
    f.datos[1] = float(numero);
    f.datos[2] = marca.empty() ? 0.f : 1.f;
    f.datos[3] = float(m_ajuste);
    if (numero == 7) {
        const TransicionPropia y = p.diapositivas[ahora.b].transicion.propia.value_or(TransicionPropia());
        poner(f.tono, int(y.cortina), qDegreesToRadians(y.angulo), y.suavidad, y.repetir);
        poner(f.efecto, y.entra.x, y.entra.y, y.entra.escala, qDegreesToRadians(y.entra.giro));
        poner(f.forma, y.sale.x, y.sale.y, y.sale.escala, qDegreesToRadians(y.sale.giro));
    }
    const quint32 enFinal = escribir(f);

    for (const auto &lista : pasos)
        for (const Paso &paso : lista)
            if (paso.aparte)
                for (int i : {2, 3, 4})
                    crearLienzo(i, tamano);
    if (!marca.empty())
        crearLienzo(3, tamano);

    if (m_cola.size() > m_uniformes->size()) {
        // Muchas capas: el búfer crece y los enlaces que lo usan se renuevan solos al dibujar.
        m_uniformes->setSize(quint32(m_cola.size() * 2));
        m_uniformes->create();
    }
    u->updateDynamicBuffer(m_uniformes.get(), 0, quint32(m_cola.size()), m_cola.data());

    const QRhiCommandBuffer::VertexInput vertices(m_vertices.get(), 0);
    auto dibujar = [&](QRhiShaderResourceBindings *enlaces, quint32 desplazamiento) {
        const QRhiCommandBuffer::DynamicOffset o(0, desplazamiento);
        cb->setShaderResources(enlaces, 1, &o);
        cb->setVertexInput(0, 1, &vertices);
        cb->draw(4);
    };
    const QRhiViewport ventana(0, 0, float(tamano.width()), float(tamano.height()));
    const int indices[2] = {ahora.a, ahora.b};
    int lienzos[2] = {0, 1}, libre = 2;
    for (int k = 0; k < 2; ++k) {
        if (indices[k] < 0)
            continue;
        float fondo[4];
        ponerColor(fondo, p.diapositivas[indices[k]].fondo, p.gamaAmplia);
        bool abierto = false, limpio = false;
        auto pase = [&](QRhiRenderTarget *en, const QColor &color, QRhiGraphicsPipeline *g) {
            if (abierto)
                cb->endPass();
            cb->beginPass(en, color, {1.f, 0}, u);
            u = nullptr;
            abierto = true;
            cb->setGraphicsPipeline(g);
            cb->setViewport(ventana);
        };
        auto seguir = [&] {
            if (limpio)
                pase(m_lienzos[lienzos[k]].conserva.get(), Qt::black, m_dibujoCapa.get());
            else
                pase(m_lienzos[lienzos[k]].destino.get(), QColor::fromRgbF(fondo[0], fondo[1], fondo[2]), m_dibujoCapa.get());
            limpio = true;
        };
        bool enLienzo = false;
        for (const Paso &paso : pasos[k]) {
            if (!paso.aparte) {
                if (!enLienzo)
                    seguir();
                enLienzo = true;
                for (const Dibujo &d : paso.capa)
                    dibujar(d.enlaces, d.desplazamiento);
                continue;
            }
            if (!limpio)
                seguir();
            if (paso.conNiveles) {
                u = m_rhi->nextResourceUpdateBatch();
                u->generateMips(m_lienzos[lienzos[k]].textura.get());
            }
            pase(m_lienzos[3].destino.get(), Qt::transparent, m_dibujoCapa.get());
            for (const Dibujo &d : paso.capa)
                dibujar(paso.ajuste ? enlazarFondo(lienzos[k]) : d.enlaces, d.desplazamiento);
            if (!paso.mascara.empty()) {
                pase(m_lienzos[4].destino.get(), Qt::transparent, m_dibujoCapa.get());
                for (const Dibujo &d : paso.mascara)
                    dibujar(d.enlaces, d.desplazamiento);
            }
            pase(m_lienzos[libre].destino.get(), Qt::black, m_dibujoFusion.get());
            dibujar(enlazar({lienzos[k], 3, m_lienzos[4].textura ? 4 : 3}), paso.fusion);
            std::swap(lienzos[k], libre);
            enLienzo = false;
        }
        if (!limpio)
            seguir();
        cb->endPass();
    }
    if (!marca.empty()) {
        // La marca queda fuera de las transiciones: se une al final, sobre la mezcla.
        cb->beginPass(m_lienzos[3].destino.get(), Qt::transparent, {1.f, 0}, u);
        u = nullptr;
        cb->setGraphicsPipeline(m_dibujoCapa.get());
        cb->setViewport(ventana);
        for (const Paso &paso : marca)
            for (const Dibujo &d : paso.capa)
                dibujar(d.enlaces, d.desplazamiento);
        cb->endPass();
    }
    cb->beginPass(destino, Qt::black, {1.f, 0}, u);
    if (ahora.a >= 0) {
        cb->setGraphicsPipeline(m_dibujosMezcla[familia].get());
        cb->setViewport(ventana);
        dibujar(enlazar({lienzos[0], lienzos[1], marca.empty() ? lienzos[0] : 3, conPantalla}), enFinal);
    }
    cb->endPass();
    depurar();
}

} // namespace mf
