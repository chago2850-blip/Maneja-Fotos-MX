// SPDX-License-Identifier: GPL-3.0-or-later
#include "codificador.h"
#include "ff.h"
#include "lectores.h"

#include <QFile>
#include <QPoint>

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <thread>
#include <vector>

namespace mf {

using namespace ff;

struct Codificador::Interno {
    QString ruta, temporal;
    AVFormatContext *f = nullptr;
    Codec cv, ca;
    AVStream *sv = nullptr, *sa = nullptr;
    Cuadro qv{av_frame_alloc()}, qa{av_frame_alloc()};
    Paquete paquete{av_packet_alloc()};
    Escala escala;
    std::vector<float> resto; // audio que aún no completa un cuadro AAC
    qint64 nv = 0, na = 0;
    bool terminado = false, mp4 = true;
    std::vector<qint64> cortes;
    int altoEntrada = 0;
    QPoint esquina; // del video dentro del cuadro de un disco
    // La cabecera se escribe al llegar el primer cuadro de video codificado; el audio espera.
    bool conCabecera = false;
    std::vector<Paquete> enEspera;

    ~Interno()
    {
        if (f) {
            avio_closep(&f->pb);
            avformat_free_context(f);
        }
        if (!terminado && !temporal.isEmpty())
            QFile::remove(temporal);
    }

    bool abrirVideo(const char *nombre, const AjustesVideo &a)
    {
        const AVCodec *c = avcodec_find_encoder_by_name(nombre);
        if (!c)
            return false;
        cv.reset(avcodec_alloc_context3(c));
        const QSize cuadro = a.disco == Disco::Ninguno ? a.tamano : a.cuadro;
        cv->width = cuadro.width();
        cv->height = cuadro.height();
        cv->time_base = {a.cuadrosDen, a.cuadrosNum};
        cv->framerate = {a.cuadrosNum, a.cuadrosDen};
        cv->gop_size = std::max(1, a.cuadrosNum * 2 / a.cuadrosDen);
        cv->pix_fmt = AV_PIX_FMT_YUV420P;
        cv->color_range = AVCOL_RANGE_MPEG;
        cv->colorspace = AVCOL_SPC_BT709;
        cv->color_primaries = a.gamaAmplia ? AVCOL_PRI_SMPTE432 : AVCOL_PRI_BT709;
        cv->color_trc = AVCOL_TRC_BT709;
        const bool x264 = qstrcmp(nombre, "libx264") == 0, svt = qstrcmp(nombre, "libsvtav1") == 0;
        // Para dar la cabecera antes de tiempo, FFmpeg manda un cuadro de prueba al codificador del teléfono y lo vacía;
        // después de eso los primeros segundos salen sin cuadro clave y no se pueden ver.
        if (qstrcmp(nombre, "h264_mediacodec") != 0 && f->oformat->flags & AVFMT_GLOBALHEADER)
            cv->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        AVDictionary *op = nullptr;
        if (a.disco == Disco::Dvd) {
            const bool pal = cv->height == 576;
            cv->gop_size = pal ? 12 : 15;
            cv->max_b_frames = 2;
            // Cada grupo se entiende solo: así se puede saltar a cualquiera.
            cv->flags |= AV_CODEC_FLAG_CLOSED_GOP | AV_CODEC_FLAG_INTERLACED_DCT;
            av_dict_set(&op, "sc_threshold", "1000000000", 0);
            cv->sample_aspect_ratio = pal ? AVRational{64, 45} : AVRational{32, 27};
            cv->colorspace = pal ? AVCOL_SPC_BT470BG : AVCOL_SPC_SMPTE170M;
            // Un disco de una capa: 4.7 GB, menos el sonido y lo que ocupa el empaque.
            constexpr double cabe = 4.7e9 * 0.94 * 8;
            cv->bit_rate = int64_t(std::min(7.5e6, cabe / std::max(1.0, a.segundos) - 224000));
            if (cv->bit_rate < 1500000)
                throw Error("El pase dura demasiado para un DVD");
            cv->rc_max_rate = 8500000;
            cv->rc_buffer_size = 1835008;
        } else if (a.disco == Disco::BluRay) {
            const bool entrelazado = cv->height == 1080 && a.cuadrosNum / a.cuadrosDen >= 25;
            cv->gop_size = (a.cuadrosNum + a.cuadrosDen - 1) / a.cuadrosDen;
            av_dict_set_int(&op, "crf", a.calidad, 0);
            av_dict_set(&op, "preset", a.velocidad.toLatin1().constData(), 0);
            // Los límites de AVCHD, que también cumplen los de Blu-ray. A 25 y 30 cuadros solo se acepta 1080 marcado como entrelazado.
            const QByteArray x = QByteArray("bluray-compat=1:level=4.1:slices=4:open-gop=0:bframes=3:ref=4:aud=1:pic-struct=1:nal-hrd=vbr:"
                                            "vbv-maxrate=22000:vbv-bufsize=22000") + (entrelazado ? ":fake-interlaced=1" : "");
            av_dict_set(&op, "x264-params", x.constData(), 0);
            av_dict_set(&op, "forced-idr", "1", 0);
        } else if (x264) {
            av_dict_set_int(&op, "crf", a.calidad, 0);
            av_dict_set(&op, "preset", a.velocidad.toLatin1().constData(), 0);
        } else if (svt) {
            // Su escala llega a 63: cada punto de x264 equivale a cerca de uno y un tercio. Con 10 bits los degradados no se marcan.
            cv->pix_fmt = AV_PIX_FMT_YUV420P10LE;
            av_dict_set_int(&op, "crf", std::clamp(30 + (a.calidad - 20) * 4 / 3, 1, 63), 0);
            av_dict_set(&op, "preset", a.velocidad == u"medium" ? "7" : "10", 0);
        } else {
            // Los codificadores del equipo no comparten una escala de calidad, pero todos aceptan una tasa de bits.
            const double pixeles = double(cv->width) * cv->height * a.cuadrosNum / a.cuadrosDen;
            cv->bit_rate = int64_t(pixeles * 0.16 * std::pow(2.0, (20 - a.calidad) / 6.0));
            cv->rc_max_rate = cv->bit_rate * 2;
            cv->rc_buffer_size = int(std::min<int64_t>(cv->bit_rate * 2, INT_MAX));
            cv->pix_fmt = AV_PIX_FMT_NV12;
            if (qstrcmp(nombre, "h264_nvenc") == 0) {
                av_dict_set(&op, "preset", "p6", 0);
                av_dict_set(&op, "rc", "vbr", 0);
            } else if (qstrcmp(nombre, "h264_mf") == 0) {
                av_dict_set(&op, "hw_encoding", "1", 0); // sin tarjeta es mejor x264
                av_dict_set(&op, "rate_control", "pc_vbr", 0);
            }
        }
        const int r = avcodec_open2(cv.get(), c, &op);
        av_dict_free(&op);
        if (r < 0)
            cv.reset();
        return r >= 0;
    }

