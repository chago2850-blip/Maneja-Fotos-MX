// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "editor.h"

#include <QQuickRhiItem>

namespace mf {

// Muestra el instante actual del pase con el mismo compositor que usa la exportación.
class VistaPrevia : public QQuickRhiItem {
    Q_OBJECT
    QML_ELEMENT
public:
    explicit VistaPrevia(QQuickItem *padre = nullptr);
    QQuickRhiItemRenderer *createRenderer() override;
};

} // namespace mf
