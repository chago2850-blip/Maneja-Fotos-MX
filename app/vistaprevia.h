// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "editor.h"

#include <QColorSpace>
#include <QQuickRhiItem>

namespace mf {

// Muestra el instante actual del pase con el mismo compositor que usa la exportación.
class VistaPrevia : public QQuickRhiItem {
    Q_OBJECT
    QML_ELEMENT
public:
    explicit VistaPrevia(QQuickItem *padre = nullptr);
    QQuickRhiItemRenderer *createRenderer() override;
    const QColorSpace &pantalla() const { return m_pantalla; }

protected:
    void itemChange(ItemChange cambio, const ItemChangeData &datos) override;

private:
    void buscarPantalla();
    QColorSpace m_pantalla;
    QMetaObject::Connection m_ventana;
};

} // namespace mf
