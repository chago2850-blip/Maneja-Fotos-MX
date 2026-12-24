// SPDX-License-Identifier: GPL-3.0-or-later
#include "nube.h"

#include <QDir>
#include <QFile>
#include <QMimeDatabase>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QUrlQuery>
#include <QXmlStreamReader>

#include <algorithm>

namespace mf {

namespace {

// Solo con cifrado: por la conexión viajan la contraseña y las fotos. La propia máquina es la excepción.
bool segura(const QUrl &u)
{
    return u.isValid() && !u.host().isEmpty()
           && (u.scheme() == u"https" || (u.scheme() == u"http" && (u.host() == u"localhost" || u.host() == u"127.0.0.1")));
}

// Un nombre que mandó otra máquina no debe poder salirse de la carpeta.
QString nombreSeguro(QString n)
{
    static const QRegularExpression malos(QStringLiteral("[\\x00-\\x1f<>:\"/\\\\|?*]"));
    n.replace(malos, QStringLiteral("_"));
    while (n.startsWith(u'.') || n.startsWith(u' '))
        n.remove(0, 1);
    while (n.endsWith(u'.') || n.endsWith(u' '))
        n.chop(1);
    if (n.size() > 120)
        n = n.left(100) + n.right(20);
    return n.isEmpty() ? QStringLiteral("archivo") : n;
}

QString libre(const QString &carpeta, const QString &nombre)
{
    const QFileInfo i(carpeta + u'/' + nombre);
    QString r = i.filePath();
    for (int n = 2; QFile::exists(r); ++n)
        r = carpeta + u'/' + i.completeBaseName() + QStringLiteral(" (%1)").arg(n) + (i.suffix().isEmpty() ? QString() : u'.' + i.suffix());
    return r;
}

bool esMedio(const QString &tipo) { return tipo.startsWith(u"image/") || tipo.startsWith(u"video/") || tipo.startsWith(u"audio/"); }

} // namespace

Nube::Nube(QObject *padre) : QObject(padre)
{
    const QSettings s;
    m_servidor = s.value(QStringLiteral("nube/servidor")).toString();
    m_usuario = s.value(QStringLiteral("nube/usuario")).toString();
}

Nube::~Nube()
{
    if (m_respuesta) {
        m_respuesta->disconnect(this);
        m_respuesta->abort();
    }
}

QString Nube::destino()
{
    return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + QStringLiteral("/Maneja-Fotos-MX");
}

QString Nube::carpeta() const
{
    const QString r = m_actual.path().mid(m_raiz.path().size());
    return r.endsWith(u'/') ? r.chopped(1) : r;
}

QNetworkRequest Nube::pedir(const QUrl &u, bool conClave) const
{
    QNetworkRequest r(u);
    r.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Maneja-Fotos-MX"));
    r.setTransferTimeout(60000);
    if (conClave) {
        // Con la contraseña puesta no se sigue ningún desvío hacia otra máquina.
        r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
        r.setRawHeader("Authorization", "Basic " + (m_usuario + u':' + m_clave).toUtf8().toBase64());
    }
    return r;
}

void Nube::fallar(const QString &que)
{
    m_error = que;
    m_faltan.clear();
    m_total = 0;
    emit cambio();
}

QString Nube::explicar(QNetworkReply *r) const
{
    const int estado = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (estado == 401 || estado == 403)
        return tr("El servidor no aceptó el usuario o la contraseña.");
    if (estado == 404 || estado == 405)
        return tr("No se encontró nada en esa dirección.");
    if (estado == 507)
        return tr("Ya no hay espacio en tu nube.");
    if (r->error() == QNetworkReply::SslHandshakeFailedError)
        return tr("El certificado del servidor no es de confianza.");
    if (r->error() == QNetworkReply::InsecureRedirectError)
        return tr("El servidor quiso mandar la conexión a otro lugar.");
    if (r->error() == QNetworkReply::HostNotFoundError || r->error() == QNetworkReply::ConnectionRefusedError)
        return tr("No se encontró el servidor. Revisa la dirección y tu conexión.");
    if (r->error() == QNetworkReply::OperationCanceledError)
        return tr("El servidor tardó demasiado en contestar.");
    return tr("No se pudo completar: %1").arg(estado ? QString::number(estado) : r->errorString());
}

void Nube::seguir(QNetworkReply *r)
{
    m_respuesta = r;
    r->setParent(this);
    m_error.clear();
    m_avance = 0;
    emit avanceCambio();
    emit cambio();
}

void Nube::conectar(const QString &servidor, const QString &usuario, const QString &clave)
{
    if (ocupada())
        return;
    QString t = servidor.trimmed();
    if (!t.contains(QStringLiteral("://")))
        t.prepend(QStringLiteral("https://"));
    QUrl u(t, QUrl::StrictMode);
    u.setUserInfo({});
    u.setQuery(QString());
    u.setFragment({});
    if (!segura(u))
        return fallar(tr("La dirección debe empezar con https://"));
    m_servidor = servidor.trimmed();
    m_usuario = usuario.trimmed();
    m_clave = clave;
    // Con solo el nombre del servidor se supone Nextcloud; otra nube da su dirección WebDAV completa.
    QString ruta = u.path();
    while (ruta.endsWith(u'/'))
        ruta.chop(1);
    if (!ruta.contains(u"dav", Qt::CaseInsensitive))
        ruta += QStringLiteral("/remote.php/dav/files/") + m_usuario;
    u.setPath(ruta + u'/');
    m_raiz = u;
    m_conectada = false;
    listar(u);
}

void Nube::desconectar()
{
    cancelar();
    m_clave.clear();
    m_conectada = false;
    m_archivos.clear();
    m_error.clear();
    emit cambio();
}

void Nube::abrir(const QString &direccion)
{
    const QUrl u(direccion);
    if (!ocupada() && u.host() == m_raiz.host() && u.port() == m_raiz.port() && u.scheme() == m_raiz.scheme())
        listar(u);
}

void Nube::subirNivel()
{
    if (!ocupada() && m_actual != m_raiz)
        listar(m_actual.resolved(QUrl(QStringLiteral(".."))));
}

void Nube::listar(const QUrl &u)
{
    QNetworkRequest p = pedir(u, true);
    p.setRawHeader("Depth", "1");
    p.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/xml"));
    static const QByteArray cuerpo = "<?xml version=\"1.0\"?><d:propfind xmlns:d=\"DAV:\"><d:prop><d:resourcetype/><d:getcontentlength/>"
                                     "<d:getcontenttype/></d:prop></d:propfind>";
    QNetworkReply *r = m_red.sendCustomRequest(p, "PROPFIND", cuerpo);
    connect(r, &QNetworkReply::finished, this, [this, r, u] {
        r->deleteLater();
        m_respuesta = nullptr;
        if (r->error() != QNetworkReply::NoError)
            return fallar(explicar(r));
        struct Fila {
            QUrl url;
            bool carpeta = false;
            qint64 tamano = 0;
            QString tipo;
        };
        std::vector<Fila> filas;
        QXmlStreamReader x(r);
        constexpr auto dav = u"DAV:";
        bool conRaiz = false;
        while (!x.atEnd()) {
            if (x.readNext() != QXmlStreamReader::StartElement || x.namespaceUri() != dav)
                continue;
            if (x.name() == u"multistatus")
                conRaiz = true;
            else if (x.name() == u"response")
                filas.emplace_back();
            else if (filas.empty())
                continue;
            else if (x.name() == u"href" && filas.back().url.isEmpty())
                filas.back().url = u.resolved(QUrl(x.readElementText()));
            else if (x.name() == u"collection")
                filas.back().carpeta = true;
            else if (x.name() == u"getcontentlength")
                filas.back().tamano = x.readElementText().toLongLong();
            else if (x.name() == u"getcontenttype")
                filas.back().tipo = x.readElementText();
        }
        if (x.hasError() || !conRaiz)
            return fallar(tr("Esa dirección no contesta como una nube. Busca en sus ajustes la dirección «WebDAV»."));
        auto ruta = [](const QUrl &q) {
            const QString p = q.path();
            return p.endsWith(u'/') ? p.chopped(1) : p;
        };
        m_actual = u;
        if (!m_actual.path().endsWith(u'/'))
            m_actual.setPath(m_actual.path() + u'/');
        m_archivos.clear();
        const QMimeDatabase tipos;
        for (const Fila &f : filas) {
            // La primera es la misma carpeta; y nada de fuera del servidor.
            if (ruta(f.url) == ruta(m_actual) || f.url.host() != m_raiz.host())
                continue;
            const QString nombre = ruta(f.url).section(u'/', -1);
            const QString tipo = tipos.mimeTypeForFile(nombre, QMimeDatabase::MatchExtension).name();
            if (nombre.startsWith(u'.') || (!f.carpeta && !esMedio(f.tipo) && !esMedio(tipo)))
                continue;
            m_archivos.append(QVariantMap{{"nombre", nombre}, {"carpeta", f.carpeta}, {"tamano", f.tamano}, {"direccion", f.url.toString(QUrl::FullyEncoded)}});
        }
        std::stable_sort(m_archivos.begin(), m_archivos.end(), [](const QVariant &a, const QVariant &b) {
            const QVariantMap p = a.toMap(), q = b.toMap();
            if (p["carpeta"] != q["carpeta"])
                return p["carpeta"].toBool();
            return p["nombre"].toString().localeAwareCompare(q["nombre"].toString()) < 0;
        });
        if (!m_conectada) {
            m_conectada = true;
            QSettings s;
            s.setValue(QStringLiteral("nube/servidor"), m_servidor);
            s.setValue(QStringLiteral("nube/usuario"), m_usuario);
        }
        emit cambio();
    });
    seguir(r);
}

void Nube::traer(const QStringList &direcciones)
{
    if (ocupada() || direcciones.isEmpty())
        return;
    for (const QString &d : direcciones)
        if (const QUrl u(d); u.host() == m_raiz.host() && u.port() == m_raiz.port() && u.scheme() == m_raiz.scheme())
            m_faltan.append({u, true});
    m_total = m_faltan.size();
    m_listos.clear();
    siguiente();
}

QUrl Nube::enlaceDirecto(const QString &enlace)
{
    QUrl u(enlace.trimmed(), QUrl::StrictMode);
    if (!segura(u) || !u.userInfo().isEmpty())
        return {};
    const QString casa = u.host().toLower();
    QUrlQuery q(u);
    if (casa == u"dropbox.com" || casa.endsWith(u".dropbox.com")) {
        q.removeAllQueryItems(QStringLiteral("dl"));
        q.addQueryItem(QStringLiteral("dl"), QStringLiteral("1"));
        u.setQuery(q);
    } else if (casa == u"drive.google.com") {
        static const QRegularExpression id(QStringLiteral("/file/d/([\\w-]+)"));
        QString cual = id.match(u.path()).captured(1);
        if (cual.isEmpty())
            cual = q.queryItemValue(QStringLiteral("id"));
        if (!cual.isEmpty())
            u = QUrl(QStringLiteral("https://drive.google.com/uc?export=download&id=") + cual);
    } else {
        // Un archivo compartido desde Nextcloud: https://nube/s/clave
        static const QRegularExpression compartido(QStringLiteral("/s/\\w{8,}$"));
        if (compartido.match(u.path()).hasMatch())
            u.setPath(u.path() + QStringLiteral("/download"));
    }
    return u;
}

void Nube::traerEnlaces(const QString &texto)
{
    if (ocupada())
        return;
    static const QRegularExpression blancos(QStringLiteral("\\s+"));
    for (const QString &t : texto.split(blancos, Qt::SkipEmptyParts)) {
        const QUrl u = enlaceDirecto(t);
        if (u.isEmpty())
            return fallar(tr("Este enlace no se puede usar: %1").arg(t.left(60)));
        m_faltan.append({u, false});
    }
    m_total = m_faltan.size();
    m_listos.clear();
    if (m_total)
        siguiente();
}

void Nube::siguiente()
{
    if (m_faltan.isEmpty()) {
        const QList<QUrl> listos = std::exchange(m_listos, {});
        m_total = 0;
        emit cambio();
        if (!listos.isEmpty())
            emit traidos(listos);
        return;
    }
    const Pedido p = m_faltan.takeFirst();
    if (!QDir().mkpath(destino()))
        return fallar(tr("No se pudo escribir en la carpeta de imágenes."));
    // Se va guardando conforme llega: un video no cabe en la memoria.
    auto *f = new QTemporaryFile(destino() + QStringLiteral("/.descarga-XXXXXX"));
    if (!f->open()) {
        delete f;
        return fallar(tr("No se pudo escribir en la carpeta de imágenes."));
    }
    QNetworkReply *r = m_red.get(pedir(p.url, p.conClave));
    f->setParent(r);
    connect(r, &QNetworkReply::readyRead, this, [r, f] {
        if (r->error() == QNetworkReply::NoError && f->write(r->readAll()) < 0)
            r->abort();
    });
    connect(r, &QNetworkReply::downloadProgress, this, [this](qint64 van, qint64 son) {
        m_avance = (double(m_total - m_faltan.size() - 1) + (son > 0 ? double(van) / double(son) : 0)) / double(std::max<qsizetype>(1, m_total));
        emit avanceCambio();
    });
    connect(r, &QNetworkReply::finished, this, [this, r, f, p] {
        r->deleteLater();
        m_respuesta = nullptr;
        auto terminar = [&](const QString &que) {
            // Lo que ya llegó completo no se pierde.
            const QList<QUrl> listos = std::exchange(m_listos, {});
            fallar(que);
            if (!listos.isEmpty())
                emit traidos(listos);
        };
        if (r->error() != QNetworkReply::NoError)
            return terminar(f->error() != QFileDevice::NoError ? tr("No hay espacio para guardar lo que se trae.") : explicar(r));
        f->write(r->readAll());
        const QString tipo = r->header(QNetworkRequest::ContentTypeHeader).toString().section(u';', 0, 0).trimmed();
        if (tipo == u"text/html")
            return terminar(tr("Ese enlace abre una página y no un archivo. Comparte el archivo con permiso para cualquiera que tenga el enlace."));
        // El nombre: el que diga el servidor, o el de la dirección.
        QString nombre;
        const QString dice = QString::fromUtf8(r->rawHeader("Content-Disposition"));
        static const QRegularExpression largo(QStringLiteral("filename\\*=UTF-8''([^;]+)"), QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression corto(QStringLiteral("filename=\"?([^\";]+)"), QRegularExpression::CaseInsensitiveOption);
        if (const auto m = largo.match(dice); m.hasMatch())
            nombre = QUrl::fromPercentEncoding(m.captured(1).trimmed().toLatin1());
        else if (const auto m = corto.match(dice); m.hasMatch())
            nombre = m.captured(1);
        else
            nombre = p.url.path().section(u'/', -1);
        nombre = nombreSeguro(nombre);
        if (const QMimeDatabase tipos; QFileInfo(nombre).suffix().isEmpty())
            if (const QString s = tipos.mimeTypeForName(tipo).preferredSuffix(); !s.isEmpty())
                nombre += u'.' + s;
        const QString ruta = libre(destino(), nombre);
        const bool bien = f->flush() && f->error() == QFileDevice::NoError && f->rename(ruta);
        if (!bien)
            return terminar(tr("No hay espacio para guardar lo que se trae."));
        f->setAutoRemove(false);
        f->setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
        f->close();
        m_listos.append(QUrl::fromLocalFile(ruta));
        siguiente();
    });
    seguir(r);
}

void Nube::enviar(const QUrl &archivo)
{
    if (ocupada() || !m_conectada)
        return;
    auto *f = new QFile(archivo.isLocalFile() ? archivo.toLocalFile() : archivo.toString());
    if (!f->open(QIODevice::ReadOnly)) {
        delete f;
        return fallar(tr("No se pudo abrir el archivo."));
    }
    const QString nombre = archivo.fileName();
    // No se pisa un archivo que ya esté en la nube.
    QUrl u = m_actual;
    const QFileInfo i(nombre);
    QString libre = nombre;
    auto existe = [&](const QString &n) {
        return std::any_of(m_archivos.cbegin(), m_archivos.cend(), [&](const QVariant &v) { return v.toMap()["nombre"].toString() == n; });
    };
    for (int n = 2; existe(libre); ++n)
        libre = i.completeBaseName() + QStringLiteral(" (%1).").arg(n) + i.suffix();
    u.setPath(m_actual.path() + libre);
    QNetworkRequest p = pedir(u, true);
    p.setRawHeader("If-None-Match", "*");
    p.setTransferTimeout(0); // un video grande tarda, y el servidor contesta hasta el final
    QNetworkReply *r = m_red.put(p, f);
    f->setParent(r);
    connect(r, &QNetworkReply::uploadProgress, this, [this](qint64 van, qint64 son) {
        m_avance = son > 0 ? double(van) / double(son) : 0;
        emit avanceCambio();
    });
    connect(r, &QNetworkReply::finished, this, [this, r, libre] {
        r->deleteLater();
        m_respuesta = nullptr;
        if (r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 412)
            return fallar(tr("Ya hay un archivo con ese nombre en tu nube."));
        if (r->error() != QNetworkReply::NoError)
            return fallar(explicar(r));
        emit enviado(libre);
        listar(m_actual);
    });
    seguir(r);
}

void Nube::cancelar()
{
    m_faltan.clear();
    m_listos.clear();
    m_total = 0;
    if (QNetworkReply *r = std::exchange(m_respuesta, nullptr)) {
        r->disconnect(this);
        r->abort();
        r->deleteLater();
        emit cambio();
    }
}

} // namespace mf
