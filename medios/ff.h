// SPDX-License-Identifier: GPL-3.0-or-later
// Envolturas mínimas de FFmpeg: propiedad automática y errores legibles.
#pragma once

#include <QString>

#include <memory>
#include <stdexcept>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace mf::ff {

struct Libera {
    void operator()(AVFrame *p) const { av_frame_free(&p); }
    void operator()(AVPacket *p) const { av_packet_free(&p); }
    void operator()(AVCodecContext *p) const { avcodec_free_context(&p); }
    void operator()(SwsContext *p) const { sws_freeContext(p); }
    void operator()(SwrContext *p) const { swr_free(&p); }
};
struct CierraEntrada {
    void operator()(AVFormatContext *p) const { avformat_close_input(&p); }
};

using Cuadro = std::unique_ptr<AVFrame, Libera>;
using Paquete = std::unique_ptr<AVPacket, Libera>;
using Codec = std::unique_ptr<AVCodecContext, Libera>;
using Escala = std::unique_ptr<SwsContext, Libera>;
using Remuestreo = std::unique_ptr<SwrContext, Libera>;
using Entrada = std::unique_ptr<AVFormatContext, CierraEntrada>;

struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

inline int revisar(int r, const char *que)
{
    if (r < 0) {
        char b[AV_ERROR_MAX_STRING_SIZE] = {};
        av_strerror(r, b, sizeof b);
        throw Error(std::string(que) + ": " + b);
    }
    return r;
}

Entrada abrir(const QString &ruta);
Codec abrirDecodificador(AVStream *s, int hilos);

} // namespace mf::ff
