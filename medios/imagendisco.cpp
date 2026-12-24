// SPDX-License-Identifier: GPL-3.0-or-later
// UDF 1.02 según ECMA-167 y la especificación de OSTA; ISO 9660 según ECMA-119.
#include "imagendisco.h"
#include "ff.h"

#include <QDateTime>

#include <algorithm>

namespace mf {

namespace {

constexpr int S = 2048;
constexpr quint32 lugarParticion = 257;

struct Bloque {
    QByteArray b = QByteArray(S, '\0');
    void u8(int i, uint v) { b[i] = char(v); }
    void u16(int i, uint v) { u8(i, v), u8(i + 1, v >> 8); }
    void u32(int i, quint32 v) { u16(i, v & 0xffff), u16(i + 2, v >> 16); }
    void u64(int i, quint64 v) { u32(i, quint32(v)), u32(i + 4, quint32(v >> 32)); }
    void m16(int i, uint v) { u8(i, v >> 8), u8(i + 1, v); }
    void m32(int i, quint32 v) { m16(i, v >> 16), m16(i + 2, v & 0xffff); }
    // ISO 9660 repite los números en los dos órdenes.
    void dos16(int i, uint v) { u16(i, v), m16(i + 2, v); }
    void dos32(int i, quint32 v) { u32(i, v), m32(i + 4, v); }
    void texto(int i, const QByteArray &t) { b.replace(i, t.size(), t); }
    void relleno(int i, const QByteArray &t, int n) { texto(i, t.left(n).leftJustified(n, ' ')); }

