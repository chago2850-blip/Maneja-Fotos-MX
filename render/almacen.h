// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "medios/lectores.h"

#include <QColorSpace>
#include <QHash>
#include <QMutex>
#include <QSet>
#include <QObject>
#include <QThreadPool>

#include <optional>

namespace mf {

struct Textura {
    // Opaca: RGBA de 8 bits en sRGB. Con transparencia: 16 bits flotantes, luz lineal, premultiplicada.
    // Si su espacio de color es Display P3, los valores ya están en gama amplia; si no, son sRGB.
    QImage imagen;
    quint64 version = 0; // cambia cuando cambia la imagen
};

// Entrega las imágenes de fotos, videos y textos a cualquier hilo.
// Con `esperar` devuelve siempre la definitiva (exportación); sin él devuelve
// lo mejor que tenga y avisa con listo() cuando llegue algo mejor (vista previa).
class Almacen : public QObject {
    Q_OBJECT
public:
    explicit Almacen(QObject *padre = nullptr);
    ~Almacen() override;

    Textura imagen(const Medio &m, int lado, bool esperar, bool gamaAmplia = false);
    Textura video(const QString &capa, const Medio &m, qint64 t, QSize maximo, bool esperar, bool fundir = false, bool gamaAmplia = false);
    // Con `sueltas`, las piezas van separadas, como las acomoda piezasTexto().
    Textura texto(const EstiloTexto &e, QSizeF lienzo, double detalle, std::optional<PiezaTexto> sueltas = {});
    // Tamaño del texto en píxeles del lienzo.
    static QSizeF medirTexto(const EstiloTexto &e, QSizeF lienzo);

    void olvidarVideos();
    void olvidar(const QString &medio);

signals:
    void listo();

private:
    struct Guardada {
        Textura t;
        quint64 uso = 0;
    };
    struct Lector;
    void guardar(const QString &clave, const Textura &t);
    void decodificar(const std::shared_ptr<Lector> &l, const Medio &m, qint64 t, QSize maximo, bool fundir, bool gamaAmplia);

    QMutex m_mutex;
    QHash<QString, Guardada> m_cache;
    QHash<QString, std::shared_ptr<Lector>> m_videos;
    QSet<QString> m_pendientes;
    qint64 m_bytes = 0, m_limite;
    quint64 m_reloj = 0, m_version = 0;
    QThreadPool m_hilos;
};

// En el que se mezclan las capas. Display P3 usa la misma curva que sRGB; solo cambian sus colores primarios.
QColorSpace espacioDeTrabajo(bool gamaAmplia);

// Tamaño propio de una capa: el de su medio, el de su texto o el del lienzo.
QSizeF tamanoNatural(const Proyecto &p, const Diapositiva &d, const Capa &c);
// Con `lineal` devuelve el formato de Textura; sin él, una imagen común para QPainter.
// Cada letra, palabra o renglón de un título, en el orden en que se lee.
struct PiezaSuelta {
    QRectF zona;   // dónde va, en fracciones del título
    QRectF fuente; // dónde está en la imagen de piezas sueltas
};
QList<PiezaSuelta> piezasTexto(const EstiloTexto &e, QSizeF lienzo, PiezaTexto pieza);
QImage leerImagen(const QString &ruta, int lado, bool lineal = true, bool gamaAmplia = false);
// Dibuja un texto a `escala` píxeles por cada píxel de un lienzo de 1080 de alto.
QImage pintarTexto(const EstiloTexto &e, QSizeF lienzo, double escala);

} // namespace mf
