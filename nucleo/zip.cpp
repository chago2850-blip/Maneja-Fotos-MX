// SPDX-License-Identifier: GPL-3.0-or-later
#include "zip.h"

#include <QBuffer>
#include <QtEndian>

#include <array>

namespace mf {

namespace {
constexpr quint32 lleno32 = 0xffffffff;
constexpr quint16 lleno16 = 0xffff;
constexpr qint64 trozo = 1 << 20;

quint32 sumar(quint32 crc, const QByteArray &b)
{
    static const auto tabla = [] {
        std::array<quint32, 256> t;
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k)
                c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (const char x : b)
        crc = tabla[(crc ^ quint8(x)) & 255] ^ (crc >> 8);
    return ~crc;
}

template<typename T> void poner(QByteArray &b, T v)
{
    v = qToLittleEndian(v);
    b.append(reinterpret_cast<const char *>(&v), sizeof v);
}

template<typename T> T leer(const QByteArray &b, qsizetype i)
{
    return i >= 0 && i + qsizetype(sizeof(T)) <= b.size() ? qFromLittleEndian<T>(b.constData() + i) : T(0);
}

// Lo que las dos cabeceras de una entrada tienen en común.
void ponerComun(QByteArray &b, quint32 crc, qint64 bytes, qsizetype nombre, qsizetype extra)
{
    poner<quint16>(b, 45);     // versión que entiende ZIP64
    poner<quint16>(b, 0x0800); // nombres en UTF-8
    poner<quint16>(b, 0);      // sin comprimir
    poner<quint16>(b, 0);
    poner<quint16>(b, 0x21);   // 1 de enero de 1980
    poner<quint32>(b, crc);
    const quint32 corto = bytes >= lleno32 ? lleno32 : quint32(bytes);
    poner<quint32>(b, corto);
    poner<quint32>(b, corto);
    poner<quint16>(b, quint16(nombre));
    poner<quint16>(b, quint16(extra));
}
} // namespace

bool EscritorZip::escribir(const QByteArray &b)
{
    m_lugar += b.size();
    return m_destino->write(b) == b.size();
}

bool EscritorZip::agregar(const QString &nombre, const QByteArray &datos)
{
    QBuffer b;
    b.setData(datos);
    return b.open(QIODevice::ReadOnly) && agregar(nombre, b, {});
}

bool EscritorZip::agregarArchivo(const QString &nombre, const QString &ruta, const AvanceCopia &avance)
{
    QFile f(ruta);
    return f.open(QIODevice::ReadOnly) && agregar(nombre, f, avance);
}

bool EscritorZip::agregar(const QString &nombre, QIODevice &de, const AvanceCopia &avance)
{
    // El destino puede no admitir saltos (en Android), así que la suma se calcula antes de copiar.
    Entrada e{nombre.toUtf8(), 0, 0, m_lugar};
    while (true) {
        const QByteArray b = de.read(trozo);
        if (b.isEmpty())
            break;
        e.crc = sumar(e.crc, b);
        e.bytes += b.size();
        if (avance && !avance(b.size()))
            return false;
    }
    QByteArray extra;
    if (e.bytes >= lleno32) {
        poner<quint16>(extra, 1);
        poner<quint16>(extra, 16);
        poner<quint64>(extra, quint64(e.bytes));
        poner<quint64>(extra, quint64(e.bytes));
    }
    QByteArray c;
    poner<quint32>(c, 0x04034b50);
    ponerComun(c, e.crc, e.bytes, e.nombre.size(), extra.size());
    if (!escribir(c + e.nombre + extra) || !de.seek(0))
        return false;
    qint64 copiados = 0;
    while (true) {
        const QByteArray b = de.read(trozo);
        if (b.isEmpty())
            break;
        copiados += b.size();
        if (!escribir(b) || (avance && !avance(b.size())))
            return false;
    }
    m_entradas.append(e);
    return copiados == e.bytes;
}

bool EscritorZip::cerrar()
{
    const qint64 lugar = m_lugar;
    QByteArray c;
    for (const Entrada &e : std::as_const(m_entradas)) {
        QByteArray extra;
        if (e.bytes >= lleno32) {
            poner<quint64>(extra, quint64(e.bytes));
            poner<quint64>(extra, quint64(e.bytes));
        }
        if (e.lugar >= lleno32)
            poner<quint64>(extra, quint64(e.lugar));
        if (!extra.isEmpty()) {
            QByteArray cabeza;
            poner<quint16>(cabeza, 1);
            poner<quint16>(cabeza, quint16(extra.size()));
            extra.prepend(cabeza);
        }
        poner<quint32>(c, 0x02014b50);
        poner<quint16>(c, 45);
        ponerComun(c, e.crc, e.bytes, e.nombre.size(), extra.size());
        c.append(10, '\0'); // comentario, disco y atributos
        poner<quint32>(c, e.lugar >= lleno32 ? lleno32 : quint32(e.lugar));
        c += e.nombre + extra;
    }
    const qint64 n = m_entradas.size(), largo = c.size();
    if (n >= lleno16 || lugar >= lleno32 || largo >= lleno32) {
        poner<quint32>(c, 0x06064b50);
        poner<quint64>(c, 44);
        poner<quint16>(c, 45);
        poner<quint16>(c, 45);
        poner<quint32>(c, 0);
        poner<quint32>(c, 0);
        poner<quint64>(c, quint64(n));
        poner<quint64>(c, quint64(n));
        poner<quint64>(c, quint64(largo));
        poner<quint64>(c, quint64(lugar));
        poner<quint32>(c, 0x07064b50);
        poner<quint32>(c, 0);
        poner<quint64>(c, quint64(lugar + largo));
        poner<quint32>(c, 1);
    }
    poner<quint32>(c, 0x06054b50);
    poner<quint32>(c, 0);
    const quint16 cortas = quint16(std::min<qint64>(n, lleno16));
    poner<quint16>(c, cortas);
    poner<quint16>(c, cortas);
    poner<quint32>(c, quint32(std::min<qint64>(largo, lleno32)));
    poner<quint32>(c, quint32(std::min<qint64>(lugar, lleno32)));
    poner<quint16>(c, 0);
    return escribir(c);
}

LectorZip::LectorZip(QIODevice *origen) : m_origen(origen)
{
    // El índice está al final, antes de un comentario de 64 KB como máximo.
    const qint64 total = origen->size(), desde = std::max<qint64>(0, total - 65535 - 22 - 20);
    if (!origen->seek(desde))
        return;
    const QByteArray cola = origen->read(total - desde);
    const qsizetype fin = cola.lastIndexOf(QByteArrayLiteral("PK\5\6"));
    if (fin < 0)
        return;
    quint64 n = leer<quint16>(cola, fin + 10), largo = leer<quint32>(cola, fin + 12), lugar = leer<quint32>(cola, fin + 16);
    if (n == lleno16 || largo == lleno32 || lugar == lleno32) {
        const quint64 otro = leer<quint64>(cola, fin - 20 + 8);
        if (leer<quint32>(cola, fin - 20) != 0x07064b50 || otro > quint64(total) || !origen->seek(qint64(otro)))
            return;
        const QByteArray f = origen->read(56);
        if (leer<quint32>(f, 0) != 0x06064b50)
            return;
        n = leer<quint64>(f, 32);
        largo = leer<quint64>(f, 40);
        lugar = leer<quint64>(f, 48);
    }
    if (lugar > quint64(total) || largo > quint64(total) - lugar || !origen->seek(qint64(lugar)))
        return;
    const QByteArray c = origen->read(qint64(largo));
    qsizetype i = 0;
    for (quint64 k = 0; k < n; ++k) {
        if (leer<quint32>(c, i) != 0x02014b50)
            return;
        const int nombre = leer<quint16>(c, i + 28), extra = leer<quint16>(c, i + 30), nota = leer<quint16>(c, i + 32);
        if (i + 46 + nombre + extra + nota > c.size())
            return;
        Entrada e;
        e.nombre = QString::fromUtf8(c.mid(i + 46, nombre));
        e.metodo = leer<quint16>(c, i + 10);
        e.crc = leer<quint32>(c, i + 16);
        const quint32 guardados = leer<quint32>(c, i + 20), bytes = leer<quint32>(c, i + 24), donde = leer<quint32>(c, i + 42);
        quint64 b = bytes, l = donde;
        const qsizetype finExtra = i + 46 + nombre + extra;
        for (qsizetype j = i + 46 + nombre; j + 4 <= finExtra; j += 4 + leer<quint16>(c, j + 2)) {
            if (leer<quint16>(c, j) != 1)
                continue;
            qsizetype q = j + 4;
            if (bytes == lleno32) {
                b = leer<quint64>(c, q);
                q += 8;
            }
            if (guardados == lleno32)
                q += 8;
            if (donde == lleno32)
                l = leer<quint64>(c, q);
        }
        if (l > quint64(total) || (e.metodo == 0 && b > quint64(total) - l))
            return;
        e.bytes = qint64(b);
        e.lugar = qint64(l);
        m_entradas.append(e);
        i = finExtra + nota;
    }
    m_valido = true;
}

bool LectorZip::extraer(const Entrada &e, QIODevice *a, const AvanceCopia &avance)
{
    if (e.metodo != 0 || !m_origen->seek(e.lugar))
        return false;
    const QByteArray c = m_origen->read(30);
    if (leer<quint32>(c, 0) != 0x04034b50 || !m_origen->seek(e.lugar + 30 + leer<quint16>(c, 26) + leer<quint16>(c, 28)))
        return false;
    quint32 crc = 0;
    for (qint64 faltan = e.bytes; faltan > 0;) {
        const QByteArray b = m_origen->read(std::min(faltan, trozo));
        if (b.isEmpty() || a->write(b) != b.size())
            return false;
        crc = sumar(crc, b);
        faltan -= b.size();
        if (avance && !avance(b.size()))
            return false;
    }
    return crc == e.crc;
}

} // namespace mf
