// SPDX-License-Identifier: GPL-3.0-or-later
#include "paseweb.h"
#include "medios/ff.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPolygonF>
#include <QTemporaryDir>

namespace mf {

static QString tr(const char *t) { return QCoreApplication::translate("PaseWeb", t); }

QJsonObject guionDelPase(const Proyecto &p)
{
    QJsonArray diapositivas, esperas, botones;
    QHash<QString, int> numeros;
    for (int i = 0; i < p.diapositivas.size(); ++i)
        numeros[p.diapositivas[i].id] = i;
    for (int i = 0; i < p.diapositivas.size(); ++i) {
        const Diapositiva &d = p.diapositivas[i];
        const qint64 inicio = p.inicio(i);
        diapositivas.append(aSegundos(inicio + p.solape(i)));
        if (d.espera && i + 1 < p.diapositivas.size())
            esperas.append(aSegundos(p.inicio(i + 1)));
        for (const Capa &c : d.capas) {
            const QSizeF n = tamanoNatural(p, d, c);
            if (c.accion.tipo == TipoAccion::Ninguna || !d.visible(c) || n.isEmpty())
                continue;
            QJsonObject b;
            switch (c.accion.tipo) {
            case TipoAccion::Ninguna: break;
            case TipoAccion::Siguiente: b["pasa"] = 1; break;
            case TipoAccion::Anterior: b["pasa"] = -1; break;
            case TipoAccion::IrA:
                if (!numeros.contains(c.accion.destino))
                    continue;
                b["va"] = numeros[c.accion.destino];
                break;
            case TipoAccion::Web:
                if (direccionSegura(c.accion.destino).isEmpty())
                    continue;
                b["web"] = direccionSegura(c.accion.destino);
                break;
            case TipoAccion::Pausa: b["pausa"] = true; break;
            }
            // Dónde está el botón a lo largo de la diapositiva; si no se mueve, basta una vez.
            constexpr qint64 cada = baseTiempo / 10;
            QJsonArray lugares;
            for (qint64 t = 0; t < d.duracion; t += cada) {
                const QPolygonF f = transformar(d, c, t, n, p.lienzo).map(QPolygonF(QRectF(0, 0, 1, 1)));
                QJsonArray puntos;
                for (int k = 0; k < 4; ++k) {
                    puntos.append(std::round(f[k].x() / p.lienzo.width() * 10000) / 10000);
                    puntos.append(std::round(f[k].y() / p.lienzo.height() * 10000) / 10000);
                }
                lugares.append(puntos);
            }
            if (std::all_of(lugares.begin(), lugares.end(), [&](const QJsonValue &v) { return v == lugares.first(); }))
                while (lugares.size() > 1)
                    lugares.removeLast();
            // Durante una transición manda la diapositiva que ya se ve más.
            b["desde"] = aSegundos(inicio + p.solape(i) / 2);
            b["hasta"] = aSegundos(inicio + d.duracion - p.solape(i + 1) / 2);
            b["inicio"] = aSegundos(inicio);
            b["lugares"] = lugares;
            botones.append(b);
        }
    }
    return {{"ancho", p.lienzo.width()}, {"alto", p.lienzo.height()}, {"diapositivas", diapositivas}, {"esperas", esperas}, {"botones", botones}};
}

ResultadoExportacion exportarPaseWeb(const Proyecto &p, const QString &ruta, const QString &nombre, const AjustesVideo &ajustes,
                                     QOffscreenSurface *superficie, const std::function<bool(double)> &avance)
{
    QTemporaryDir carpeta;
    const QString mp4 = carpeta.filePath(QStringLiteral("pase.mp4"));
    ResultadoExportacion r = exportar(p, mp4, ajustes, superficie, [&](double f) { return avance(f * 0.97); });
    if (!r.bien)
        return r;
    r.bien = false;
    try {
        QFile plantilla(QStringLiteral(":/pase.html")), video(mp4);
        if (!plantilla.open(QIODevice::ReadOnly) || !video.open(QIODevice::ReadOnly))
            throw ff::Error("No se pudo preparar la página");
        QString html = QString::fromUtf8(plantilla.readAll());
        // Dentro de un <script>, un «</» en los datos cerraría la etiqueta.
        QString guion = QString::fromUtf8(QJsonDocument(guionDelPase(p)).toJson(QJsonDocument::Compact));
        guion.replace(u'<', QLatin1String("\\u003c"));
        html.replace(QStringLiteral("@TITULO@"), nombre.toHtmlEscaped());
        html.replace(QStringLiteral("@VER@"), tr("Ver el pase").toHtmlEscaped());
        html.replace(QStringLiteral("@COMPLETA@"), tr("Pantalla completa").toHtmlEscaped());
        html.replace(QStringLiteral("@SEGUIR@"), tr("Toca para seguir").toHtmlEscaped());
        html.replace(QStringLiteral("@GUION@"), guion);
        const QString marca = QStringLiteral("@VIDEO@");
        const qsizetype corte = html.indexOf(marca);
        escribirArchivo(ruta, [&](QIODevice *f) {
            auto escribir = [&](const QByteArray &b) {
                if (f->write(b) != b.size())
                    throw ff::Error("No se pudo escribir en el lugar elegido");
            };
            escribir(html.left(corte).toUtf8());
            // En trozos: ningún navegador acepta un texto de cientos de megas de una sola pieza.
            while (!video.atEnd())
                escribir("<script type=\"text/plain\" class=\"v\">" + video.read(3 << 20).toBase64() + "</script>\n");
            escribir(html.mid(corte + marca.size()).toUtf8());
        });
        avance(1);
        r.bien = true;
    } catch (const std::exception &e) {
        r.error = QString::fromUtf8(e.what());
    }
    return r;
}

} // namespace mf
