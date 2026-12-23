// SPDX-License-Identifier: GPL-3.0-or-later
#include "modelo.h"

#include <QSet>

namespace mf {

QVariant Modelo::data(const QModelIndex &i, int rol) const
{
    return i.isValid() && i.row() < m_filas.size() && rol == Qt::UserRole ? m_filas[i.row()].datos : QVariant();
}

void Modelo::sincronizar(const QList<Fila> &nuevas)
{
    const int antes = cuenta();
    QSet<QString> quedan;
    for (const Fila &f : nuevas)
        quedan.insert(f.id);
    for (int i = cuenta() - 1; i >= 0; --i) {
        if (!quedan.contains(m_filas[i].id)) {
            beginRemoveRows({}, i, i);
            m_filas.removeAt(i);
            endRemoveRows();
        }
    }
    for (int i = 0; i < nuevas.size(); ++i) {
        if (i < m_filas.size() && m_filas[i].id == nuevas[i].id) {
            if (m_filas[i] != nuevas[i]) {
                m_filas[i] = nuevas[i];
                emit dataChanged(index(i), index(i));
            }
            continue;
        }
        int en = -1;
        for (int k = i + 1; k < m_filas.size() && en < 0; ++k)
            if (m_filas[k].id == nuevas[i].id)
                en = k;
        if (en < 0) {
            beginInsertRows({}, i, i);
            m_filas.insert(i, nuevas[i]);
            endInsertRows();
        } else {
            beginMoveRows({}, en, en, {}, i);
            m_filas.move(en, i);
            endMoveRows();
            if (m_filas[i] != nuevas[i]) {
                m_filas[i] = nuevas[i];
                emit dataChanged(index(i), index(i));
            }
        }
    }
    if (antes != cuenta())
        emit cuentaCambio();
}

} // namespace mf
