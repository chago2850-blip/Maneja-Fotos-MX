// SPDX-License-Identifier: GPL-3.0-or-later
#include "vistaprevia.h"
#include "pantalla.h"
#include "render/compositor.h"

#include <QQuickWindow>

namespace mf {

namespace {

class Pintor : public QQuickRhiItemRenderer {
    void initialize(QRhiCommandBuffer *) override
    {
        if (m_rhi != rhi()) {
            m_rhi = rhi();
            m_compositor.reset();
        }
        if (!m_compositor)
            m_compositor = std::make_unique<Compositor>(m_rhi, Editor::instancia()->almacen(), false);
    }
    void synchronize(QQuickRhiItem *item) override
    {
        m_compositor->mostrarEn(static_cast<VistaPrevia *>(item)->pantalla());
        const auto [p, t] = Editor::instancia()->muestra();
        m_proyecto = p;
        m_t = t;
    }
    void render(QRhiCommandBuffer *cb) override { m_compositor->componer(cb, m_proyecto, m_t, renderTarget()); }

    QRhi *m_rhi = nullptr;
    std::unique_ptr<Compositor> m_compositor;
    Proyecto m_proyecto;
    qint64 m_t = 0;
};

} // namespace

VistaPrevia::VistaPrevia(QQuickItem *padre) : QQuickRhiItem(padre)
{
    connect(Editor::instancia(), &Editor::muestraCambio, this, &QQuickItem::update);
    connect(Editor::instancia()->almacen(), &Almacen::listo, this, &QQuickItem::update);
}

void VistaPrevia::itemChange(ItemChange cambio, const ItemChangeData &datos)
{
    if (cambio == ItemSceneChange) {
        disconnect(m_ventana);
        if (datos.window) {
            m_ventana = connect(datos.window, &QWindow::screenChanged, this, &VistaPrevia::buscarPantalla);
            buscarPantalla();
        }
    }
    QQuickRhiItem::itemChange(cambio, datos);
}

void VistaPrevia::buscarPantalla()
{
    m_pantalla = perfilDePantalla(window());
    update();
}

QQuickRhiItemRenderer *VistaPrevia::createRenderer() { return new Pintor; }

} // namespace mf
