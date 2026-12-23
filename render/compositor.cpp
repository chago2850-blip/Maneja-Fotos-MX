// SPDX-License-Identifier: GPL-3.0-or-later
#include "compositor.h"

#include <QFile>
#include <QMatrix4x4>

#include <cmath>
#include <cstring>

namespace mf {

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
    };
    return lista;
}

static int numeroDe(const QString &tipo)
{
    for (const TipoTransicion &t : transiciones())
        if (tipo == QLatin1String(t.id))
            return t.numero;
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

void Compositor::preparar(QRhiResourceUpdateBatch *u, QSize tamano, QRhiRenderTarget *destino)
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
    }

    if (!m_lienzos[0].textura || m_lienzos[0].textura->pixelSize() != tamano) {
        const auto formato = m_rhi->isTextureFormatSupported(QRhiTexture::RGBA16F, QRhiTexture::RenderTarget)
                                 ? QRhiTexture::RGBA16F
                                 : QRhiTexture::RGBA8;
        for (Lienzo &l : m_lienzos) {
            l.destino.reset();
            l.textura.reset(m_rhi->newTexture(formato, tamano, 1, QRhiTexture::RenderTarget));
            l.textura->create();
            l.destino.reset(m_rhi->newTextureRenderTarget({QRhiColorAttachment(l.textura.get())}));
            if (!m_paseLienzo)
                m_paseLienzo.reset(l.destino->newCompatibleRenderPassDescriptor());
            l.destino->setRenderPassDescriptor(m_paseLienzo.get());
            l.destino->create();
        }
        using E = QRhiShaderResourceBinding;
        constexpr auto ambos = E::VertexStage | E::FragmentStage;
        m_enlacesMezcla.reset(m_rhi->newShaderResourceBindings());
        m_enlacesMezcla->setBindings({
            E::uniformBufferWithDynamicOffset(0, ambos, m_uniformes.get(), sizeof(Datos)),
            E::sampledTexture(1, E::FragmentStage, m_lienzos[0].textura.get(), m_directo.get()),
            E::sampledTexture(2, E::FragmentStage, m_lienzos[1].textura.get(), m_directo.get()),
        });
        m_enlacesMezcla->create();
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
    if (!m_dibujoMezcla || !m_paseFinal->isCompatible(destino->renderPassDescriptor())) {
        m_dibujoMezcla.reset();
        m_paseFinal.reset(destino->renderPassDescriptor()->newCompatibleRenderPassDescriptor());
        m_dibujoMezcla = tuberia("mezcla.frag", m_enlacesMezcla.get(), m_paseFinal.get(), false);
    }
}

int g_variante = 0;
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
    const QRhiTexture::Flags usos = g_variante == 1 ? QRhiTexture::Flags() : (QRhiTexture::MipMapped | QRhiTexture::UsedWithGenerateMips);
    qInfo("AUTOPRUEBA sube %dx%d f%d v%d", im.width(), im.height(), int(im.format()), g_variante);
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
    if (g_variante == 4) u->uploadTexture(s.textura.get(), im.convertToFormat(QImage::Format_RGBA8888)); else
    u->uploadTexture(s.textura.get(), QRhiTextureUploadDescription({0, 0, datos}));
    if (g_variante != 1) u->generateMips(s.textura.get());
    s.version = t.version;
    return &s;
}

