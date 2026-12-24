// SPDX-License-Identifier: GPL-3.0-or-later
#include "disco.h"
#include "ff.h"
#include "imagendisco.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSaveFile>

#include <algorithm>
#include <array>

namespace mf {

using ff::Error;

namespace {

uint n16(const uchar *p) { return uint(p[0]) << 8 | p[1]; }
quint32 n32(const uchar *p) { return quint32(n16(p)) << 16 | n16(p + 2); }

// Los discos guardan los números con el byte mayor primero.
struct Datos {
    QByteArray b;
    int n() const { return int(b.size()); }
    void crecer(int hasta)
    {
        if (n() < hasta)
            b.append(QByteArray(hasta - n(), '\0'));
    }
    void u8(int i, uint v) { crecer(i + 1), b[i] = char(v); }
    void u16(int i, uint v) { u8(i, v >> 8), u8(i + 1, v); }
    void u32(int i, quint32 v) { u16(i, v >> 16), u16(i + 2, v & 0xffff); }
    void texto(int i, const QByteArray &t) { crecer(i + int(t.size())), b.replace(i, t.size(), t); }
    void m8(uint v) { u8(n(), v); }
    void m16(uint v) { u16(n(), v); }
    void m32(quint32 v) { u32(n(), v); }
    void multiplo(int k) { crecer((n() + k - 1) / k * k); }
    // Reserva un tamaño y lo llena después con lo que se haya agregado.
    int abrir(int bytes) { const int i = n(); crecer(i + bytes); return i; }
    void cerrar(int i, int bytes)
    {
        const quint32 v = quint32(n() - i - bytes);
        bytes == 4 ? u32(i, v) : bytes == 2 ? u16(i, v) : u8(i, v);
    }
};

// Tiempo de una cabecera PES: 33 bits repartidos en 5 bytes.
qint64 tiempoPes(const uchar *p)
{
    return qint64(p[0] >> 1 & 7) << 30 | qint64(p[1]) << 22 | qint64(p[2] >> 1) << 15 | qint64(p[3]) << 7 | p[4] >> 1;
}

// ---------------------------------------------------------------- DVD-Video

constexpr int S = 2048;
constexpr quint32 porVob = 524272; // sectores en cada .VOB, cerca de 1 GB

struct Vobu {
    quint32 sector = 0, ultimo = 0;
    qint64 desde = -1, hasta = 0; // en 90 kHz
    std::vector<quint32> referencias; // dónde termina cada una de sus primeras tres imágenes de referencia
    int celda = 1;
    int audio = -1; // sector relativo del sonido que corresponde a su inicio
};

struct Escaneo {
    std::vector<Vobu> vobus;
    quint32 sectores = 0;
};

Escaneo leerVob(const QString &ruta, int duracionCuadro, const std::function<bool(double)> &avance)
{
    QFile f(ruta);
    if (!f.open(QIODevice::ReadOnly))
        throw Error("No se pudo leer el video del disco");
    Escaneo e;
    const quint32 total = quint32(f.size() / S);
    std::vector<std::pair<qint64, quint32>> sonidos; // tiempo y sector
    quint32 marca = 0xffffffff;
    int tras = 0; // bytes que faltan para conocer el tipo de una imagen
    bool enReferencia = false;
    qint64 ultimoTiempo = 0;
    QByteArray b;
    for (quint32 s = 0; s < total; ++s) {
        if (s % 512 == 0) {
            b = f.read(512 * S);
            if (!avance(double(s) / total))
                throw Error("cancelado");
        }
        const auto *p = reinterpret_cast<const uchar *>(b.constData()) + s % 512 * S;
        if (n32(p) != 0x1ba)
            throw Error("El video del disco salió incompleto");
        int i = 14 + (p[13] & 7);
        if (n32(p + i) == 0x1bb && n32(p + 0x26) == 0x1bf) {
            if (!e.vobus.empty()) {
                Vobu &v = e.vobus.back();
                v.ultimo = s - 1;
                if (enReferencia && v.referencias.size() < 3)
                    v.referencias.push_back(s - 1);
            }
            enReferencia = false;
            marca = 0xffffffff;
            tras = 0;
            e.vobus.emplace_back();
            e.vobus.back().sector = s;
            continue;
        }
        if (e.vobus.empty())
            throw Error("El video del disco no empieza donde debe");
        Vobu &v = e.vobus.back();
        while (i + 9 < S && n32(p + i) >> 8 == 1) {
            const uint id = p[i + 3];
            const int fin = std::min(S, i + 6 + int(n16(p + i + 4)));
            if ((id == 0xe0 || id == 0xbd) && (p[i + 6] & 0xc0) == 0x80) {
                const qint64 t = p[i + 7] & 0x80 ? tiempoPes(p + i + 9) : -1;
                const int datos = i + 9 + p[i + 8];
                if (id == 0xbd) {
                    if (t >= 0)
                        sonidos.emplace_back(t, s);
                } else {
                    if (t >= 0) {
                        ultimoTiempo = std::max(ultimoTiempo, t);
                        if (v.desde < 0)
                            v.desde = t;
                    }
                    // Marcas de imagen: 00 00 01 00, y en el segundo byte siguiente el tipo (1: I, 2: P, 3: B).
                    for (int k = datos; k < fin && v.referencias.size() < 3; ++k) {
                        if (tras && --tras == 0)
                            enReferencia = (p[k] >> 3 & 7) < 3;
                        marca = marca << 8 | p[k];
                        if (marca == 0x100) {
                            if (enReferencia)
                                v.referencias.push_back(s);
                            enReferencia = false;
                            tras = 2;
                        }
                    }
                }
            }
            i = fin;
        }
    }
    e.sectores = total;
    if (e.vobus.empty())
        throw Error("El video del disco salió vacío");
    e.vobus.back().ultimo = total - 1;
    if (enReferencia && e.vobus.back().referencias.size() < 3)
        e.vobus.back().referencias.push_back(total - 1);
    size_t k = 0;
    for (size_t i = 0; i < e.vobus.size(); ++i) {
        Vobu &v = e.vobus[i];
        v.hasta = i + 1 < e.vobus.size() ? e.vobus[i + 1].desde : ultimoTiempo + duracionCuadro;
        while (k + 1 < sonidos.size() && sonidos[k + 1].first <= v.desde)
            ++k;
        if (k < sonidos.size() && sonidos[k].first < v.hasta) {
            const qint64 d = qint64(sonidos[k].second) - v.sector;
            if (std::abs(d) < 0x1fff)
                v.audio = int(d < 0 ? -d | 0x8000 : d);
        }
    }
    return e;
}

// Horas, minutos, segundos y cuadros en decimal codificado; los dos bits altos dicen cuántos cuadros hay por segundo.
quint32 tiempoBcd(qint64 t, bool pal)
{
    const int c = pal ? 25 : 30;
    const qint64 n = t / (pal ? 3600 : 3003);
    auto d = [](qint64 v) { return quint32(v / 10 << 4 | v % 10); };
    return d(n / c / 3600) << 24 | d(n / c / 60 % 60) << 16 | d(n / c % 60) << 8 | d(n % c) | (pal ? 0x40u : 0xc0u);
}

// Llena el sector de navegación que encabeza cada VOBU.
void navegacion(uchar *b, const std::vector<Vobu> &vs, size_t cual, bool pal)
{
    const Vobu &v = vs[cual];
    auto u32 = [b](int i, quint32 x) {
        for (int k = 0; k < 4; ++k)
            b[i + k] = uchar(x >> (24 - 8 * k));
    };
    size_t primera = cual, ultima = cual; // de su celda
    while (primera > 0 && vs[primera - 1].celda == v.celda)
        --primera;
    while (ultima + 1 < vs.size() && vs[ultima + 1].celda == v.celda)
        ++ultima;
    // PCI
    std::fill(b + 0x2d, b + 0x400, uchar(0));
    u32(0x2d, v.sector);
    u32(0x39, quint32(v.desde)), u32(0x3d, quint32(v.hasta));
    const quint32 transcurrido = tiempoBcd(v.desde - vs[primera].desde, pal);
    u32(0x45, transcurrido);
    // DSI
    std::fill(b + 0x407, b + 0x800, uchar(0));
    const uchar *r = b + 4;
    const quint32 scr = quint32((quint64(r[0] >> 3 & 7) << 30) | quint64(r[0] & 3) << 28 | quint64(r[1]) << 20 | quint64(r[2] >> 3) << 15
                                | quint64(r[2] & 3) << 13 | quint64(r[3]) << 5 | r[4] >> 3);
    u32(0x407, scr), u32(0x40b, v.sector), u32(0x40f, v.ultimo - v.sector);
    for (size_t k = 0; k < 3 && !v.referencias.empty(); ++k)
        u32(0x413 + int(k) * 4, v.referencias[std::min(k, v.referencias.size() - 1)] - v.sector);
    b[0x420] = 1; // VOB
    b[0x422] = uchar(v.celda);
    u32(0x423, transcurrido);
    u32(0x433, quint32(vs.front().desde)), u32(0x437, quint32(vs.back().hasta));
    auto salto = [&](size_t a, bool lejos, quint32 nada) {
        const quint32 l = lejos ? 0x40000000u : 0;
        if (a < primera || a > ultima)
            return nada | l;
        return quint32(std::abs(qint64(vs[a].sector) - qint64(v.sector))) | 0x80000000u | l;
    };
    // Para adelantar y regresar: el VOBU que está a tantos medios segundos.
    static constexpr int pasos[19] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 20, 60, 120, 240};
    auto en = [&](qint64 t) -> size_t { // el que contiene ese instante, o uno fuera de la celda
        if (t < vs[primera].desde)
            return SIZE_MAX;
        if (t >= vs[ultima].hasta)
            return vs.size();
        const auto it = std::upper_bound(vs.begin() + qsizetype(primera), vs.begin() + qsizetype(ultima) + 1, t,
                                         [](qint64 x, const Vobu &y) { return x < y.desde; });
        return size_t(it - vs.begin()) - 1;
    };
    size_t adelante = cual, atras = cual;
    for (int j = 0; j < 19; ++j) {
        const size_t a = en(v.desde + pasos[j] * 45000), z = en(v.desde - pasos[j] * 45000);
        u32(0x53d - j * 4, salto(a, j >= 15 && a != SIZE_MAX && a > adelante + 1, 0x3fffffff));
        u32(0x549 + j * 4, salto(z, j >= 15 && z != SIZE_MAX && z + 1 < atras, 0x3fffffff));
        adelante = a, atras = z;
    }
    const size_t previa = cual ? cual - 1 : SIZE_MAX;
    u32(0x4f1, salto(cual + 1, false, 0xbfffffff));
    u32(0x541, salto(cual + 1, false, 0x3fffffff));
    u32(0x545, salto(previa, false, 0x3fffffff));
    u32(0x595, salto(previa, false, 0xbfffffff));
    const int audio = v.audio < 0 ? 0x3fff : v.audio;
    b[0x599] = uchar(audio >> 8), b[0x59a] = uchar(audio);
}

} // namespace

