// SPDX-License-Identifier: GPL-3.0-or-later
#include "iconos.h"

#include <QCoreApplication>
#include <QHash>
#include <QMutex>
#include <QPainterPathStroker>
#include <QStringList>

namespace mf {

// Cada icono es una lista de partes separadas por «|». La primera letra dice qué se hace con la parte:
// + la suma, - la quita, y ~ suma su contorno con el grueso que sigue.
// Las partes usan M, L, C y Z como en SVG, con coordenadas absolutas; O es una elipse (centro y radios)
// y R un rectángulo (esquina, tamaño y redondeo).
const QList<Icono> &iconos()
{
    static const QList<Icono> lista = {
        {"corazon", QT_TRANSLATE_NOOP("mf::Iconos", "Corazón"), "+ M 12 21 C 5 15.5 2 12 2 8.2 C 2 5 4.4 3 7 3 C 9.2 3 11 4.2 12 6.2 C 13 4.2 14.8 3 17 3 C 19.6 3 22 5 22 8.2 C 22 12 19 15.5 12 21 Z"},
        {"estrella", QT_TRANSLATE_NOOP("mf::Iconos", "Estrella"), "+ M 12 2 L 15 8.7 L 22.2 9.4 L 16.8 14.2 L 18.4 21.3 L 12 17.6 L 5.6 21.3 L 7.2 14.2 L 1.8 9.4 L 9 8.7 Z"},
        {"destello", QT_TRANSLATE_NOOP("mf::Iconos", "Destello"), "+ M 10 3 C 10.8 9 13 11.2 19 12 C 13 12.8 10.8 15 10 21 C 9.2 15 7 12.8 1 12 C 7 11.2 9.2 9 10 3 Z | + M 19 2 C 19.3 4.4 20.1 5.2 22.5 5.5 C 20.1 5.8 19.3 6.6 19 9 C 18.7 6.6 17.9 5.8 15.5 5.5 C 17.9 5.2 18.7 4.4 19 2 Z"},
        {"sol", QT_TRANSLATE_NOOP("mf::Iconos", "Sol"), "+ O 12 12 5 5 | ~1.8 M 12 2 L 12 4.5 M 12 19.5 L 12 22 M 2 12 L 4.5 12 M 19.5 12 L 22 12 M 4.9 4.9 L 6.7 6.7 M 17.3 17.3 L 19.1 19.1 M 4.9 19.1 L 6.7 17.3 M 17.3 6.7 L 19.1 4.9"},
        {"luna", QT_TRANSLATE_NOOP("mf::Iconos", "Luna"), "+ O 12 12 9.5 9.5 | - O 16.5 8.5 8.5 8.5"},
        {"nube", QT_TRANSLATE_NOOP("mf::Iconos", "Nube"), "+ O 7 14.5 5 4.5 | + O 12 10.5 5.5 5.5 | + O 17.3 14.8 4.7 4.2 | + R 7 13 10 6 1"},
        {"gota", QT_TRANSLATE_NOOP("mf::Iconos", "Gota"), "+ M 12 2 C 16 7.5 19 11 19 15 C 19 19 16 22 12 22 C 8 22 5 19 5 15 C 5 11 8 7.5 12 2 Z"},
        {"copo", QT_TRANSLATE_NOOP("mf::Iconos", "Copo de nieve"), "~1.6 M 12 2 L 12 22 M 3.3 7 L 20.7 17 M 3.3 17 L 20.7 7 M 9.5 3.5 L 12 6 L 14.5 3.5 M 9.5 20.5 L 12 18 L 14.5 20.5 M 3.4 10.4 L 6.8 9 L 6.3 5.4 M 20.6 13.6 L 17.2 15 L 17.7 18.6 M 3.4 13.6 L 6.8 15 L 6.3 18.6 M 20.6 10.4 L 17.2 9 L 17.7 5.4"},
        {"fuego", QT_TRANSLATE_NOOP("mf::Iconos", "Fuego"), "+ M 13 2 C 13.5 6 19 9 19 15 C 19 19 16 22 12 22 C 8 22 5 19 5 15.2 C 5 12 6.8 10 8 7.5 C 9 8.5 9.6 9.6 9.8 11 C 12 9 13.2 5.5 13 2 Z | - M 12.2 12.5 C 12.6 15 15 15.6 15 18 C 15 19.8 13.6 21 12 21 C 10.4 21 9 19.8 9 18 C 9 16 11.4 15 12.2 12.5 Z"},
        {"flor", QT_TRANSLATE_NOOP("mf::Iconos", "Flor"), "+ O 12 6 3.6 4 | + O 17.6 10.2 4 3.6 | + O 15.5 16.8 3.8 3.8 | + O 8.5 16.8 3.8 3.8 | + O 6.4 10.2 4 3.6 | - O 12 12 2.6 2.6"},
        {"hoja", QT_TRANSLATE_NOOP("mf::Iconos", "Hoja"), "+ M 21 3 C 21.5 13 17.5 19.5 10.5 19.5 C 6.5 19.5 4 17 4 13.4 C 4 7 11 4 21 3 Z | - M 16 8.2 C 11 10.5 8 14 6.4 18.6 L 5.4 18 C 7.2 13.2 10.5 9.8 16 8.2 Z | ~1.5 M 6.2 17.2 L 3.6 21.5"},
        {"arbol", QT_TRANSLATE_NOOP("mf::Iconos", "Árbol"), "+ M 12 1.5 L 17.5 9 L 15 9 L 19.5 14 L 16.5 14 L 21 19 L 3 19 L 7.5 14 L 4.5 14 L 9 9 L 6.5 9 Z | + R 10.6 18 2.8 4.5 0"},
        {"montana", QT_TRANSLATE_NOOP("mf::Iconos", "Montaña"), "+ M 1.5 20 L 9 6 L 13 13.2 L 15.5 9.5 L 22.5 20 Z | - M 9 6 L 11.2 10 L 9.6 11.2 L 8.6 9.9 L 7 11.4 L 6.4 10.8 Z | + O 18.5 5 2.2 2.2"},
        {"ola", QT_TRANSLATE_NOOP("mf::Iconos", "Mar"), "~2 M 2 8 C 5 5 7 5 9.5 8 C 12 11 14 11 16.5 8 C 18.5 5.6 20.5 5.6 22 7 M 2 13 C 5 10 7 10 9.5 13 C 12 16 14 16 16.5 13 C 18.5 10.6 20.5 10.6 22 12 M 2 18 C 5 15 7 15 9.5 18 C 12 21 14 21 16.5 18 C 18.5 15.6 20.5 15.6 22 17"},
        {"huella", QT_TRANSLATE_NOOP("mf::Iconos", "Huella"), "+ M 12 11.5 C 15 11.5 18 15.4 18 18.2 C 18 20.2 16.6 21.2 15 21 C 13.6 20.8 13 20.4 12 20.4 C 11 20.4 10.4 20.8 9 21 C 7.4 21.2 6 20.2 6 18.2 C 6 15.4 9 11.5 12 11.5 Z | + O 4.2 11.5 2 2.7 | + O 8.8 6.2 2.1 3 | + O 15.2 6.2 2.1 3 | + O 19.8 11.5 2 2.7"},
        {"casa", QT_TRANSLATE_NOOP("mf::Iconos", "Casa"), "+ M 12 2.5 L 22.5 12 L 19.5 12 L 19.5 21 L 4.5 21 L 4.5 12 L 1.5 12 Z | - R 10 14 4 7.2 0.6"},
        {"avion", QT_TRANSLATE_NOOP("mf::Iconos", "Avión"), "+ M 12 1.5 C 13.2 1.5 13.8 3 13.8 4.6 L 13.8 9 L 22 14.4 L 22 16.6 L 13.8 14.2 L 13.8 18.6 L 16.4 20.6 L 16.4 22.3 L 12 21.2 L 7.6 22.3 L 7.6 20.6 L 10.2 18.6 L 10.2 14.2 L 2 16.6 L 2 14.4 L 10.2 9 L 10.2 4.6 C 10.2 3 10.8 1.5 12 1.5 Z"},
        {"auto", QT_TRANSLATE_NOOP("mf::Iconos", "Auto"), "+ M 5.5 6 L 18.5 6 L 21 12 C 22 12.4 22.5 13 22.5 14 L 22.5 18 L 1.5 18 L 1.5 14 C 1.5 13 2 12.4 3 12 Z | - M 7 7.8 L 17 7.8 L 18.6 11.8 L 5.4 11.8 Z | - O 5.8 15 1.3 1.3 | - O 18.2 15 1.3 1.3 | + R 3 17 3.6 3.6 0.8 | + R 17.4 17 3.6 3.6 0.8"},
        {"lugar", QT_TRANSLATE_NOOP("mf::Iconos", "Lugar"), "+ M 12 22.5 C 7 16.5 4.5 13 4.5 9.4 C 4.5 5 7.8 1.8 12 1.8 C 16.2 1.8 19.5 5 19.5 9.4 C 19.5 13 17 16.5 12 22.5 Z | - O 12 9.3 3 3"},
        {"brujula", QT_TRANSLATE_NOOP("mf::Iconos", "Brújula"), "+ O 12 12 10 10 | - O 12 12 8 8 | + M 16.8 7.2 L 13.8 13.8 L 7.2 16.8 L 10.2 10.2 Z | - O 12 12 1.2 1.2"},
        {"camara", QT_TRANSLATE_NOOP("mf::Iconos", "Cámara"), "+ R 1.8 6.5 20.4 13.5 2.4 | + M 7.4 7 L 9 4 L 15 4 L 16.6 7 Z | - O 12 13 4.6 4.6 | + O 12 13 2.9 2.9"},
        {"nota", QT_TRANSLATE_NOOP("mf::Iconos", "Nota musical"), "+ O 6.4 18.4 3.4 2.8 | + O 17.6 16.4 3.4 2.8 | + M 7.8 5.4 L 21 3 L 21 16.4 L 19 16.4 L 19 8 L 9.8 9.7 L 9.8 18.4 L 7.8 18.4 Z"},
        {"globo", QT_TRANSLATE_NOOP("mf::Iconos", "Globo"), "+ O 12 9 6.6 7.4 | + M 12 15.6 L 14 18.4 L 10 18.4 Z | ~1 M 12 18.4 C 10.6 20 13.4 21 12 23"},
        {"regalo", QT_TRANSLATE_NOOP("mf::Iconos", "Regalo"), "+ R 2.5 7.5 19 4.2 0.8 | + R 4 12.6 16 9 0.8 | - R 11 7 2 15 0 | ~1.7 M 12 7.2 C 6 7.4 5.6 2.6 8.6 2.4 C 10.6 2.3 11.6 4.6 12 7.2 C 12.4 4.6 13.4 2.3 15.4 2.4 C 18.4 2.6 18 7.4 12 7.2"},
        {"pastel", QT_TRANSLATE_NOOP("mf::Iconos", "Pastel"), "+ R 3 11 18 10.5 1.6 | - M 3 15 C 5 17.4 7 17.4 9 15 C 11 17.4 13 17.4 15 15 C 17 17.4 19 17.4 21 15 L 21 16.4 C 19 18.8 17 18.8 15 16.4 C 13 18.8 11 18.8 9 16.4 C 7 18.8 5 18.8 3 16.4 Z | + R 11.2 6.4 1.6 5 0 | + M 12 1.6 C 13.4 3.4 13.8 4 13.8 4.6 C 13.8 5.6 13 6.2 12 6.2 C 11 6.2 10.2 5.6 10.2 4.6 C 10.2 4 10.6 3.4 12 1.6 Z"},
        {"copa", QT_TRANSLATE_NOOP("mf::Iconos", "Brindis"), "+ M 6 2 L 18 2 C 18.6 9 16.6 13 12.9 13.7 L 12.9 20 L 16.5 20 L 16.5 22 L 7.5 22 L 7.5 20 L 11.1 20 L 11.1 13.7 C 7.4 13 5.4 9 6 2 Z | - M 7.7 3.6 L 16.3 3.6 L 16.2 6 L 7.8 6 Z"},
        {"anillos", QT_TRANSLATE_NOOP("mf::Iconos", "Anillos"), "~1.8 O 8.4 14.5 5.6 5.6 | ~1.8 O 15.6 14.5 5.6 5.6 | + M 6 3 L 10.8 3 L 12 5 L 8.4 8.8 L 4.8 5 Z"},
        {"corona", QT_TRANSLATE_NOOP("mf::Iconos", "Corona"), "+ M 2 7 L 7 11.5 L 12 4 L 17 11.5 L 22 7 L 20 18 L 4 18 Z | + R 4 19 16 2.4 0.6 | + O 12 3.6 1.5 1.5"},
        {"trofeo", QT_TRANSLATE_NOOP("mf::Iconos", "Trofeo"), "+ M 6.5 2.5 L 17.5 2.5 L 17.5 9 C 17.5 12.6 15.4 14.8 12.9 15.2 L 12.9 18.5 L 16.5 18.5 L 16.5 21.5 L 7.5 21.5 L 7.5 18.5 L 11.1 18.5 L 11.1 15.2 C 8.6 14.8 6.5 12.6 6.5 9 Z | ~1.6 M 6.5 4.8 L 2.8 4.8 C 2.8 8.6 4.2 10.6 7 11 M 17.5 4.8 L 21.2 4.8 C 21.2 8.6 19.8 10.6 17 11"},
        {"birrete", QT_TRANSLATE_NOOP("mf::Iconos", "Graduación"), "+ M 12 4 L 23 9 L 12 14 L 1 9 Z | + M 6 12.6 L 12 15.4 L 18 12.6 L 18 17 C 15.4 19.6 8.6 19.6 6 17 Z | ~1.3 M 21 10 L 21 16.5 | + O 21 17.4 1.3 1.6"},
        {"rayo", QT_TRANSLATE_NOOP("mf::Iconos", "Rayo"), "+ M 14 1.5 L 4.5 13.5 L 11 13.5 L 9.5 22.5 L 19.5 9.8 L 13 9.8 Z"},
        {"palomita", QT_TRANSLATE_NOOP("mf::Iconos", "Palomita"), "+ M 3 12.6 L 6 9.8 L 10 13.8 L 18.4 4.6 L 21.4 7.4 L 10.2 19.6 Z"},
        {"flecha", QT_TRANSLATE_NOOP("mf::Iconos", "Flecha"), "+ M 2 9.6 L 13 9.6 L 13 4 L 22.5 12 L 13 20 L 13 14.4 L 2 14.4 Z"},
        {"dialogo", QT_TRANSLATE_NOOP("mf::Iconos", "Globo de diálogo"), "+ R 1.8 3 20.4 14 3.4 | + M 6 16 L 6 22 L 12.5 16 Z"},
        {"picado", QT_TRANSLATE_NOOP("mf::Iconos", "Papel picado"), "+ M 2 3 L 22 3 L 22 17 L 20 20 L 18 17 L 16 20 L 14 17 L 12 20 L 10 17 L 8 20 L 6 17 L 4 20 L 2 17 Z | - O 12 8.5 1.5 2.6 | - O 12 13.5 1.5 2 | - O 9 11 2 1.3 | - O 15 11 2 1.3 | - M 5 6 L 6.4 8 L 5 10 L 3.6 8 Z | - M 19 6 L 20.4 8 L 19 10 L 17.6 8 Z | - O 5 13.6 1 1 | - O 19 13.6 1 1"},
    };
    return lista;
}

static QPainterPath leerParte(const QStringList &t, qsizetype i)
{
    QPainterPath c;
    auto n = [&] { return i < t.size() ? t[i++].toDouble() : 0.0; };
    auto punto = [&] { const double x = n(); return QPointF(x, n()); };
    while (i < t.size()) {
        const QString o = t[i++];
        if (o == u"M") {
            c.moveTo(punto());
        } else if (o == u"L") {
            c.lineTo(punto());
        } else if (o == u"C") {
            const QPointF a = punto(), b = punto();
            c.cubicTo(a, b, punto());
        } else if (o == u"Z") {
            c.closeSubpath();
        } else if (o == u"O") {
            const QPointF m = punto(), r = punto();
            c.addEllipse(m, r.x(), r.y());
        } else if (o == u"R") {
            const QPointF e = punto(), m = punto();
            const double r = n();
            c.addRoundedRect(QRectF(e, QSizeF(m.x(), m.y())), r, r);
        }
    }
    return c;
}

QPainterPath caminoIcono(const QString &id)
{
    static QMutex candado;
    static QHash<QString, QPainterPath> hechos;
    QMutexLocker l(&candado);
    if (const auto it = hechos.constFind(id); it != hechos.constEnd())
        return *it;
    QPainterPath r;
    for (const Icono &ic : iconos()) {
        if (id != QLatin1String(ic.id))
            continue;
        for (const QString &parte : QString::fromLatin1(ic.trazo).split(u'|')) {
            const QStringList t = parte.split(u' ', Qt::SkipEmptyParts);
            const QPainterPath c = leerParte(t, 1);
            if (t[0] == u"-") {
                r = r.subtracted(c);
            } else if (t[0].startsWith(u'~')) {
                QPainterPathStroker s;
                s.setWidth(QStringView(t[0]).sliced(1).toDouble());
                s.setCapStyle(Qt::RoundCap);
                s.setJoinStyle(Qt::RoundJoin);
                r = r.united(s.createStroke(c));
            } else {
                r = r.united(c);
            }
        }
        r.setFillRule(Qt::OddEvenFill);
        hechos.insert(id, r);
        break;
    }
    return r;
}

QString svgDeCamino(const QPainterPath &c)
{
    QString s;
    auto punto = [&](const QPainterPath::Element &e) {
        s += QString::number(e.x, 'f', 3) + u' ' + QString::number(e.y, 'f', 3) + u' ';
    };
    for (int i = 0; i < c.elementCount(); ++i) {
        const auto e = c.elementAt(i);
        if (e.isMoveTo())
            s += u'M';
        else if (e.isLineTo())
            s += u'L';
        else if (e.isCurveTo())
            s += u'C';
        punto(e);
    }
    return s;
}

} // namespace mf
