// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QVariantMap>

namespace mf {

// Lista para QML. Al sincronizar solo avisa de lo que cambió, así las vistas
// conservan su desplazamiento y animan los movimientos.
class Modelo : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int cuenta READ cuenta NOTIFY cuentaCambio)
public:
    using QAbstractListModel::QAbstractListModel;
    struct Fila {
        QString id;
        QVariantMap datos;
        bool operator==(const Fila &) const = default;
    };
    void sincronizar(const QList<Fila> &nuevas);
    int cuenta() const { return int(m_filas.size()); }

    int rowCount(const QModelIndex &padre = {}) const override { return padre.isValid() ? 0 : cuenta(); }
    QVariant data(const QModelIndex &i, int rol) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "ficha"}}; }

signals:
    void cuentaCambio();

private:
    QList<Fila> m_filas;
};

} // namespace mf