void armarDvd(const QString &vob, QIODevice *iso, const QString &nombre, const std::vector<qint64> &capitulos, bool pal,
              const std::function<bool(double)> &avance)
{
    const int cuadro = pal ? 3600 : 3003, segundo = pal ? 90000 : 90090;
    Escaneo e = leerVob(vob, cuadro, [&](double x) { return avance(x * 0.4); });
    std::vector<Vobu> &vs = e.vobus;
    // Una celda por capítulo. Como un capítulo empieza en un VOBU y caben 99, los muy cortos se juntan.
    std::vector<size_t> celdas{0};
    const qint64 base = vs.front().desde;
    const size_t salta = (capitulos.size() + 98) / 99;
    for (size_t i = salta; i < capitulos.size(); i += salta) {
        const qint64 t = base + capitulos[i] * cuadro - cuadro / 2;
        const size_t v = size_t(std::lower_bound(vs.begin(), vs.end(), t, [](const Vobu &x, qint64 y) { return x.desde < y; }) - vs.begin());
        if (v < vs.size() && v > celdas.back())
            celdas.push_back(v);
    }
    for (size_t c = 0; c < celdas.size(); ++c)
        for (size_t i = celdas[c]; i < (c + 1 < celdas.size() ? celdas[c + 1] : vs.size()); ++i)
            vs[i].celda = int(c) + 1;
    const int n = int(celdas.size());
    const qint64 dura = vs.back().hasta - base;
    auto ultimoDe = [&](int c) { return c + 1 < n ? celdas[size_t(c) + 1] - 1 : vs.size() - 1; };

    // Video MPEG-2 de 720 de ancho en 16:9, y sonido AC-3 estéreo a 48 kHz.
    auto describir = [&](Datos &d, int i) {
        d.u16(i, 0x4000 | (pal ? 0x1000 : 0) | 0xc00);
        d.u8(i + 3, 1);
        d.u8(i + 4, 0), d.u8(i + 5, 1); // AC-3, dos canales
    };

    // ---- Los títulos: VTS_01_0.IFO
    std::vector<Datos> tablas(5);
    {
        Datos &t = tablas[0]; // capítulos
        t.u16(0, 1), t.u32(8, 12);
        for (int c = 0; c < n; ++c)
            t.u16(12 + c * 4, 1), t.u16(14 + c * 4, uint(c) + 1);
        t.u32(4, quint32(t.n()) - 1);
    }
    {
        Datos &t = tablas[1]; // la secuencia de celdas
        t.u16(0, 1), t.u32(8, 0x81000000), t.u32(12, 16);
        const int g = 16;
        t.crecer(g + 0xec);
        t.u8(g + 2, uint(n)), t.u8(g + 3, uint(n));
        t.u32(g + 4, tiempoBcd(dura, pal));
        t.u8(g + 12, 0x80);
        for (int i = 0; i < 16; ++i)
            t.u32(g + 164 + i * 4, 0x108080);
        int i = 0xec;
        t.u16(g + 228, uint(i));
        t.u16(g + i + 2, 1), t.u16(g + i + 6, 15); // al terminar: salir
        t.texto(g + i + 8, QByteArray::fromHex("3001000000000000"));
        i += 16;
        t.u16(g + 230, uint(i));
        for (int c = 0; c < n; ++c)
            t.u8(g + i + c, uint(c) + 1);
        i += n + n % 2;
        t.u16(g + 232, uint(i));
        for (int c = 0; c < n; ++c, i += 24) {
            const Vobu &a = vs[celdas[size_t(c)]], &z = vs[ultimoDe(c)];
            t.u8(g + i, c ? 8 : 2); // seguida de la anterior; la primera empieza el reloj
            t.u32(g + i + 4, tiempoBcd(z.hasta - a.desde, pal));
            t.u32(g + i + 8, a.sector), t.u32(g + i + 16, z.sector), t.u32(g + i + 20, z.ultimo);
        }
        t.u16(g + 234, uint(i));
        for (int c = 0; c < n; ++c, i += 4)
            t.u16(g + i, 1), t.u8(g + i + 3, uint(c) + 1);
        t.u32(4, quint32(t.n()) - 1);
    }
    {
        Datos &t = tablas[2]; // en qué sector va cada tantos segundos
        const qint64 total = (dura - 1) / segundo;
        const int unidad = int(std::max<qint64>(1, (total + 2039) / 2040)), entradas = int(total / unidad);
        t.u16(0, 1), t.u32(8, 12), t.u8(12, uint(unidad)), t.u16(14, uint(entradas));
        size_t v = 0;
        for (int i = 1; i <= entradas; ++i) {
            auto buscar = [&](qint64 k) {
                while (v + 1 < vs.size() && vs[v + 1].desde - base <= k * unidad * segundo)
                    ++v;
                return v;
            };
            const size_t a = buscar(i), despues = [&] { const size_t x = v, y = buscar(i + 1); v = x; return y; }();
            t.u32(12 + i * 4, vs[a].sector | (i == entradas || vs[a].celda != vs[despues].celda ? 0x80000000u : 0));
        }
        t.u32(4, quint32(t.n()) - 1);
    }
    {
        Datos &t = tablas[3]; // dirección de cada celda
        t.u16(0, 1);
        for (int c = 0; c < n; ++c) {
            t.u16(8 + c * 12, 1), t.u8(10 + c * 12, uint(c) + 1);
            t.u32(12 + c * 12, vs[celdas[size_t(c)]].sector), t.u32(16 + c * 12, vs[ultimoDe(c)].ultimo);
        }
        t.u32(4, quint32(t.n()) - 1);
    }
    {
        Datos &t = tablas[4]; // y de cada VOBU
        t.u32(0, quint32(vs.size()) * 4 + 3);
        for (const Vobu &v : vs)
            t.m32(v.sector);
    }
    Datos vts;
    vts.crecer(S);
    vts.texto(0, "DVDVIDEO-VTS");
    vts.u8(33, 0x11), vts.u32(128, 0x7ff);
    describir(vts, 512);
    static constexpr int punteros[5] = {0xc8, 0xcc, 0xd4, 0xe0, 0xe4};
    for (size_t i = 0; i < tablas.size(); ++i) {
        vts.u32(punteros[i], quint32(vts.n() / S));
        vts.b += tablas[i].b;
        vts.multiplo(S);
    }
    // La copia de cada .IFO va en otra parte del disco: a 16 sectores, para que un rayón no se lleve las dos.
    const quint32 largoVts = quint32(vts.n() / S), hastaVob = std::max(largoVts, 16u);
    vts.u32(28, largoVts - 1), vts.u32(0xc4, hastaVob), vts.u32(12, hastaVob + e.sectores + largoVts - 1);

    // ---- El disco: VIDEO_TS.IFO
    Datos vmg;
    vmg.crecer(S);
    vmg.texto(0, "DVDVIDEO-VMG");
    vmg.u8(0x21, 0x11), vmg.u8(0x27, 1), vmg.u8(0x29, 1), vmg.u8(0x2a, 1), vmg.u16(0x3e, 1);
    vmg.texto(0x40, "Maneja-Fotos-MX");
    vmg.u16(0x82, 0x4fb), vmg.u32(0x84, 0x400);
    vmg.u32(0xc4, 1), vmg.u32(0xd0, 2), vmg.u32(0x1c, 2);
    // Lo primero que hace el reproductor: ir al título 1.
    vmg.u8(0x407, pal ? 0x40 : 0xc0), vmg.u16(0x4e4, 0xec), vmg.u16(0x4ec, 1), vmg.u16(0x4f2, 15);
    vmg.texto(0x4f4, QByteArray::fromHex("3002000000010000"));
    constexpr quint32 inicioVts = 32;
    vmg.u32(12, inicioVts - 1);
    vmg.u16(S, 1), vmg.u32(S + 4, 19), vmg.u8(S + 8, 0x3c), vmg.u8(S + 9, 1), vmg.u16(S + 10, uint(n));
    vmg.u8(S + 14, 1), vmg.u8(S + 15, 1), vmg.u32(S + 16, inicioVts);
    vmg.u16(2 * S, 1), vmg.u32(2 * S + 4, 12 + 0x308 - 1), vmg.u32(2 * S + 8, 12), vmg.u32(2 * S + 12, 0x307);
    vmg.texto(2 * S + 12 + 8, vts.b.mid(256, 0x300));
    vmg.multiplo(S);

    auto fijo = [](const QString &nombre, const Datos &d, qint64 separacion = 0) {
        return ArchivoDisco{nombre, d.n(), [b = d.b](QIODevice *s) { s->write(b); }, separacion};
    };
    std::vector<ArchivoDisco> archivos;
    archivos.push_back(fijo(QStringLiteral("VIDEO_TS.IFO"), vmg));
    archivos.push_back(fijo(QStringLiteral("VIDEO_TS.BUP"), vmg, 16 - vmg.n() / S));
    archivos.push_back(fijo(QStringLiteral("VTS_01_0.IFO"), vts, 16 - vmg.n() / S));
    QFile f(vob);
    if (!f.open(QIODevice::ReadOnly))
        throw Error("No se pudo leer el video del disco");
    size_t sigue = 0;
    for (quint32 s = 0, parte = 1; s < e.sectores; s += porVob, ++parte) {
        const quint32 cuantos = std::min(porVob, e.sectores - s);
        archivos.push_back({QStringLiteral("VTS_01_%1.VOB").arg(parte), qint64(cuantos) * S,
                            [&, s, cuantos](QIODevice *salida) {
                                for (quint32 k = 0; k < cuantos; k += 512) {
                                    if (!avance(0.4 + 0.6 * double(s + k) / e.sectores))
                                        throw Error("cancelado");
                                    const quint32 van = std::min(512u, cuantos - k);
                                    QByteArray b = f.read(qint64(van) * S);
                                    if (b.size() != qint64(van) * S)
                                        throw Error("No se pudo leer el video del disco");
                                    for (; sigue < vs.size() && vs[sigue].sector < s + k + van; ++sigue)
                                        navegacion(reinterpret_cast<uchar *>(b.data()) + qint64(vs[sigue].sector - s - k) * S, vs, sigue, pal);
                                    salida->write(b);
                                }
                            },
                            parte == 1 ? hastaVob - largoVts : 0});
    }
    archivos.push_back(fijo(QStringLiteral("VTS_01_0.BUP"), vts));
    if (archivos.size() > 13)
        throw Error("El video no cabe en un DVD");
    escribirImagenDvd(iso, nombre, archivos);
}

