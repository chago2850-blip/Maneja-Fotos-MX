// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "nucleo/proyecto.h"

#include <QMutex>
#include <QOffscreenSurface>
#include <QQuickAsyncImageProvider>
#include <QThreadPool>

#include <functional>
#include <memory>

namespace mf {

// image://mini/<id de diapositiva>/<revisión>
// image://mini/transicion/<tipo>/<revisión> e image://mini/plantilla/<id>/<revisión>: una muestra en movimiento,
// con sus cuadros acomodados en renglones; ver `Muestra`.
struct Muestra {
    static constexpr int columnas = 6, transicion = 24, plantilla = 42, titulo = 48, texto = 24; // cuadros de cada una
};

class Miniaturas : public QQuickAsyncImageProvider {
public:
    Miniaturas();
    ~Miniaturas() override;
    void fijar(const Proyecto &p, const QString &actual = {});
    // Para las galerías de títulos: la capa elegida, y lo que la persona ya escribió.
    void fijarTexto(const Capa &capa, const QString &linea1, const QString &linea2);
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &tamano) override;
    QImage pintar(const QString &id, int alto);
    // Usa las fotos del pase; una transición que aún no tiene dos usa colores. `seguir` permite dejarla a medias.
    QImage muestra(const QString &clase, const QString &id, int alto, const std::function<bool()> &seguir = [] { return true; });

private:
    struct Pintor;

    QMutex m_mutex;
    Proyecto m_proyecto;
    QString m_actual; // la diapositiva elegida
    Capa m_capa;
    QString m_linea1, m_linea2;
    std::unique_ptr<QOffscreenSurface> m_superficie;
    QImage dibujar(int cual, const Proyecto &p, qint64 t, QSize tamano);
    std::unique_ptr<Pintor> m_pintores[2]; // de miniaturas y de muestras; solo lo toca el hilo de las miniaturas
    QThreadPool m_hilos;
};

} // namespace mf
