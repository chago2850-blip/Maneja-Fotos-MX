// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "nucleo/proyecto.h"

#include <QMutex>
#include <QOffscreenSurface>
#include <QQuickAsyncImageProvider>
#include <QThreadPool>

#include <memory>

namespace mf {

// image://mini/<id de diapositiva>/<revisión>
class Miniaturas : public QQuickAsyncImageProvider {
public:
    Miniaturas();
    ~Miniaturas() override;
    void fijar(const Proyecto &p);
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &tamano) override;
    QImage pintar(const QString &id, int alto);

private:
    struct Pintor;

    QMutex m_mutex;
    Proyecto m_proyecto;
    std::unique_ptr<QOffscreenSurface> m_superficie;
    std::unique_ptr<Pintor> m_pintor; // solo lo toca el hilo de las miniaturas
    QThreadPool m_hilos;
};

} // namespace mf
