// SPDX-License-Identifier: GPL-3.0-or-later
#include "archivo.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

#include <QtCore/private/qzipreader_p.h>
#include <QtCore/private/qzipwriter_p.h>

namespace mf {

namespace {
constexpr qint64 jsonMaximo = 256 * 1024 * 1024;
const QString nombreJson = QStringLiteral("proyecto.json");

QString tr(const char *s) { return QCoreApplication::translate("Archivo", s); }

// En Android los archivos elegidos por la persona llegan como content://, sin carpeta propia.
bool esUri(const QString &ruta) { return ruta.startsWith(u"content:"); }
QString carpetaDe(const QString &ruta) { return esUri(ruta) ? QString() : QFileInfo(ruta).absolutePath(); }
} // namespace

bool guardarProyecto(const Proyecto &p, const QString &ruta, QString *error)
{
    QBuffer memoria;
    memoria.open(QIODevice::WriteOnly);
    {
        QZipWriter zip(&memoria);
        zip.addFile(nombreJson, QJsonDocument(p.aJson(carpetaDe(ruta))).toJson());
        zip.close();
    }
    auto escribir = [&](auto &f) {
        return f.open(QIODevice::WriteOnly) && f.write(memoria.data()) == memoria.size();
    };
    bool bien;
    QString detalle;
    if (esUri(ruta)) {
        QFile f(ruta);
        bien = escribir(f) && f.flush();
        detalle = f.errorString();
    } else {
        QSaveFile f(ruta);
        bien = escribir(f) && f.commit();
        detalle = f.errorString();
    }
    if (!bien && error)
        *error = tr("No se pudo guardar el proyecto: %1").arg(detalle);
    return bien;
}

std::optional<Proyecto> abrirProyecto(const QString &ruta, QString *error)
{
    auto falla = [&](const QString &m) -> std::optional<Proyecto> {
        if (error)
            *error = m;
        return {};
    };
    QFile f(ruta);
    if (!f.open(QIODevice::ReadOnly))
        return falla(tr("No se pudo abrir el proyecto: %1").arg(f.errorString()));

    // Solo se lee proyecto.json y nunca se extrae nada al disco, así que un ZIP
    // con rutas maliciosas no puede escribir fuera de su lugar.
    QZipReader zip(&f);
    for (const QZipReader::FileInfo &i : zip.fileInfoList()) {
        if (i.filePath != nombreJson)
            continue;
        if (i.size > jsonMaximo)
            return falla(tr("El proyecto está dañado o es demasiado grande."));
        QJsonParseError e;
        const QJsonDocument d = QJsonDocument::fromJson(zip.fileData(nombreJson), &e);
        if (!d.isObject())
            return falla(tr("El proyecto está dañado: %1").arg(e.errorString()));
        return Proyecto::deJson(d.object(), carpetaDe(ruta), error);
    }
    return falla(tr("El archivo no es un proyecto de Maneja-Fotos-MX."));
}

QString huellaDe(const QString &ruta)
{
    QFile f(ruta);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    constexpr qint64 trozo = 256 * 1024;
    QCryptographicHash h(QCryptographicHash::Sha256);
    h.addData(QByteArray::number(f.size()));
    h.addData(f.read(trozo));
    if (f.size() > trozo && f.seek(std::max(trozo, f.size() - trozo)))
        h.addData(f.read(trozo));
    return QString::fromLatin1(h.result().toHex());
}

QStringList mediosPerdidos(const Proyecto &p)
{
    QStringList r;
    for (const Medio &m : p.medios)
        if (!QFileInfo::exists(m.ruta))
            r.append(m.id);
    return r;
}

int buscarPerdidos(Proyecto &p, const QString &carpeta)
{
    // Primero por tamaño y huella, que reconoce archivos renombrados.
    QMultiHash<qint64, Medio *> porTamano;
    for (const QString &id : mediosPerdidos(p)) {
        Medio *m = p.medio(id);
        porTamano.insert(m->bytes, m);
    }
    int hallados = 0;
    QDirIterator it(carpeta, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext() && !porTamano.isEmpty()) {
        const QFileInfo i = it.nextFileInfo();
        if (!porTamano.contains(i.size()))
            continue;
        const QString huella = huellaDe(i.filePath());
        for (Medio *m : porTamano.values(i.size())) {
            if (m->huella == huella) {
                m->ruta = i.absoluteFilePath();
                porTamano.remove(i.size(), m);
                ++hallados;
            }
        }
    }
    return hallados;
}

} // namespace mf
