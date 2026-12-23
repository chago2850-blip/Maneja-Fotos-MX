// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QQuickPaintedItem>

#include <vector>

namespace mf {

// Forma de onda de un tramo de audio. Se calcula en otro hilo y se guarda mientras la app esté abierta.
class Onda : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString ruta MEMBER m_ruta WRITE fijarRuta NOTIFY cambio)
    Q_PROPERTY(double entrada MEMBER m_entrada NOTIFY cambio) // segundos en el archivo
    Q_PROPERTY(double salida MEMBER m_salida NOTIFY cambio)
    Q_PROPERTY(double dura MEMBER m_dura NOTIFY cambio)       // segundos que abarca el ancho; repite el tramo si hace falta
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY cambio)
public:
    explicit Onda(QQuickItem *padre = nullptr);
    void fijarRuta(const QString &r);
    void paint(QPainter *p) override;

signals:
    void cambio();

private:
    QString m_ruta;
    double m_entrada = 0, m_salida = 0, m_dura = 0;
    QColor m_color = Qt::white;
    std::shared_ptr<const std::vector<float>> m_picos;
};

} // namespace mf
