// SPDX-License-Identifier: GPL-3.0-or-later
#include "onda.h"
#include "medios/ff.h"
#include "medios/lectores.h"

#include <QHash>
#include <QPainter>
#include <QPointer>
#include <QThreadPool>

#include <cmath>

namespace mf {

namespace {

constexpr int porPico = muestreo / 50; // un pico cada 20 ms
using Picos = std::shared_ptr<const std::vector<float>>;

QHash<QString, Picos> &guardados() // solo desde el hilo principal
{
    static QHash<QString, Picos> g;
    return g;
}

Picos calcular(const QString &ruta)
{
    auto r = std::make_shared<std::vector<float>>();
    try {
        const auto m = analizarMedio(ruta, nullptr);
        if (!m || !m->tieneAudio)
            return r;
        LectorAudio lector(ruta);
        std::vector<float> b(size_t(porPico) * 2);
        const auto n = size_t(std::ceil(aSegundos(m->duracion) * muestreo / porPico));
        r->reserve(n);
        for (size_t i = 0; i < n; ++i) {
            lector.leer(qint64(i) * porPico, porPico, b.data());
            float pico = 0;
            for (float v : b)
                pico = std::max(pico, std::abs(v));
            r->push_back(pico);
        }
    } catch (const ff::Error &e) {
        qWarning("Forma de onda: %s", e.what());
    }
    return r;
}

} // namespace

Onda::Onda(QQuickItem *padre) : QQuickPaintedItem(padre)
{
    connect(this, &Onda::cambio, this, [this] { update(); });
}

void Onda::fijarRuta(const QString &r)
{
    if (r == m_ruta)
        return;
    m_ruta = r;
    m_picos = guardados().value(r);
    emit cambio();
    if (m_picos || r.isEmpty())
        return;
    QThreadPool::globalInstance()->start([r, yo = QPointer(this)] {
        const Picos p = calcular(r);
        QMetaObject::invokeMethod(qApp, [r, yo, p] {
            guardados().insert(r, p);
            if (yo && yo->m_ruta == r) {
                yo->m_picos = p;
                yo->update();
            }
        });
    });
}

void Onda::paint(QPainter *p)
{
    const double tramo = m_salida - m_entrada;
    if (!m_picos || m_picos->empty() || tramo <= 0 || m_dura <= 0)
        return;
    p->setPen(Qt::NoPen);
    p->setBrush(m_color);
    const double alto = height(), porPixel = m_dura / width();
    auto lugar = [&](double t) { return (m_entrada + std::fmod(t, tramo)) * muestreo / porPico; };
    for (int x = 0; x < int(width()); x += 2) {
        const double a = lugar(x * porPixel), b = a + std::max(1.0, 2 * porPixel * muestreo / porPico);
        float pico = 0;
        for (auto i = size_t(a); i < size_t(b) && i < m_picos->size(); ++i)
            pico = std::max(pico, (*m_picos)[i]);
        const double h = std::max(1.0, std::min(1.f, pico) * alto);
        p->drawRect(QRectF(x, (alto - h) / 2, 1.2, h));
    }
}

} // namespace mf
