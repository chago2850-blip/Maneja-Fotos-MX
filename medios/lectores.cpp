// SPDX-License-Identifier: GPL-3.0-or-later
#include "lectores.h"
#include "ff.h"
#include "nucleo/archivo.h"

#include <QColorSpace>
#include <QCoreApplication>
#include <QFileInfo>
#include <QImageReader>

#include <algorithm>
#include <cmath>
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
static int giroDe(const AVStream *s)
{
    const AVPacketSideData *l = av_packet_side_data_get(s->codecpar->coded_side_data, s->codecpar->nb_coded_side_data,
                                                        AV_PKT_DATA_DISPLAYMATRIX);
    if (!l || l->size < 9 * sizeof(int32_t))
        return 0;
    const double g = av_display_rotation_get(reinterpret_cast<const int32_t *>(l->data));
    return std::isnan(g) ? 0 : ((int(std::lround(-g / 90)) % 4) + 4) % 4 * 90;
}

static QSize tamanoVisible(AVFormatContext *f, AVStream *s)
{
    const AVRational p = av_guess_sample_aspect_ratio(f, s, nullptr);
    QSize t(s->codecpar->width, s->codecpar->height);
    if (p.num > 0 && p.den > 0)
        t.setWidth(int(av_rescale(t.width(), p.num, p.den)));
    return giroDe(s) % 180 ? t.transposed() : t;
}

std::optional<Medio> analizarMedio(const QString &ruta, QString *error)
{
    Medio m;
    m.id = nuevoId();
    m.ruta = ruta;
    m.bytes = QFileInfo(ruta).size();
    m.huella = huellaDe(ruta);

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
    QImage imagen;
    Escala escala;
    int giro = 0;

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

    void convertir(QSize maximo)
    {
        const AVFrame *c = actual.get();
        QSize visible = tamanoVisible(f.entrada.get(), f.pista);
        QSize destino = visible;
        if (destino.width() > maximo.width() || destino.height() > maximo.height())
            destino = visible.scaled(maximo, Qt::KeepAspectRatio);
        destino = destino.expandedTo({2, 2});
        const QSize crudo = giro % 180 ? destino.transposed() : destino;

        escala.reset(sws_getCachedContext(escala.release(), c->width, c->height, AVPixelFormat(c->format),
                                          crudo.width(), crudo.height(), AV_PIX_FMT_RGBA, SWS_BICUBIC, nullptr,
                                          nullptr, nullptr));
        if (!escala)
            throw Error("No se pudo convertir el video");
        const int matriz = c->colorspace == AVCOL_SPC_UNSPECIFIED ? (c->height >= 720 ? SWS_CS_ITU709 : SWS_CS_ITU601)
                                                                  : int(c->colorspace);
        const bool completo = c->color_range == AVCOL_RANGE_JPEG;
        sws_setColorspaceDetails(escala.get(), sws_getCoefficients(matriz), completo, sws_getCoefficients(SWS_CS_DEFAULT),
                                 1, 0, 1 << 16, 1 << 16);
        QImage im(crudo, QImage::Format_RGBA8888);
        uint8_t *planos[4] = {im.bits()};
        int pasos[4] = {int(im.bytesPerLine())};
        revisar(sws_scale(escala.get(), c->data, c->linesize, 0, c->height, planos, pasos), "No se pudo convertir el video");
        imagen = giro ? im.transformed(QTransform().rotate(giro)) : im;
    }
};

LectorVideo::LectorVideo(const QString &ruta) : d(std::make_unique<Interno>(ruta)) {}
LectorVideo::~LectorVideo() = default;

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
        d->convertir(maximo);
        d->entregado = ahora;
        d->maximoPrevio = maximo;
    }
    return d->imagen;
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