// ---------------------------------------------------------------- Blu-ray y AVCHD

namespace {

constexpr int P = 192; // cuatro bytes con la hora de llegada, y un paquete MPEG-TS
constexpr uint pidPmt = 0x100, pidReloj = 0x1001, pidVideo = 0x1011, pidAudio = 0x1100;

struct Entrada {
    qint64 tiempo;
    quint32 paquete;
    quint32 bytes = 0;
};

struct Pista {
    std::vector<Entrada> entradas; // cuadros a los que se puede saltar
    qint64 desde = -1, hasta = 0;
    quint32 paquetes = 0;
};

// Reúne las entradas y, de paso, escribe a qué hora debe llegar cada paquete según el reloj del propio video.
Pista leerM2ts(const QString &ruta, const std::function<bool(double)> &avance)
{
    QFile f(ruta);
    if (!f.open(QIODevice::ReadWrite))
        throw Error("No se pudo leer el video del disco");
    Pista r;
    r.paquetes = quint32(f.size() / P);
    std::vector<std::pair<quint32, qint64>> relojes; // paquete y hora, en 27 MHz
    constexpr quint32 lote = 8192;
    bool abierta = false;
    for (quint32 i = 0; i < r.paquetes; i += lote) {
        if (!avance(0.5 * i / r.paquetes))
            throw Error("cancelado");
        const QByteArray b = f.read(qint64(lote) * P);
        for (quint32 k = 0; k < quint32(b.size() / P); ++k) {
            const auto *p = reinterpret_cast<const uchar *>(b.constData()) + k * P + 4;
            const uint pid = n16(p + 1) & 0x1fff;
            const bool adaptado = p[3] & 0x20 && p[4] > 0;
            if (adaptado && p[5] & 0x10) {
                const qint64 base = qint64(n32(p + 6)) << 1 | p[10] >> 7;
                relojes.emplace_back(i + k, base * 300 + ((p[10] & 1) << 8 | p[11]));
            }
            if (pid != pidVideo)
                continue;
            if (!(p[1] & 0x40)) {
                if (abierta)
                    r.entradas.back().bytes += 184;
                continue;
            }
            const uchar *pes = p + 4 + (p[3] & 0x20 ? p[4] + 1 : 0);
            abierta = false;
            if (!(pes[7] & 0x80))
                continue;
            const qint64 t = tiempoPes(pes + 9);
            r.desde = r.desde < 0 ? t : std::min(r.desde, t);
            r.hasta = std::max(r.hasta, t);
            if (adaptado && p[5] & 0x40) {
                r.entradas.push_back({t, i + k, 184});
                abierta = true;
            }
        }
    }
    if (r.entradas.empty() || relojes.empty())
        throw Error("El video del disco salió incompleto");
    size_t j = 0;
    for (quint32 i = 0; i < r.paquetes; i += lote) {
        if (!avance(0.5 + 0.5 * i / r.paquetes))
            throw Error("cancelado");
        f.seek(qint64(i) * P);
        QByteArray b = f.read(qint64(lote) * P);
        for (quint32 k = 0; k < quint32(b.size() / P); ++k) {
            const quint32 aqui = i + k;
            while (j + 2 < relojes.size() && relojes[j + 1].first <= aqui)
                ++j;
            qint64 t = relojes[j].second;
            if (j + 1 < relojes.size()) {
                const auto [p0, t0] = relojes[j];
                const auto [p1, t1] = relojes[j + 1];
                t = t0 + (t1 - t0) * (qint64(aqui) - p0) / std::max<qint64>(1, p1 - p0);
            }
            const quint32 v = quint32(std::max<qint64>(0, t)) & 0x3fffffff;
            for (int q = 0; q < 4; ++q)
                b[qsizetype(k) * P + q] = char(v >> (24 - 8 * q));
        }
        f.seek(qint64(i) * P);
        if (f.write(b) != b.size())
            throw Error("No se pudo escribir en el lugar elegido");
    }
    return r;
}

} // namespace

