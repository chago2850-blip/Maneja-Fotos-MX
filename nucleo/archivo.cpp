// SPDX-License-Identifier: GPL-3.0-or-later
#include "archivo.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

#include <QtCore/private/qzipreader_p.h>
#include <QtCore/private/qzipwriter_p.h>

namespace mf {

namespace {
constexpr qint64 jsonMaximo = 256 * 1024 * 1024;
const QString nombreJson = QStringLiteral("proyecto.json");
const QString nombrePase = QStringLiteral("pase.mfmx");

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

bool guardarRespaldo(const Proyecto &p, QIODevice *a, const std::function<bool(double)> &avance, QString *error)
{
    Proyecto copia = p;
    const QSet<QString> usados = p.mediosEnUso();
    copia.medios.removeIf([&](const Medio &m) { return !usados.contains(m.id); });
    qint64 total = 0, van = 0;
    for (const Medio &m : std::as_const(copia.medios))
        total += 2 * QFileInfo(m.ruta).size(); // cada archivo se lee dos veces
    const AvanceCopia sumar = [&](qint64 n) { return avance(double(van += n) / std::max<qint64>(1, total)); };

    EscritorZip zip(a);
    for (qsizetype i = 0; i < copia.medios.size(); ++i) {
        Medio &m = copia.medios[i];
        const QString nombre = QStringLiteral("medios/%1-%2").arg(i + 1, 3, 10, QLatin1Char('0')).arg(QFileInfo(m.ruta).fileName());
        if (!zip.agregarArchivo(nombre, m.ruta, sumar)) {
            if (error)
                *error = tr("No se pudo copiar %1 al respaldo.").arg(QFileInfo(m.ruta).fileName());
            return false;
        }
        m.ruta = nombre;
    }
    QBuffer memoria;
    memoria.open(QIODevice::WriteOnly);
    {
        QZipWriter pase(&memoria);
        pase.addFile(nombreJson, QJsonDocument(copia.aJson()).toJson());
        pase.close();
    }
    if (zip.agregar(nombrePase, memoria.data()) && zip.cerrar())
        return true;
    if (error)
        *error = tr("No se pudo guardar el respaldo: %1").arg(a->errorString());
    return false;
}

static bool contienePase(const LectorZip &zip)
{
    const auto &e = zip.entradas();
    return zip.valido() && std::any_of(e.begin(), e.end(), [](const auto &x) { return x.nombre == nombrePase; });
}

bool esRespaldo(const QString &ruta)
{
    QFile f(ruta);
    return f.open(QIODevice::ReadOnly) && contienePase(LectorZip(&f));
}

QString restaurarRespaldo(QIODevice *de, const QString &carpeta, QString *error)
{
    auto falla = [&](const QString &m) {
        if (error)
            *error = m;
        return QString();
    };
    LectorZip zip(de);
    if (!contienePase(zip))
        return falla(tr("El archivo no es un respaldo de Maneja-Fotos-MX."));
    if (!QDir().mkpath(carpeta + QStringLiteral("/medios")))
        return falla(tr("No se pudo crear la carpeta del respaldo."));
    // Solo se escriben el pase y archivos sueltos de «medios»: ningún nombre puede salirse de la carpeta.
    static const QRegularExpression permitido(QStringLiteral("^medios/[^/\\\\:]+$"));
    for (const LectorZip::Entrada &e : zip.entradas()) {
        if (e.nombre != nombrePase && (!permitido.match(e.nombre).hasMatch() || e.nombre.endsWith(u"/..")))
            continue;
        QFile f(carpeta + u'/' + e.nombre);
        if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly) || !zip.extraer(e, &f, {}) || !f.flush())
            return falla(tr("El respaldo está dañado o no hay espacio: no se pudo recuperar %1.").arg(e.nombre));
    }
    return carpeta + u'/' + nombrePase;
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
