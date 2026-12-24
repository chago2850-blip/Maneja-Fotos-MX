// SPDX-License-Identifier: GPL-3.0-or-later
#include "lectores.h"
#include "ff.h"
#include "nucleo/archivo.h"
#include "rango.h"

#define LIBRAW_NODLL
#include <libraw/libraw.h>

#include <QColorSpace>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QSet>
#include <QTransform>

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace mf {

namespace ff {

Entrada abrir(const QString &ruta)
{
    AVFormatContext *f = nullptr;
    revisar(avformat_open_input(&f, ruta.toUtf8().constData(), nullptr, nullptr), "No se pudo abrir el archivo");
    Entrada e(f);
    revisar(avformat_find_stream_info(f, nullptr), "No se pudo leer el archivo");
    return e;
}

Codec abrirDecodificador(AVStream *s, int hilos)
{
    const AVCodec *c = avcodec_find_decoder(s->codecpar->codec_id);
    if (!c)
        throw Error("Formato no compatible");
    Codec ctx(avcodec_alloc_context3(c));
    revisar(avcodec_parameters_to_context(ctx.get(), s->codecpar), "Formato no compatible");
    ctx->pkt_timebase = s->time_base;
    ctx->thread_count = hilos;
    revisar(avcodec_open2(ctx.get(), c, nullptr), "No se pudo abrir el decodificador");
    return ctx;
}

} // namespace ff

using namespace ff;

static AVStream *mejorPista(AVFormatContext *f, AVMediaType tipo)
{
    const int i = av_find_best_stream(f, tipo, -1, -1, nullptr, 0);
    return i < 0 ? nullptr : f->streams[i];
}

// Giro de la cámara, en múltiplos de 90 grados en el sentido de las manecillas.
static int giroDe(const AVPacketSideData *datos, int cuantos)
{
    const AVPacketSideData *l = av_packet_side_data_get(datos, cuantos, AV_PKT_DATA_DISPLAYMATRIX);
    if (!l || l->size < 9 * sizeof(int32_t))
        return 0;
    const double g = av_display_rotation_get(reinterpret_cast<const int32_t *>(l->data));
    return std::isnan(g) ? 0 : ((int(std::lround(-g / 90)) % 4) + 4) % 4 * 90;
}

static int giroDe(const AVStream *s)
{
    return giroDe(s->codecpar->coded_side_data, s->codecpar->nb_coded_side_data);
}

static QSize tamanoVisible(AVFormatContext *f, AVStream *s)
{
    const AVRational p = av_guess_sample_aspect_ratio(f, s, nullptr);
    QSize t(s->codecpar->width, s->codecpar->height);
    if (p.num > 0 && p.den > 0)
        t.setWidth(int(av_rescale(t.width(), p.num, p.den)));
    return giroDe(s) % 180 ? t.transposed() : t;
}

bool esHeif(const QString &ruta)
{
    QFile f(ruta);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QByteArray b = f.read(12);
    static const QList<QByteArray> marcas{"heic", "heix", "heim", "heis", "mif1", "avif"};
    return b.mid(4, 4) == "ftyp" && marcas.contains(b.mid(8, 4));
}

// Decodifica la única imagen que trae cada pista.
static void leerImagenes(AVFormatContext *f, const std::vector<int> &pistas,
                         const std::function<void(int, const AVFrame *)> &usar)
{
    std::vector<Codec> codecs(f->nb_streams);
    for (unsigned i = 0; i < f->nb_streams; ++i)
        f->streams[i]->discard = AVDISCARD_ALL;
    for (int i : pistas) {
        f->streams[i]->discard = AVDISCARD_DEFAULT;
        codecs[i] = abrirDecodificador(f->streams[i], 1);
    }
    const Paquete paquete(av_packet_alloc());
    const Cuadro cuadro(av_frame_alloc());
    size_t faltan = pistas.size();
    while (faltan && av_read_frame(f, paquete.get()) >= 0) {
        Codec &c = codecs[paquete->stream_index];
        if (c) {
            revisar(avcodec_send_packet(c.get(), paquete.get()), "La foto está dañada");
            avcodec_send_packet(c.get(), nullptr);
            revisar(avcodec_receive_frame(c.get(), cuadro.get()), "La foto está dañada");
            usar(paquete->stream_index, cuadro.get());
            c.reset();
            --faltan;
        }
        av_packet_unref(paquete.get());
    }
    if (faltan)
        throw Error("La foto está incompleta");
}

static QColorSpace colorDeIcc(const uint8_t *datos, size_t n)
{
    return QColorSpace::fromIccProfile(QByteArray(reinterpret_cast<const char *>(datos), qsizetype(n)));
}

QImage leerHeif(const QString &ruta, QString *error)
{
    try {
        const Entrada f = abrir(ruta);
        // Los teléfonos parten la foto en mosaicos; la foto completa se describe aparte.
        const AVStreamGroup *grupo = nullptr;
        for (unsigned i = 0; i < f->nb_stream_groups; ++i) {
            const AVStreamGroup *g = f->stream_groups[i];
            if (g->type == AV_STREAM_GROUP_PARAMS_TILE_GRID && (!grupo || g->disposition & AV_DISPOSITION_DEFAULT))
                grupo = g;
        }
        const AVStreamGroupTileGrid *mosaico = grupo ? grupo->params.tile_grid : nullptr;
        std::vector<int> pistas;
        QSize total;
        QRect visible;
        const AVPacketSideData *datos;
        int cuantos;
        if (mosaico) {
            for (unsigned k = 0; k < mosaico->nb_tiles; ++k)
                pistas.push_back(grupo->streams[mosaico->offsets[k].idx]->index);
            std::sort(pistas.begin(), pistas.end());
            pistas.erase(std::unique(pistas.begin(), pistas.end()), pistas.end());
            total = {mosaico->coded_width, mosaico->coded_height};
            visible = {mosaico->horizontal_offset, mosaico->vertical_offset, mosaico->width, mosaico->height};
            datos = mosaico->coded_side_data;
            cuantos = mosaico->nb_coded_side_data;
        } else {
            const AVStream *s = mejorPista(f.get(), AVMEDIA_TYPE_VIDEO);
            if (!s)
                throw Error("El archivo no tiene una foto");
            pistas.push_back(s->index);
            total = {s->codecpar->width, s->codecpar->height};
            visible = QRect(QPoint(), total);
            datos = s->codecpar->coded_side_data;
            cuantos = s->codecpar->nb_coded_side_data;
        }
        QImage im(total, QImage::Format_RGBX8888);
        if (im.isNull())
            throw Error("La foto no cabe en la memoria de este equipo");
        im.fill(Qt::black);
        QColorSpace color;
        if (const auto *icc = av_packet_side_data_get(datos, cuantos, AV_PKT_DATA_ICC_PROFILE))
            color = colorDeIcc(icc->data, icc->size);
        leerImagenes(f.get(), pistas, [&](int pista, const AVFrame *c) {
            if (const auto *icc = av_frame_get_side_data(c, AV_FRAME_DATA_ICC_PROFILE); icc && !color.isValid())
                color = colorDeIcc(icc->data, icc->size);
            auto pintar = [&](int x, int y) {
                const int w = std::min(c->width, total.width() - x), h = std::min(c->height, total.height() - y);
                if (x < 0 || y < 0 || w <= 0 || h <= 0)
                    return;
                const Escala s(sws_getContext(w, h, AVPixelFormat(c->format), w, h, AV_PIX_FMT_RGB0,
                                              SWS_BILINEAR | SWS_ACCURATE_RND | SWS_FULL_CHR_H_INT, nullptr, nullptr, nullptr));
                if (!s)
                    throw Error("Formato no compatible");
                const int matriz = c->colorspace == AVCOL_SPC_UNSPECIFIED ? int(SWS_CS_ITU601) : int(c->colorspace);
                sws_setColorspaceDetails(s.get(), sws_getCoefficients(matriz), c->color_range != AVCOL_RANGE_MPEG,
                                         sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);
                uint8_t *const a[] = {im.scanLine(y) + x * 4};
                const int paso[] = {int(im.bytesPerLine())};
                sws_scale(s.get(), c->data, c->linesize, 0, h, a, paso);
            };
            if (!mosaico) {
                pintar(0, 0);
                return;
            }
            for (unsigned k = 0; k < mosaico->nb_tiles; ++k)
                if (grupo->streams[mosaico->offsets[k].idx]->index == pista)
                    pintar(mosaico->offsets[k].horizontal, mosaico->offsets[k].vertical);
        });
        im = im.copy(visible);
        if (color.isValid())
            im.setColorSpace(color);
        const int giro = giroDe(datos, cuantos);
        return giro ? im.transformed(QTransform().rotate(giro)) : im;
    } catch (const Error &e) {
        if (error)
            *error = QString::fromUtf8(e.what());
        return {};
    }
}

bool esRaw(const QString &ruta)
{
    // Muchos RAW son TIFF por dentro y Qt abriría solo su miniatura: se reconocen por el nombre.
    static const QSet<QString> tipos{"3fr", "arw", "cr2", "cr3", "crw", "dcr", "dng", "erf", "fff", "gpr", "iiq", "k25", "kdc", "mef", "mos",
                                     "mrw", "nef", "nrw", "orf", "pef", "raf", "raw", "rw2", "rwl", "sr2", "srf", "srw", "x3f"};
    return tipos.contains(QFileInfo(ruta).suffix().toLower());
}

static int abrirRaw(LibRaw &r, const QString &ruta)
{
#ifdef Q_OS_WIN
    return r.open_file(reinterpret_cast<const wchar_t *>(ruta.utf16()));
#else
    return r.open_file(QFile::encodeName(ruta).constData());
#endif
}

QSize medirRaw(const QString &ruta)
{
    const auto r = std::make_unique<LibRaw>(); // ocupa cientos de kilobytes: no cabe en la pila de un hilo
    if (abrirRaw(*r, ruta) != LIBRAW_SUCCESS || r->adjust_sizes_info_only() != LIBRAW_SUCCESS)
        return {};
    return {r->imgdata.sizes.iwidth, r->imgdata.sizes.iheight};
}

QImage leerRaw(const QString &ruta, int lado, bool gamaAmplia)
{
    const auto r = std::make_unique<LibRaw>();
    auto &op = r->imgdata.params;
    op.use_camera_wb = 1;
    op.output_color = gamaAmplia ? 7 : 1; // Display P3 o sRGB
    op.output_bps = 8;
    op.gamm[0] = 1 / 2.4;
    op.gamm[1] = 12.92;
    if (abrirRaw(*r, ruta) != LIBRAW_SUCCESS)
        return {};
    op.half_size = std::max(r->imgdata.sizes.width, r->imgdata.sizes.height) / 2 >= lado;
    if (r->unpack() != LIBRAW_SUCCESS || r->dcraw_process() != LIBRAW_SUCCESS)
        return {};
    int error = 0;
    libraw_processed_image_t *im = r->dcraw_make_mem_image(&error);
    QImage s;
    if (im && im->type == LIBRAW_IMAGE_BITMAP && im->colors == 3 && im->bits == 8)
        s = QImage(im->data, im->width, im->height, im->width * 3, QImage::Format_RGB888).copy();
    if (gamaAmplia)
        s.setColorSpace(QColorSpace(QColorSpace::DisplayP3));
    LibRaw::dcraw_clear_mem(im);
    return s;
}

// Busca la fecha en los datos EXIF. Sirve para JPEG, HEIC, PNG, WebP y AVIF: en todos, el bloque
// es un archivo TIFF pequeño, y solo cambia dónde está guardado.
static QDateTime fechaExif(const QByteArray &b)
{
    // Un TIFF, y muchos RAW, son ese bloque desde el primer byte.
    for (qsizetype en = 0; en >= 0; en = b.indexOf("Exif", en + 1)) {
        QByteArrayView t = QByteArrayView(b).sliced(en == 0 && !b.startsWith("Exif") ? 0 : en + 4);
        while (!t.isEmpty() && t.front() == 0) // «Exif» lleva dos ceros detrás en JPEG y HEIC
            t = t.sliced(1);
        const bool chico = t.startsWith("II*");
        if (!chico && !t.startsWith("MM"))
            continue;
        auto n = [&](qsizetype i, int bytes) -> quint32 {
            quint32 v = 0;
            if (i < 0 || i + bytes > t.size())
                return 0;
            for (int k = 0; k < bytes; ++k)
                v |= quint32(uchar(t[i + k])) << 8 * (chico ? k : bytes - 1 - k);
            return v;
        };
        // 0x9003 es cuándo se tomó; 0x0132, cuándo se modificó; 0x8769 lleva al directorio de la cámara.
        auto buscar = [&](quint32 dir, quint32 etiqueta) -> quint32 {
            const quint32 total = n(dir, 2);
            for (quint32 k = 0; k < std::min(total, 512u); ++k)
                if (n(dir + 2 + 12 * qsizetype(k), 2) == etiqueta)
                    return n(dir + 10 + 12 * qsizetype(k), 4);
            return 0;
        };
        const quint32 raiz = n(4, 4), camara = buscar(raiz, 0x8769);
        for (quint32 donde : {camara ? buscar(camara, 0x9003) : 0, buscar(raiz, 0x0132)}) {
            if (!donde || qsizetype(donde) + 19 > t.size())
                continue;
            const auto f = QDateTime::fromString(QString::fromLatin1(t.sliced(donde, 19)), QStringLiteral("yyyy:MM:dd HH:mm:ss"));
            if (f.isValid())
                return f;
        }
    }
    return {};
}

QDateTime fechaDe(const QString &ruta)
{
    QFile f(ruta);
    if (f.open(QIODevice::ReadOnly))
        if (const QDateTime t = fechaExif(f.read(1 << 20)); t.isValid())
            return t;
    // Sin fracciones, para que el valor sea igual al volver a abrir el proyecto.
    QDateTime t = QFileInfo(ruta).lastModified();
    t.setMSecsSinceEpoch(t.toSecsSinceEpoch() * 1000);
    return t;
}

std::optional<Medio> analizarMedio(const QString &ruta, QString *error)
{
    Medio m;
    m.id = nuevoId();
    m.ruta = ruta;
    m.bytes = QFileInfo(ruta).size();
    m.huella = huellaDe(ruta);
    m.fecha = fechaDe(ruta);

    if (esRaw(ruta)) {
        m.tipo = TipoMedio::Imagen;
        m.tamano = medirRaw(ruta);
        if (!m.tamano.isEmpty())
            return m;
        if (error)
            *error = QCoreApplication::translate("Medios", "%1: no se pudo leer esta foto RAW").arg(QFileInfo(ruta).fileName());
        return {};
    }
    QImageReader r(ruta);
    r.setDecideFormatFromContent(true);
    if (r.canRead()) {
        m.tipo = TipoMedio::Imagen;
        m.tamano = r.size();
        if (r.transformation() & QImageIOHandler::TransformationRotate90)
            m.tamano.transpose();
        if (!m.tamano.isEmpty())
            return m;
    }
    if (esHeif(ruta)) {
        QString detalle;
        m.tipo = TipoMedio::Imagen;
        m.tamano = leerHeif(ruta, &detalle).size();
        if (!m.tamano.isEmpty())
            return m;
        if (error)
            *error = QCoreApplication::translate("Medios", "%1: %2").arg(QFileInfo(ruta).fileName(), detalle);
        return {};
    }
    try {
        const Entrada f = abrir(ruta);
        AVStream *v = mejorPista(f.get(), AVMEDIA_TYPE_VIDEO);
        AVStream *a = mejorPista(f.get(), AVMEDIA_TYPE_AUDIO);
        // La carátula de una canción aparece como video de un solo cuadro.
        if (v && (v->disposition & AV_DISPOSITION_ATTACHED_PIC))
            v = nullptr;
        if (!v && !a)
            throw Error("El archivo no tiene imagen ni sonido");
        m.tipo = v ? TipoMedio::Video : TipoMedio::Audio;
        m.tieneAudio = a;
        if (f->duration != AV_NOPTS_VALUE)
            m.duracion = av_rescale(f->duration, baseTiempo, AV_TIME_BASE);
        if (v)
            m.tamano = tamanoVisible(f.get(), v);
        if (m.duracion <= 0 || (v && m.tamano.isEmpty()))
            throw Error("No se pudo conocer la duración del archivo");
        return m;
    } catch (const Error &e) {
        if (error)
            *error = QCoreApplication::translate("Medios", "%1: %2")
                         .arg(QFileInfo(ruta).fileName(), QString::fromUtf8(e.what()));
        return {};
    }
}

// Lee paquetes de una pista y entrega cuadros decodificados, en orden.
struct Fuente {
    Entrada entrada;
    AVStream *pista = nullptr;
    Codec codec;
    Paquete paquete{av_packet_alloc()};
    bool fin = false;

    Fuente(const QString &ruta, AVMediaType tipo, int hilos) : entrada(abrir(ruta))
    {
        pista = mejorPista(entrada.get(), tipo);
        if (!pista)
            throw Error("El archivo no tiene la pista pedida");
        for (unsigned i = 0; i < entrada->nb_streams; ++i)
            if (entrada->streams[i] != pista)
                entrada->streams[i]->discard = AVDISCARD_ALL;
        codec = abrirDecodificador(pista, hilos);
    }

    qint64 origen() const { return pista->start_time == AV_NOPTS_VALUE ? 0 : pista->start_time; }

    void buscar(qint64 pts)
    {
        // Si el archivo no permite buscar, se sigue leyendo desde donde está.
        if (av_seek_frame(entrada.get(), pista->index, pts, AVSEEK_FLAG_BACKWARD) < 0)
            av_seek_frame(entrada.get(), pista->index, origen(), AVSEEK_FLAG_BACKWARD | AVSEEK_FLAG_ANY);
        avcodec_flush_buffers(codec.get());
        fin = false;
    }

    bool siguiente(AVFrame *c)
    {
        while (true) {
            const int r = avcodec_receive_frame(codec.get(), c);
            if (r == 0)
                return true;
            if (r != AVERROR(EAGAIN))
                return false;
            if (fin)
                return false;
            const int l = av_read_frame(entrada.get(), paquete.get());
            if (l < 0) {
                fin = true;
                avcodec_send_packet(codec.get(), nullptr);
                continue;
            }
            // Un paquete dañado se ignora: el siguiente cuadro bueno sigue siendo útil.
            if (paquete->stream_index == pista->index)
                avcodec_send_packet(codec.get(), paquete.get());
            av_packet_unref(paquete.get());
        }
    }
};

// ---------------------------------------------------------------- Video

struct LectorVideo::Interno {
    Fuente f;
    Cuadro actual{av_frame_alloc()}, proximo{av_frame_alloc()};
    bool hayActual = false, hayProximo = false;
    qint64 entregado = AV_NOPTS_VALUE;
    QSize maximoPrevio;
    QImage imagen, siguiente, fundida;
    qint64 ptsSiguiente = AV_NOPTS_VALUE;
    Escala escala;
    int giro = 0;

    Rango rango;
    bool gamaAmplia = false;

    explicit Interno(const QString &ruta) : f(ruta, AVMEDIA_TYPE_VIDEO, 0) { giro = giroDe(f.pista); }

    static qint64 pts(const AVFrame *c)
    {
        return c->best_effort_timestamp != AV_NOPTS_VALUE ? c->best_effort_timestamp : c->pts;
    }

    bool avanzar()
    {
        if (!hayProximo)
            return false;
        av_frame_unref(actual.get());
        av_frame_move_ref(actual.get(), proximo.get());
        hayActual = true;
        hayProximo = f.siguiente(proximo.get());
        return true;
    }

    QImage convertir(const AVFrame *c, QSize maximo)
    {
        QSize visible = tamanoVisible(f.entrada.get(), f.pista);
        QSize destino = visible;
        if (destino.width() > maximo.width() || destino.height() > maximo.height())
            destino = visible.scaled(maximo, Qt::KeepAspectRatio);
        destino = destino.expandedTo({2, 2});
        const QSize crudo = giro % 180 ? destino.transposed() : destino;

        const bool especial = Rango::hace(c);
        escala.reset(sws_getCachedContext(escala.release(), c->width, c->height, AVPixelFormat(c->format),
                                          crudo.width(), crudo.height(), especial ? AV_PIX_FMT_RGBA64LE : AV_PIX_FMT_RGBA, SWS_BICUBIC, nullptr,
                                          nullptr, nullptr));
        if (!escala)
            throw Error("No se pudo convertir el video");
        const int matriz = c->colorspace == AVCOL_SPC_UNSPECIFIED ? (c->height >= 720 ? SWS_CS_ITU709 : SWS_CS_ITU601)
                                                                  : int(c->colorspace);
        const bool completo = c->color_range == AVCOL_RANGE_JPEG;
        sws_setColorspaceDetails(escala.get(), sws_getCoefficients(matriz), completo, sws_getCoefficients(SWS_CS_DEFAULT),
                                 1, 0, 1 << 16, 1 << 16);
        QImage im(crudo, especial ? QImage::Format_RGBA64 : QImage::Format_RGBA8888);
        uint8_t *planos[4] = {im.bits()};
        int pasos[4] = {int(im.bytesPerLine())};
        revisar(sws_scale(escala.get(), c->data, c->linesize, 0, c->height, planos, pasos), "No se pudo convertir el video");
        if (especial)
            im = rango.convertir(c, im, gamaAmplia);
        return giro ? im.transformed(QTransform().rotate(giro)) : im;
    }
};

LectorVideo::LectorVideo(const QString &ruta) : d(std::make_unique<Interno>(ruta)) {}
LectorVideo::~LectorVideo() = default;

void LectorVideo::usarGamaAmplia(bool si)
{
    if (si == d->gamaAmplia)
        return;
    d->gamaAmplia = si;
    d->maximoPrevio = {}; // para que el cuadro actual se convierta otra vez
    d->ptsSiguiente = AV_NOPTS_VALUE;
}

const QImage &LectorVideo::en(qint64 t, QSize maximo, bool *cambio)
{
    const AVRational base{1, int(baseTiempo)};
    const AVRational tb = d->f.pista->time_base;
    // Margen de media milésima: los tiempos del contenedor suelen venir redondeados.
    const qint64 pedido = d->f.origen() + av_rescale_q(t + baseTiempo / 2000, base, tb);
    const qint64 salto = av_rescale_q(baseTiempo, base, tb);

    const bool atras = !d->hayActual || pedido < Interno::pts(d->actual.get());
    const bool lejos = d->hayProximo && pedido > Interno::pts(d->proximo.get()) + salto * 2;
    if (atras || lejos) {
        const bool alInicio = !d->hayActual && pedido <= d->f.origen() + salto;
        if (!alInicio)
            d->f.buscar(pedido);
        d->hayProximo = d->f.siguiente(d->proximo.get());
        if (!d->hayProximo && d->hayActual && atras) { // el archivo no permite retroceder
            d->f.buscar(d->f.origen());
            d->hayProximo = d->f.siguiente(d->proximo.get());
        }
        d->avanzar();
    }
    while (d->hayProximo && Interno::pts(d->proximo.get()) <= pedido)
        d->avanzar();
    if (!d->hayActual)
        throw Error("No se pudo leer el video");

    const qint64 ahora = Interno::pts(d->actual.get());
    *cambio = ahora != d->entregado || maximo != d->maximoPrevio;
    if (*cambio) {
        d->imagen = d->convertir(d->actual.get(), maximo);
        d->entregado = ahora;
        d->maximoPrevio = maximo;
    }
    return d->imagen;
}

const QImage &LectorVideo::entre(qint64 t, QSize maximo, bool *cambio)
{
    en(t, maximo, cambio);
    const AVRational tb = d->f.pista->time_base;
    const qint64 a = Interno::pts(d->actual.get()), b = d->hayProximo ? Interno::pts(d->proximo.get()) : a;
    // Un hueco largo no es movimiento: es una pausa del archivo.
    if (b <= a || double(b - a) * av_q2d(tb) > 0.5)
        return d->imagen;
    const double pide = double(d->f.origen()) + double(t) / double(baseTiempo) / av_q2d(tb);
    const int peso = std::clamp(int(std::lround((pide - double(a)) / double(b - a) * 256)), 0, 256);
    if (peso < 4)
        return d->imagen;
    if (d->ptsSiguiente != b || d->siguiente.size() != d->imagen.size()) {
        d->siguiente = d->convertir(d->proximo.get(), maximo);
        d->ptsSiguiente = b;
    }
    if (d->fundida.size() != d->imagen.size() || !d->fundida.isDetached())
        d->fundida = QImage(d->imagen.size(), QImage::Format_RGBA8888);
    d->fundida.setColorSpace(d->imagen.colorSpace());
    for (int y = 0; y < d->imagen.height(); ++y) {
        const uchar *p = d->imagen.constScanLine(y), *q = d->siguiente.constScanLine(y);
        uchar *s = d->fundida.scanLine(y);
        for (int x = 0; x < d->imagen.width() * 4; ++x)
            s[x] = uchar((p[x] * (256 - peso) + q[x] * peso + 128) >> 8);
    }
    *cambio = true;
    return d->fundida;
}

// ---------------------------------------------------------------- Audio

struct LectorAudio::Interno {
    Fuente f;
    Remuestreo rem;
    Cuadro cuadro{av_frame_alloc()};
    std::vector<float> cola; // estéreo intercalado
    size_t usado = 0;        // muestras ya consumidas de la cola
    qint64 posicion = 0;     // muestra que corresponde al inicio útil de la cola
    bool agotado = false;

    explicit Interno(const QString &ruta) : f(ruta, AVMEDIA_TYPE_AUDIO, 1) {}

    qint64 disponibles() const { return qint64(cola.size() / 2 - usado); }

    void preparar(const AVFrame *c)
    {
        AVChannelLayout estereo = AV_CHANNEL_LAYOUT_STEREO;
        SwrContext *s = nullptr;
        revisar(swr_alloc_set_opts2(&s, &estereo, AV_SAMPLE_FMT_FLT, muestreo, &c->ch_layout,
                                    AVSampleFormat(c->format), c->sample_rate, 0, nullptr),
                "No se pudo convertir el audio");
        rem.reset(s);
        revisar(swr_init(s), "No se pudo convertir el audio");
    }

    void agregar(const AVFrame *c)
    {
        const int entran = c ? c->nb_samples : 0;
        const int caben = swr_get_out_samples(rem.get(), entran);
        if (caben <= 0)
            return;
        const size_t antes = cola.size();
        cola.resize(antes + size_t(caben) * 2);
        uint8_t *destino[] = {reinterpret_cast<uint8_t *>(cola.data() + antes)};
        const int n = swr_convert(rem.get(), destino, caben, c ? const_cast<const uint8_t **>(c->extended_data) : nullptr,
                                  entran);
        cola.resize(antes + size_t(std::max(n, 0)) * 2);
    }

    // Decodifica un cuadro más. Al primero después de buscar le toca fijar la posición.
    bool llenar(bool fijarPosicion)
    {
        if (agotado)
            return false;
        if (!f.siguiente(cuadro.get())) {
            agotado = true;
            if (rem)
                agregar(nullptr);
            return disponibles() > 0;
        }
        if (!rem)
            preparar(cuadro.get());
        if (fijarPosicion && cuadro->best_effort_timestamp != AV_NOPTS_VALUE)
            posicion = av_rescale_q(cuadro->best_effort_timestamp - f.origen(), f.pista->time_base, {1, muestreo});
        agregar(cuadro.get());
        av_frame_unref(cuadro.get());
        return true;
    }

    void mover(qint64 desde)
    {
        cola.clear();
        usado = 0;
        agotado = false;
        rem.reset();
        // Se llega un poco antes: los códecs con pérdida necesitan arrancar antes del punto pedido.
        const qint64 antes = std::max<qint64>(0, desde - muestreo / 5);
        f.buscar(f.origen() + av_rescale_q(antes, {1, muestreo}, f.pista->time_base));
        posicion = 0;
        llenar(true);
    }

    void tirar(qint64 n)
    {
        usado += size_t(n);
        posicion += n;
        if (usado > size_t(muestreo)) {
            cola.erase(cola.begin(), cola.begin() + qsizetype(usado * 2));
            usado = 0;
        }
    }
};

LectorAudio::LectorAudio(const QString &ruta) : d(std::make_unique<Interno>(ruta)) {}
LectorAudio::~LectorAudio() = default;

void LectorAudio::leer(qint64 desde, int n, float *salida)
{
    std::fill_n(salida, size_t(n) * 2, 0.f);
    if (desde < 0) {
        const int vacias = int(std::min<qint64>(n, -desde));
        salida += vacias * 2;
        n -= vacias;
        desde = 0;
    }
    if (n <= 0)
        return;
    if (desde < d->posicion || desde > d->posicion + d->disponibles() + muestreo)
        d->mover(desde);
    while (n > 0) {
        if (d->disponibles() == 0 && !d->llenar(false))
            return;
        if (d->posicion < desde) {
            d->tirar(std::min(desde - d->posicion, d->disponibles()));
            continue;
        }
        if (d->posicion > desde) { // hueco: el audio empieza más tarde
            const int vacias = int(std::min<qint64>(n, d->posicion - desde));
            salida += vacias * 2;
            n -= vacias;
            desde += vacias;
            continue;
        }
        const int k = int(std::min<qint64>(n, d->disponibles()));
        std::copy_n(d->cola.data() + d->usado * 2, size_t(k) * 2, salida);
        d->tirar(k);
        salida += k * 2;
        n -= k;
        desde += k;
    }
}

} // namespace mf