void armarBluRay(const QString &m2ts, const QString &carpeta, const std::vector<qint64> &capitulos, int alto, int cuadrosNum,
                 int cuadrosDen, const std::function<bool(double)> &avance)
{
    Pista v = leerM2ts(m2ts, avance);
    const qint64 cuadro = 90000ll * cuadrosDen / cuadrosNum;
    const quint32 inicio = quint32(v.desde / 2), fin = quint32((v.hasta + cuadro) / 2); // en 45 kHz
    const int redondo = (cuadrosNum + cuadrosDen - 1) / cuadrosDen;
    const bool entrelazado = alto == 1080 && redondo > 24;
    const uint formato = (alto == 720 ? 5u : entrelazado ? 4u : 6u) << 4
                         | (redondo == 24 ? (cuadrosDen == 1 ? 2u : 1u) : redondo == 25 ? 3u : redondo == 30 ? 4u : redondo == 50 ? 6u : 7u);
    constexpr uint h264 = 0x1b, ac3 = 0x81, estereo48 = 0x31;

    // ---- Lo que hay en el video y a dónde se puede saltar
    Datos c;
    c.texto(0, "HDMV0200");
    c.crecer(40);
    {
        const int l = c.abrir(4);
        c.m16(0), c.m8(1), c.m8(1), c.m32(0), c.m32(48000000 / 8), c.m32(v.paquetes);
        c.crecer(c.n() + 128);
        const int t = c.abrir(2);
        c.m8(0x80), c.texto(c.n(), "HDMV"), c.crecer(c.n() + 25);
        c.cerrar(t, 2);
        c.cerrar(l, 4);
        c.multiplo(4);
    }
    {
        c.u32(8, quint32(c.n()));
        const int l = c.abrir(4);
        c.m8(0), c.m8(1), c.m32(0), c.m8(1), c.m8(0), c.m16(pidReloj), c.m32(0), c.m32(inicio), c.m32(fin);
        c.cerrar(l, 4);
        c.multiplo(4);
    }
    {
        c.u32(12, quint32(c.n()));
        const int l = c.abrir(4);
        c.m8(0), c.m8(1), c.m32(0), c.m16(pidPmt), c.m8(2), c.m8(0);
        c.m16(pidVideo);
        int s = c.abrir(1);
        c.m8(h264), c.m8(formato), c.m8(0x30), c.crecer(s + 22);
        c.cerrar(s, 1);
        c.m16(pidAudio);
        s = c.abrir(1);
        c.m8(ac3), c.m8(estereo48), c.texto(c.n(), "und"), c.crecer(s + 22);
        c.cerrar(s, 1);
        c.cerrar(l, 4);
        c.multiplo(4);
    }
    {
        c.u32(16, quint32(c.n()));
        const int l = c.abrir(4);
        c.m16(1);
        const int mapa = c.n();
        std::vector<std::array<quint32, 3>> gruesas; // primera fina, tiempo y paquete
        for (size_t i = 0; i < v.entradas.size(); ++i) {
            const Entrada &e = v.entradas[i];
            const quint32 t = quint32(e.tiempo >> 19);
            if (gruesas.empty() || gruesas.back()[1] != t || (v.entradas[i - 1].paquete ^ e.paquete) & 0xfffe0000)
                gruesas.push_back({quint32(i), t, e.paquete});
        }
        c.m8(0), c.m8(1);
        // 10 bits libres, 4 de tipo (1: video), 16 de entradas gruesas y 18 de finas.
        const quint64 bits = quint64(1) << 34 | quint64(gruesas.size()) << 18 | v.entradas.size();
        c.m16(pidVideo), c.m16(uint(bits >> 32)), c.m32(quint32(bits));
        const int donde = c.abrir(4);
        c.u32(donde, quint32(c.n() - mapa));
        const int tabla = c.abrir(4);
        for (const auto &[fina, t, paquete] : gruesas)
            c.m32(fina << 14 | t), c.m32(paquete);
        c.u32(tabla, quint32(c.n() - tabla));
        for (const Entrada &e : v.entradas) {
            static constexpr quint32 topes[] = {131072, 262144, 393216, 589824, 917504, 1310720};
            const quint32 largo = 1 + quint32(std::upper_bound(std::begin(topes), std::end(topes), e.bytes) - std::begin(topes));
            c.m32(largo << 28 | (quint32(e.tiempo >> 9) & 0x7ff) << 17 | (e.paquete & 0x1ffff));
        }
        c.cerrar(l, 4);
        c.multiplo(4);
    }
    c.u32(20, quint32(c.n()));
    c.m32(0);

    // ---- La lista: un video y sus capítulos
    Datos m;
    m.texto(0, "MPLS0200");
    m.crecer(40);
    {
        const int l = m.abrir(4);
        m.m8(0), m.m8(1), m.m16(0), m.m32(0), m.m32(0), m.m16(0x4000);
        m.cerrar(l, 4);
        m.multiplo(2);
    }
    {
        m.u32(8, quint32(m.n()));
        const int l = m.abrir(4);
        m.m16(0), m.m16(1), m.m16(0);
        const int e = m.abrir(2);
        m.texto(m.n(), "00000M2TS"), m.m16(1), m.m8(0), m.m32(inicio), m.m32(fin), m.m32(0), m.m32(0), m.m8(0), m.m8(0), m.m16(0);
        const int s = m.abrir(2);
        m.m16(0), m.m8(1), m.m8(1), m.crecer(m.n() + 10);
        auto pista = [&](uint pid, std::initializer_list<uint> datos) {
            m.m8(9), m.m8(1), m.m16(pid), m.crecer(m.n() + 6);
            m.m8(5);
            for (uint x : datos)
                m.m8(x);
        };
        pista(pidVideo, {h264, formato, 0, 0, 0});
        pista(pidAudio, {ac3, estereo48, 'u', 'n', 'd'});
        m.cerrar(s, 2);
        m.cerrar(e, 2);
        m.cerrar(l, 4);
        m.multiplo(2);
    }
    {
        m.u32(12, quint32(m.n()));
        const int l = m.abrir(4);
        const size_t salta = (capitulos.size() + 998) / 999;
        const int cuantos = m.abrir(2);
        int k = 0;
        for (size_t i = 0; i < capitulos.size(); i += salta, ++k)
            m.m8(0), m.m8(1), m.m16(0), m.m32(quint32((v.desde + capitulos[i] * 90000 * cuadrosDen / cuadrosNum) / 2)), m.m16(0xffff), m.m32(0);
        m.u16(cuantos, uint(k));
        m.cerrar(l, 4);
    }

    // ---- El índice: al poner el disco, y al pedir el menú, se reproduce el pase
    Datos i;
    i.texto(0, "INDX0200");
    i.u32(8, 78);
    i.crecer(40);
    i.m32(34), i.m8(0), i.m8(formato), i.crecer(78);
    {
        const int l = i.abrir(4);
        for (int k = 0; k < 2; ++k)
            i.m32(0x40000000), i.m16(0x4000), i.m16(1), i.m32(0); // el objeto 1
        i.m16(1);
        i.m32(0x40000000), i.m16(0), i.m16(0), i.m32(0); // el título 1 es el objeto 0
        i.cerrar(l, 4);
    }
    Datos o;
    o.texto(0, "MOBJ0200");
    o.crecer(40);
    {
        const int l = o.abrir(4);
        o.m32(0), o.m16(2);
        o.m16(0x8000), o.m16(2);
        o.texto(o.n(), QByteArray::fromHex("228000000000000000000000")); // reproducir la lista 0
        o.texto(o.n(), QByteArray::fromHex("000200000000000000000000")); // y terminar
        o.m16(0x8000), o.m16(1);
        o.texto(o.n(), QByteArray::fromHex("218100000000000100000000")); // ir al título 1
        o.cerrar(l, 4);
    }

    QDir d(carpeta);
    for (const char *x : {"CERTIFICATE/BACKUP", "BDMV/AUXDATA", "BDMV/BDJO", "BDMV/JAR", "BDMV/META", "BDMV/STREAM", "BDMV/PLAYLIST", "BDMV/CLIPINF",
                          "BDMV/BACKUP/PLAYLIST", "BDMV/BACKUP/CLIPINF", "BDMV/BACKUP/BDJO", "BDMV/BACKUP/JAR"})
        if (!d.mkpath(QLatin1String(x)))
            throw Error("No se pudo crear la carpeta del disco");
    for (const char *donde : {"BDMV/", "BDMV/BACKUP/"})
        for (const auto &[nombre, datos] : {std::pair("index.bdmv", &i), std::pair("MovieObject.bdmv", &o), std::pair("PLAYLIST/00000.mpls", &m),
                                            std::pair("CLIPINF/00000.clpi", &c)}) {
            QSaveFile f(d.filePath(QLatin1String(donde) + QLatin1String(nombre)));
            if (!f.open(QIODevice::WriteOnly) || f.write(datos->b) != datos->n() || !f.commit())
                throw Error("No se pudo escribir en el lugar elegido");
        }
    const QString destino = d.filePath(QStringLiteral("BDMV/STREAM/00000.m2ts"));
    if (QFile::exists(destino))
        QFile::remove(destino);
    if (!QFile::rename(m2ts, destino))
        throw Error("No se pudo escribir en el lugar elegido");
}

} // namespace mf
