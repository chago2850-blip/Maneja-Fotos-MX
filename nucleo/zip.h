// SPDX-License-Identifier: GPL-3.0-or-later
// ZIP sin comprimir y sin tope de 4 GB (ZIP64), para respaldos con fotos y videos, que ya vienen comprimidos.
#pragma once

#include <QFile>
#include <QList>
#include <QString>

#include <functional>

namespace mf {

// Recibe los bytes copiados desde la llamada anterior. Devolver falso cancela.
using AvanceCopia = std::function<bool(qint64)>;

class EscritorZip {
public:
    explicit EscritorZip(QIODevice *destino) : m_destino(destino) {}
    bool agregar(const QString &nombre, const QByteArray &datos);
    bool agregarArchivo(const QString &nombre, const QString &ruta, const AvanceCopia &avance);
    bool cerrar();

private:
    struct Entrada {
        QByteArray nombre;
        quint32 crc;
        qint64 bytes, lugar;
    };
    bool agregar(const QString &nombre, QIODevice &de, const AvanceCopia &avance);
    bool escribir(const QByteArray &b);
    QIODevice *m_destino;
    QList<Entrada> m_entradas;
    qint64 m_lugar = 0;
};

class LectorZip {
public:
    struct Entrada {
        QString nombre;
        quint32 crc = 0;
        int metodo = 0; // 0: sin comprimir
        qint64 bytes = 0, lugar = 0;
    };
    explicit LectorZip(QIODevice *origen); // debe permitir saltos
    bool valido() const { return m_valido; }
    const QList<Entrada> &entradas() const { return m_entradas; }
    // Falla si la entrada está comprimida o si sus datos no coinciden con su suma.
    bool extraer(const Entrada &e, QIODevice *a, const AvanceCopia &avance);

private:
    QIODevice *m_origen;
    QList<Entrada> m_entradas;
    bool m_valido = false;
};

} // namespace mf