    // Escribe los paquetes que ya estén listos. Devuelve verdadero cuando el codificador terminó.
    bool recibir(AVCodecContext *c, AVStream *s)
    {
        while (true) {
            const int r = avcodec_receive_packet(c, paquete.get());
            if (r == AVERROR(EAGAIN) || r == AVERROR_EOF)
                return r == AVERROR_EOF;
            revisar(r, "No se pudo codificar");
            paquete->stream_index = s->index;
            paquete->time_base = c->time_base;
            if (!conCabecera && s == sv) {
                if (mp4 && !s->codecpar->extradata_size)
                    tomarParametros();
                escribirCabecera();
            }
            if (conCabecera) {
                escribir(paquete.get());
            } else {
                enEspera.emplace_back(av_packet_alloc());
                av_packet_move_ref(enEspera.back().get(), paquete.get());
            }
        }
    }

    void escribir(AVPacket *p)
    {
        av_packet_rescale_ts(p, p->time_base, f->streams[p->stream_index]->time_base);
        revisar(av_interleaved_write_frame(f, p), "No se pudo escribir el video");
    }

    void escribirCabecera()
    {
        AVDictionary *op = nullptr;
        if (mp4)
            av_dict_set(&op, "movflags", "+faststart", 0);
        else if (qstrcmp(f->oformat->name, "dvd") == 0)
            av_dict_set(&op, "muxrate", "10080000", 0);
        else
            av_dict_set(&op, "mpegts_m2ts_mode", "1", 0);
        const int r = avformat_write_header(f, &op);
        av_dict_free(&op);
        revisar(r, "No se pudo crear el video");
        conCabecera = true;
        for (const Paquete &p : enEspera)
            escribir(p.get());
        enEspera.clear();
    }

    // Copia los bloques SPS y PPS que vienen al principio del primer cuadro a la descripción del video.
    void tomarParametros()
    {
        const uint8_t *d = paquete->data, *fin = d + paquete->size;
        auto marca = [fin](const uint8_t *p) {
            while (p + 3 <= fin && !(p[0] == 0 && p[1] == 0 && p[2] == 1))
                ++p;
            return p + 3 <= fin ? p : fin;
        };
        std::vector<uint8_t> x;
        for (const uint8_t *p = marca(d); p < fin;) {
            const uint8_t *otra = marca(p + 3);
            if (const int tipo = p + 3 < fin ? p[3] & 31 : 0; tipo == 7 || tipo == 8) {
                x.push_back(0);
                x.insert(x.end(), p, otra);
            }
            p = otra;
        }
        if (x.empty())
            throw Error("El codificador no describió el video");
        auto *e = static_cast<uint8_t *>(av_mallocz(x.size() + AV_INPUT_BUFFER_PADDING_SIZE));
        std::copy(x.begin(), x.end(), e);
        sv->codecpar->extradata = e;
        sv->codecpar->extradata_size = int(x.size());
    }