    void identidad(int i, const char *quien, uint revision = 0)
    {
        texto(i + 1, quien);
        if (revision)
            u16(i + 24, revision);
    }
    void letras(int i) { texto(i + 1, "OSTA Compressed Unicode"); }
    void cadena(int i, int n, const QByteArray &t)
    {
        u8(i, 8);
        texto(i + 1, t.left(n - 2));
        u8(i + n - 1, uint(std::min<qsizetype>(t.size(), n - 2) + 1));
    }
    void fecha(int i, const QDateTime &f)
    {
        u16(i, 0x1000); // hora universal
        u16(i + 2, uint(f.date().year()));
        u8(i + 4, uint(f.date().month())), u8(i + 5, uint(f.date().day()));
        u8(i + 6, uint(f.time().hour())), u8(i + 7, uint(f.time().minute())), u8(i + 8, uint(f.time().second()));
    }
    void largo(int i, quint32 bytes, quint32 bloque) { u32(i, bytes), u32(i + 4, bloque); }
    // La etiqueta va al final, porque lleva la suma de todo lo demás.
    void etiqueta(uint tipo, quint32 lugar, int en = 0, int n = 512)
    {
        uint crc = 0;
        for (int k = en + 16; k < en + n; ++k) {
            crc ^= uint(uchar(b[k])) << 8;
            for (int j = 0; j < 8; ++j)
                crc = crc & 0x8000 ? (crc << 1 ^ 0x1021) & 0xffff : crc << 1;
        }
        u16(en, tipo), u16(en + 2, 2), u16(en + 6, 1), u16(en + 8, crc), u16(en + 10, uint(n - 16)), u32(en + 12, lugar);
        uint suma = 0;
        for (int k = 0; k < 16; ++k)
            if (k != 4)
                suma += uchar(b[en + k]);
        u8(en + 4, suma);
    }
};

// Lleva la cuenta de lo escrito: un destino de Android no sabe en qué lugar va.
class Contador : public QIODevice {
public:
    explicit Contador(QIODevice *d) : m_d(d) { open(QIODevice::WriteOnly | QIODevice::Unbuffered); }

protected:
    qint64 readData(char *, qint64) override { return -1; }
    qint64 writeData(const char *b, qint64 n) override { return m_d->write(b, n); }

private:
    QIODevice *m_d;
};

quint32 sectores(qint64 bytes) { return quint32((bytes + S - 1) / S); }

} // namespace

void escribirImagenDvd(QIODevice *destino, const QString &volumen, const std::vector<ArchivoDisco> &archivos)
{
    Contador cuenta(destino);
    QIODevice *salida = &cuenta;
    const QDateTime ahora = QDateTime::currentDateTimeUtc();
    // El nombre del disco: solo mayúsculas, números y guion bajo.
    QByteArray nombre;
    for (const QChar c : volumen.normalized(QString::NormalizationForm_D).toUpper())
        if (c.unicode() < 128 && (c.isLetterOrNumber() || c == u' ' || c == u'_' || c == u'-'))
            nombre.append(c.isLetterOrNumber() ? c.toLatin1() : '_');
    nombre = nombre.left(30);
    if (nombre.isEmpty())
        nombre = "PASE";
    constexpr const char *quien = "*Maneja-Fotos-MX";

    // En bloques de la partición: 0 conjunto, 2 y 3 raíz, 4 y 5 AUDIO_TS, 6 y 7 VIDEO_TS, 8 en adelante los archivos.
    const quint32 n = quint32(archivos.size());
    const quint32 iso = lugarParticion + 8 + n; // tablas de ISO 9660: dos de rutas y tres carpetas
    std::vector<quint32> lugares;
    quint32 sigue = (iso + 5 + 15) / 16 * 16;
    for (const ArchivoDisco &a : archivos) {
        sigue += quint32(a.separacion);
        lugares.push_back(sigue);
        sigue += sectores(a.tamano);
    }
    const quint32 ultimo = (sigue + 16) / 16 * 16 - 1;
    const quint32 bloques = ultimo - lugarParticion;

    std::vector<std::pair<quint32, Bloque>> indice;
    auto poner = [&](quint32 lba, Bloque b) { indice.emplace_back(lba, std::move(b)); };

    // ---- ISO 9660
    auto registro = [&](Bloque &b, int &i, const QByteArray &id, quint32 lba, quint32 bytes, bool carpeta) {
        const int largo = 33 + int(id.size()) + (id.size() % 2 ? 0 : 1);
        b.u8(i, uint(largo));
        b.dos32(i + 2, lba), b.dos32(i + 10, bytes);
        b.u8(i + 18, uint(ahora.date().year() - 1900)), b.u8(i + 19, uint(ahora.date().month())), b.u8(i + 20, uint(ahora.date().day()));
        b.u8(i + 21, uint(ahora.time().hour())), b.u8(i + 22, uint(ahora.time().minute())), b.u8(i + 23, uint(ahora.time().second()));
        b.u8(i + 25, carpeta ? 2 : 0);
        b.dos16(i + 28, 1);
        b.u8(i + 32, uint(id.size()));
        b.texto(i + 33, id);
        i += largo;
    };
    const quint32 raiz = iso + 2, audio = iso + 3, video = iso + 4;
    const QByteArray punto(1, '\0'), arriba(1, '\1');
    {
        Bloque b;
        b.u8(0, 1), b.texto(1, "CD001"), b.u8(6, 1);
        b.relleno(8, {}, 32), b.relleno(40, nombre, 32);
        b.dos32(80, ultimo + 1);
        b.dos16(120, 1), b.dos16(124, 1), b.dos16(128, S);
        constexpr int largoRutas = 10 + 16 + 16;
        b.dos32(132, largoRutas);
        b.u32(140, iso), b.m32(148, iso + 1);
        int i = 156;
        registro(b, i, punto, raiz, S, true);
        b.relleno(190, {}, 128 * 4 + 37 * 3);
        b.relleno(574, "MANEJA-FOTOS-MX", 128);
        const QByteArray f = ahora.toString(QStringLiteral("yyyyMMddHHmmss00")).toLatin1();
        b.texto(813, f), b.texto(830, f), b.texto(847, QByteArray(16, '0')), b.texto(864, QByteArray(16, '0'));
        b.u8(881, 1);
        poner(16, b);
        Bloque fin;
        fin.u8(0, 255), fin.texto(1, "CD001"), fin.u8(6, 1);
        poner(17, fin);
        for (int orden = 0; orden < 2; ++orden) {
            Bloque r;
            int k = 0;
            for (const auto &[id, lba] : {std::pair(punto, raiz), std::pair(QByteArray("AUDIO_TS"), audio), std::pair(QByteArray("VIDEO_TS"), video)}) {
                r.u8(k, uint(id.size()));
                orden ? r.m32(k + 2, lba) : r.u32(k + 2, lba);
                orden ? r.m16(k + 6, 1) : r.u16(k + 6, 1);
                r.texto(k + 8, id);
                k += 8 + int(id.size()) + int(id.size() % 2);
            }
            poner(iso + quint32(orden), r);
        }
        Bloque r, a, v;
        i = 0;
        registro(r, i, punto, raiz, S, true), registro(r, i, arriba, raiz, S, true);
        registro(r, i, "AUDIO_TS", audio, S, true), registro(r, i, "VIDEO_TS", video, S, true);
        i = 0;
        registro(a, i, punto, audio, S, true), registro(a, i, arriba, raiz, S, true);
        i = 0;
        registro(v, i, punto, video, S, true), registro(v, i, arriba, raiz, S, true);
        std::vector<quint32> orden(n);
        for (quint32 k = 0; k < n; ++k)
            orden[k] = k;
        std::sort(orden.begin(), orden.end(), [&](quint32 x, quint32 y) { return archivos[x].nombre < archivos[y].nombre; });
        for (quint32 k : orden)
            registro(v, i, archivos[k].nombre.toLatin1() + ";1", lugares[k], quint32(archivos[k].tamano), false);
        poner(raiz, r), poner(audio, a), poner(video, v);
    }

    // ---- UDF
    for (const auto &[lba, id] : {std::pair(18u, "BEA01"), std::pair(19u, "NSR02"), std::pair(20u, "TEA01")}) {
        Bloque b;
        b.texto(1, id), b.u8(6, 1);
        poner(lba, b);
    }
    for (quint32 base : {32u, 48u}) {
        Bloque v, u, p, l, e, t;
        v.u32(16, 1), v.cadena(24, 32, nombre);
        v.u16(56, 1), v.u16(58, 1), v.u16(60, 2), v.u16(62, 2), v.u32(64, 1), v.u32(68, 1);
        v.cadena(72, 128, QByteArray::number(ahora.toSecsSinceEpoch(), 16).rightJustified(16, '0') + nombre);
        v.letras(200), v.letras(264), v.identidad(344, quien), v.fecha(376, ahora), v.identidad(388, quien);
        v.etiqueta(1, base);
        u.u32(16, 2), u.identidad(20, "*UDF LV Info", 0x0102);
        u.letras(52), u.cadena(116, 128, nombre), u.identidad(352, quien);
        u.etiqueta(4, base + 1);
        p.u32(16, 3), p.u16(20, 1), p.u16(22, 0), p.identidad(24, "+NSR02");
        p.u32(184, 1), p.u32(188, lugarParticion), p.u32(192, bloques), p.identidad(196, quien);
        p.etiqueta(5, base + 2);
        l.u32(16, 4), l.letras(20), l.cadena(84, 128, nombre), l.u32(212, S);
        l.identidad(216, "*OSTA UDF Compliant", 0x0102), l.u8(216 + 26, 3); // protegido contra escritura
        l.largo(248, S, 0);
        l.u32(264, 6), l.u32(268, 1), l.identidad(272, quien);
        l.largo(432, 2 * S, 64);
        l.u8(440, 1), l.u8(441, 6), l.u16(442, 1);
        l.etiqueta(6, base + 3);
        e.u32(16, 5);
        e.etiqueta(7, base + 4);
        t.etiqueta(8, base + 5);
        for (auto &[i, b] : {std::pair(0u, v), std::pair(1u, u), std::pair(2u, p), std::pair(3u, l), std::pair(4u, e), std::pair(5u, t)})
            poner(base + i, b);
    }
    {
        Bloque b, t;
        b.fecha(16, ahora), b.u32(28, 1), b.u64(40, 16 + 2 + n);
        b.u32(72, 1), b.u32(76, 46), b.u32(84, bloques);
        b.identidad(88, quien), b.u32(120, n), b.u32(124, 3), b.u16(128, 0x0102), b.u16(130, 0x0102), b.u16(132, 0x0102);
        b.etiqueta(9, 64);
        t.etiqueta(8, 65);
        poner(64, b), poner(65, t);
    }
    auto ancla = [&](quint32 lba) {
        Bloque b;
        b.largo(16, 16 * S, 32), b.largo(24, 16 * S, 48);
        b.etiqueta(2, lba);
        poner(lba, b);
    };
    ancla(256);
    {
        Bloque b, t;
        b.fecha(16, ahora), b.u16(28, 3), b.u16(30, 3), b.u32(32, 1), b.u32(36, 1);
        b.letras(48), b.cadena(112, 128, nombre), b.letras(240), b.cadena(304, 32, nombre);
        b.largo(400, S, 2), b.identidad(416, "*OSTA UDF Compliant", 0x0102), b.u8(416 + 26, 3);
        b.etiqueta(256, 0);
        t.etiqueta(8, 1);
        poner(lugarParticion, b), poner(lugarParticion + 1, t);
    }
    auto entrada = [&](quint32 bloque, bool carpeta, uint enlaces, qint64 bytes, quint32 datos, quint64 unico) {
        Bloque b;
        b.u16(20, 4), b.u16(24, 1), b.u8(27, carpeta ? 4 : 5);
        b.u32(36, 0xffffffff), b.u32(40, 0xffffffff), b.u32(44, carpeta ? 0x14a5 : 0x1084); // leer, y entrar a las carpetas
        b.u16(48, enlaces), b.u64(56, quint64(bytes)), b.u64(64, sectores(bytes));
        for (int i : {72, 84, 96})
            b.fecha(i, ahora);
        b.u32(108, 1), b.identidad(128, quien), b.u64(160, unico);
        b.u32(172, 8), b.largo(176, quint32(bytes), datos);
        b.etiqueta(261, bloque, 0, 184);
        poner(lugarParticion + bloque, b);
    };
    struct Hijo {
        QByteArray nombre;
        quint32 bloque;
        quint32 unico;
        bool carpeta;
    };
    auto carpeta = [&](quint32 bloque, quint32 arriba, const std::vector<Hijo> &hijos, uint enlaces, quint64 unico) {
        Bloque b;
        int i = 0;
        auto hijo = [&](const QByteArray &nombre, uint clase, quint32 icb, quint32 u) {
            const int id = nombre.isEmpty() ? 0 : int(nombre.size()) + 1, largo = (38 + id + 3) / 4 * 4;
            b.u16(i + 16, 1), b.u8(i + 18, clase), b.u8(i + 19, uint(id));
            b.largo(i + 20, S, icb), b.u32(i + 32, u);
            if (id)
                b.u8(i + 38, 8), b.texto(i + 39, nombre);
            b.etiqueta(257, bloque + 1, i, largo);
            i += largo;
        };
        hijo({}, 10, arriba, 0);
        for (const Hijo &h : hijos)
            hijo(h.nombre, h.carpeta ? 2 : 0, h.bloque, h.unico);
        poner(lugarParticion + bloque + 1, b);
        entrada(bloque, true, enlaces, i, bloque + 1, unico);
    };
    carpeta(2, 2, {{"AUDIO_TS", 4, 16, true}, {"VIDEO_TS", 6, 17, true}}, 3, 0);
    carpeta(4, 2, {}, 1, 16);
    std::vector<Hijo> hijos;
    for (quint32 k = 0; k < n; ++k) {
        hijos.push_back({archivos[k].nombre.toLatin1(), 8 + k, 18 + k, false});
        entrada(8 + k, false, 1, archivos[k].tamano, lugares[k] - lugarParticion, 18 + k);
    }
    carpeta(6, 2, hijos, 1, 17);

    // ---- Todo, en orden
    std::sort(indice.begin(), indice.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
    auto escribir = [&](const QByteArray &b) {
        if (salida->write(b) != b.size())
            throw ff::Error("No se pudo escribir la imagen del disco");
    };
    auto hasta = [&](quint32 lba) {
        static const QByteArray ceros(64 * S, '\0');
        for (qint64 faltan = qint64(lba) * S - salida->pos(); faltan > 0; faltan -= ceros.size())
            escribir(ceros.left(std::min<qint64>(faltan, ceros.size())));
    };
    for (const auto &[lba, b] : indice) {
        hasta(lba);
        escribir(b.b);
    }
    for (quint32 k = 0; k < n; ++k) {
        hasta(lugares[k]);
        const qint64 antes = salida->pos();
        archivos[k].escribir(salida);
        if (salida->pos() - antes != archivos[k].tamano)
            throw ff::Error("No se pudo escribir la imagen del disco");
    }
    hasta(ultimo);
    indice.clear();
    ancla(ultimo);
    escribir(indice.front().second.b);
}

} // namespace mf