std::vector<Compositor::Dibujo> Compositor::capas(QRhiResourceUpdateBatch *u, const Proyecto &p, int i, qint64 t,
                                                  QSizeF lienzo)
{
    std::vector<Dibujo> r;
    QMatrix4x4 orto = m_rhi->clipSpaceCorrMatrix();
    orto.ortho(0, float(lienzo.width()), float(lienzo.height()), 0, -1, 1);
    for (const Capa &c : p.diapositivas[i].capas) {
        const double opacidad = std::clamp(c.opacidad.en(t), 0.0, 1.0);
        if (!c.visible || opacidad <= 0)
            continue;
        Textura tex;
        QSizeF natural;
        QString clave;
        if (c.tipo == TipoCapa::Texto) {
            if (c.texto.contenido.isEmpty())
                continue;
            natural = Almacen::medirTexto(c.texto, lienzo);
            tex = m_almacen->texto(c.texto, lienzo, std::clamp(c.escala.maximo(), 0.1, 8.0));
            clave = c.id;
        } else {
            const Medio *m = p.medio(c.medio);
            if (!m)
                continue;
            natural = m->tamano;
            // Tamaño al que se verá el medio completo, contando lo que quede recortado.
            const QSizeF visto = tamanoBase(c, natural, lienzo) * std::max(0.01, c.escala.maximo());
            const QSizeF completo(visto.width() / c.recorte.width(), visto.height() / c.recorte.height());
            if (c.tipo == TipoCapa::Video) {
                qint64 tm = c.entrada + t;
                const qint64 fin = c.salida > 0 ? std::min(c.salida, m->duracion) : m->duracion;
                tm = std::clamp<qint64>(tm, 0, std::max<qint64>(0, fin - 1)); // al terminar, se queda el último cuadro
                tex = m_almacen->video(c.id, *m, tm, completo.toSize().expandedTo({2, 2}), m_esperar);
                clave = c.id;
            } else {
                tex = m_almacen->imagen(*m, int(std::max(completo.width(), completo.height())), m_esperar);
                clave = m->id + u'@' + QString::number(tex.imagen.width());
            }
        }
        if (tex.imagen.isNull()) {
            m_incompleto = true;
            continue;
        }
        const Subida *s = subir(u, clave, tex);
        if (!s)
            continue;
        Datos d{};
        const QMatrix4x4 m = orto * QMatrix4x4(transformar(c, t, natural, lienzo));
        std::memcpy(d.matriz, m.constData(), sizeof d.matriz);
        const QRectF z = c.tipo == TipoCapa::Texto ? QRectF(0, 0, 1, 1) : c.recorte;
        d.zona[0] = float(z.x());
        d.zona[1] = float(z.y());
        d.zona[2] = float(z.width());
        d.zona[3] = float(z.height());
        d.datos[0] = float(opacidad);
        d.datos[1] = s->lineal || g_variante == 2 ? 0.f : 1.f;
        d.datos[2] = float(g_variante);
        r.push_back({s->enlaces.get(), escribir(d)});
    }
    return r;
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
    preparar(u, tamano, destino);

    const Instante ahora = p.en(t);
    std::vector<Dibujo> dibujos[2];
    if (ahora.a >= 0)
        dibujos[0] = capas(u, p, ahora.a, ahora.ta, tamano);
    if (ahora.b >= 0)
        dibujos[1] = capas(u, p, ahora.b, ahora.tb, tamano);

    Datos f{};
    QMatrix4x4 orto = m_rhi->clipSpaceCorrMatrix();
    orto.ortho(0, 1, 1, 0, -1, 1);
    std::memcpy(f.matriz, orto.constData(), sizeof f.matriz);
    f.zona[0] = float(tamano.width()) / float(tamano.height());
    f.zona[1] = m_rhi->isYUpInFramebuffer() ? 1.f : 0.f;
    f.datos[0] = float(ahora.avance);
    f.datos[1] = ahora.b >= 0 ? float(numeroDe(p.diapositivas[ahora.b].transicion.tipo)) : 0.f;
    const quint32 enFinal = escribir(f);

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
    for (int k = 0; k < 2; ++k) {
        if (indices[k] < 0)
            continue;
        const QColor fondo = p.diapositivas[indices[k]].fondo;
        cb->beginPass(m_lienzos[k].destino.get(),
                      QColor::fromRgbF(lineal(fondo.redF()), lineal(fondo.greenF()), lineal(fondo.blueF())), {1.f, 0}, u);
        u = nullptr;
        if (!dibujos[k].empty()) {
            cb->setGraphicsPipeline(m_dibujoCapa.get());
            cb->setViewport(ventana);
            for (const Dibujo &d : dibujos[k])
            { dibujar(d.enlaces, d.desplazamiento); if (g_variante == 3) dibujar(d.enlaces, d.desplazamiento); }
        }
        cb->endPass();
    }
    cb->beginPass(destino, Qt::black, {1.f, 0}, u);
    if (ahora.a >= 0) {
        cb->setGraphicsPipeline(m_dibujoMezcla.get());
        cb->setViewport(ventana);
        dibujar(m_enlacesMezcla.get(), enFinal);
    }
    cb->endPass();
    depurar();
}

} // namespace mf