    // El codificador del teléfono trabaja por su cuenta y puede pedir que se espere, al recibir y al terminar.
    void enviar(AVCodecContext *c, AVStream *s, AVFrame *cuadro)
    {
        const auto limite = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        auto esperar = [&] {
            if (std::chrono::steady_clock::now() > limite)
                throw Error("El codificador dejó de responder");
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        };
        int r;
        while ((r = avcodec_send_frame(c, cuadro)) == AVERROR(EAGAIN)) {
            recibir(c, s);
            esperar();
        }
        revisar(r, "No se pudo codificar");
        while (!recibir(c, s) && !cuadro)
            esperar();
    }

    void cuadroAudio(const float *estereo, int n)
    {
        revisar(av_frame_make_writable(qa.get()), "Sin memoria");
        auto *i = reinterpret_cast<float *>(qa->data[0]);
        auto *d = reinterpret_cast<float *>(qa->data[1]);
        for (int k = 0; k < n; ++k) {
            i[k] = estereo[k * 2];
            d[k] = estereo[k * 2 + 1];
        }
        qa->nb_samples = n;
        qa->pts = na;
        na += n;
        enviar(ca.get(), sa, qa.get());
    }
};

Codificador::Codificador(const QString &ruta, const AjustesVideo &a) : d(std::make_unique<Interno>())
{
    if (a.tamano.width() % 2 || a.tamano.height() % 2)
        throw Error("El ancho y el alto del video deben ser pares");
    d->ruta = ruta;
    d->temporal = ruta + QStringLiteral(".parcial");
    revisar(avformat_alloc_output_context2(&d->f, nullptr, a.disco == Disco::Dvd ? "dvd" : a.disco == Disco::BluRay ? "mpegts" : "mp4", d->temporal.toUtf8().constData()),
            "No se pudo crear el video");
    d->mp4 = a.disco == Disco::Ninguno;
    d->cortes = a.cortes;
    d->altoEntrada = a.tamano.height();
    if (!d->mp4)
        d->f->max_delay = 700000;

    static const char *const delEquipo[] = {"h264_mediacodec", "h264_videotoolbox", "h264_nvenc", "h264_mf"};
    if (a.disco != Disco::Ninguno) {
        if (!d->abrirVideo(a.disco == Disco::Dvd ? "mpeg2video" : "libx264", a))
            throw Error("No se pudo preparar el video del disco");
    } else if (a.av1) {
        if (!d->abrirVideo("libsvtav1", a))
            throw Error("AV1 no acepta este tamaño de video");
    } else if (!(a.preferirEquipo && std::any_of(std::begin(delEquipo), std::end(delEquipo), [&](auto n) { return d->abrirVideo(n, a); }))
        && !d->abrirVideo("libx264", a))
        throw Error("No hay un codificador H.264 que acepte este tamaño");
    d->sv = avformat_new_stream(d->f, nullptr);
    d->sv->time_base = d->cv->time_base;
    d->sv->avg_frame_rate = d->cv->framerate;
    d->sv->sample_aspect_ratio = d->cv->sample_aspect_ratio;
    revisar(avcodec_parameters_from_context(d->sv->codecpar, d->cv.get()), "No se pudo crear el video");

    const AVCodec *aac = avcodec_find_encoder_by_name(d->mp4 ? "aac" : "ac3");
    d->ca.reset(avcodec_alloc_context3(aac));
    d->ca->sample_fmt = AV_SAMPLE_FMT_FLTP;
    d->ca->sample_rate = muestreo;
    d->ca->ch_layout = AV_CHANNEL_LAYOUT_STEREO;
    d->ca->bit_rate = d->mp4 ? 256000 : a.disco == Disco::Dvd ? 224000 : 384000;
    d->ca->time_base = {1, muestreo};
    if (d->f->oformat->flags & AVFMT_GLOBALHEADER)
        d->ca->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    revisar(avcodec_open2(d->ca.get(), aac, nullptr), "No se pudo crear el audio");
    d->sa = avformat_new_stream(d->f, nullptr);
    d->sa->time_base = d->ca->time_base;
    revisar(avcodec_parameters_from_context(d->sa->codecpar, d->ca.get()), "No se pudo crear el audio");

    d->qv->format = d->cv->pix_fmt;
    d->qv->width = d->cv->width;
    d->qv->height = d->cv->height;
    d->qv->color_range = AVCOL_RANGE_MPEG;
    d->qv->colorspace = d->cv->colorspace;
    d->qv->sample_aspect_ratio = d->cv->sample_aspect_ratio;
    revisar(av_frame_get_buffer(d->qv.get(), 0), "Sin memoria");
    d->qa->format = AV_SAMPLE_FMT_FLTP;
    d->qa->ch_layout = AV_CHANNEL_LAYOUT_STEREO;
    d->qa->sample_rate = muestreo;
    d->qa->nb_samples = d->ca->frame_size;
    revisar(av_frame_get_buffer(d->qa.get(), 0), "Sin memoria");

    QSize dentro(d->cv->width, d->cv->height);
    if (!d->mp4) {
        const double forma = double(a.tamano.width()) / a.tamano.height() / (16.0 / 9);
        dentro = {int(dentro.width() * std::min(1.0, forma)) / 4 * 4, int(dentro.height() * std::min(1.0, 1 / forma)) / 4 * 4};
        d->esquina = {(d->cv->width - dentro.width()) / 4 * 2, (d->cv->height - dentro.height()) / 4 * 2};
        const ptrdiff_t pasos[4] = {d->qv->linesize[0], d->qv->linesize[1], d->qv->linesize[2], 0};
        av_image_fill_black(d->qv->data, pasos, d->cv->pix_fmt, AVCOL_RANGE_MPEG, d->cv->width, d->cv->height);
    }
    d->escala.reset(sws_getContext(a.tamano.width(), a.tamano.height(), AV_PIX_FMT_RGBA, dentro.width(), dentro.height(),
                                   d->cv->pix_fmt, (d->mp4 ? SWS_BILINEAR : SWS_AREA) | SWS_ACCURATE_RND | SWS_FULL_CHR_H_INP, nullptr,
                                   nullptr, nullptr));
    if (!d->escala)
        throw Error("No se pudo preparar el color del video");
    sws_setColorspaceDetails(d->escala.get(), sws_getCoefficients(SWS_CS_DEFAULT), 1,
                             sws_getCoefficients(a.disco == Disco::Dvd ? SWS_CS_ITU601 : SWS_CS_ITU709),
                             0, 0, 1 << 16, 1 << 16);

    revisar(avio_open(&d->f->pb, d->temporal.toUtf8().constData(), AVIO_FLAG_WRITE), "No se pudo crear el archivo");
}

Codificador::~Codificador() = default;

QString Codificador::nombreCodificador() const { return QString::fromLatin1(d->cv->codec->name); }

void Codificador::video(const uchar *rgba, int paso, bool invertido)
{
    revisar(av_frame_make_writable(d->qv.get()), "Sin memoria");
    const uint8_t *planos[4] = {invertido ? rgba + qsizetype(paso) * (d->altoEntrada - 1) : rgba};
    const int pasos[4] = {invertido ? -paso : paso};
    uint8_t *destino[4] = {d->qv->data[0], d->qv->data[1], d->qv->data[2]};
    if (!d->esquina.isNull())
        for (int i = 0; i < 3; ++i)
            destino[i] += d->esquina.y() / (i ? 2 : 1) * d->qv->linesize[i] + d->esquina.x() / (i ? 2 : 1);
    revisar(sws_scale(d->escala.get(), planos, pasos, 0, d->altoEntrada, destino, d->qv->linesize), "No se pudo convertir el color");
    d->qv->pict_type = std::binary_search(d->cortes.begin(), d->cortes.end(), d->nv) ? AV_PICTURE_TYPE_I : AV_PICTURE_TYPE_NONE;
    d->qv->pts = d->nv++;
    d->enviar(d->cv.get(), d->sv, d->qv.get());
}

void Codificador::audio(const float *estereo, int n)
{
    d->resto.insert(d->resto.end(), estereo, estereo + size_t(n) * 2);
    const size_t trozo = size_t(d->ca->frame_size) * 2;
    size_t i = 0;
    for (; i + trozo <= d->resto.size(); i += trozo)
        d->cuadroAudio(d->resto.data() + i, d->ca->frame_size);
    d->resto.erase(d->resto.begin(), d->resto.begin() + qsizetype(i));
}

void Codificador::terminar()
{
    if (!d->resto.empty())
        d->cuadroAudio(d->resto.data(), int(d->resto.size() / 2));
    d->enviar(d->cv.get(), d->sv, nullptr);
    d->enviar(d->ca.get(), d->sa, nullptr);
    revisar(av_write_trailer(d->f), "No se pudo terminar el video");
    revisar(avio_closep(&d->f->pb), "No se pudo terminar el video");
    if (QFile::exists(d->ruta))
        QFile::remove(d->ruta);
    if (!QFile::rename(d->temporal, d->ruta))
        throw Error("No se pudo poner el nombre final al video");
    d->terminado = true;
}

} // namespace mf
