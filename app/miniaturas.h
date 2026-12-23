// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "nucleo/proyecto.h"

#include <QCache>
#include <QMutex>
#include <QQuickAsyncImageProvider>
#include <QThreadPool>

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
    QImage medio(const Medio &m, qint64 t);

    QMutex m_mutex;
    Proyecto m_proyecto;
    QCache<QString, QImage> m_medios{64 * 1024}; // costo en KB
    QThreadPool m_hilos;
};

} // namespace mf
