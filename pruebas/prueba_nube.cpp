// SPDX-License-Identifier: GPL-3.0-or-later
#include "nube.h"

#include <QDir>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

using namespace mf;

// Un servidor WebDAV mínimo, con una foto y una carpeta.
class Servidor : public QTcpServer {
public:
    QByteArray subido, autorizado = "Basic " + QByteArray("ana:cl\u00e1ve").toBase64();
    QStringList pedidos;
    bool desviar = false;

    Servidor()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *s = nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, this, [this, s] {
                QByteArray &b = m_llega[s];
                b += s->readAll();
                const qsizetype fin = b.indexOf("\r\n\r\n");
                if (fin < 0)
                    return;
                const QByteArray cabeza = b.left(fin).toLower();
                qsizetype largo = 0;
                for (const QByteArray &l : cabeza.split('\n'))
                    if (l.startsWith("content-length:"))
                        largo = l.mid(15).trimmed().toLongLong();
                if (b.size() < fin + 4 + largo)
                    return;
                contestar(s, b.left(fin), b.mid(fin + 4, largo));
                b.clear();
            });
            connect(s, &QTcpSocket::disconnected, this, [this, s] { m_llega.remove(s); s->deleteLater(); });
        });
        listen(QHostAddress::LocalHost);
    }

private:
    QHash<QTcpSocket *, QByteArray> m_llega;

    void contestar(QTcpSocket *s, const QByteArray &cabeza, const QByteArray &cuerpo)
    {
        const QList<QByteArray> linea = cabeza.left(cabeza.indexOf('\r')).split(' ');
        const QByteArray metodo = linea[0], ruta = linea[1];
        pedidos.append(QString::fromLatin1(metodo + ' ' + ruta));
        auto mandar = [s](const QByteArray &estado, const QByteArray &mas, const QByteArray &b) {
            s->write("HTTP/1.1 " + estado + "\r\nContent-Length: " + QByteArray::number(b.size()) + "\r\n" + mas + "\r\n" + b);
        };
        if (ruta.startsWith("/publica/"))
            return mandar("200 OK", "Content-Type: image/png\r\nContent-Disposition: attachment; filename=\"../../fuera.png\"\r\n", "PNG");
        if (ruta == "/pagina")
            return mandar("200 OK", "Content-Type: text/html; charset=utf-8\r\n", "<html>");
        if (!cabeza.contains(autorizado))
            return mandar("401 Unauthorized", "WWW-Authenticate: Basic realm=\"x\"\r\n", {});
        if (desviar)
            return mandar("302 Found", "Location: http://localhost:" + QByteArray::number(serverPort()) + "/otra\r\n", {});
        const QByteArray base = "/remote.php/dav/files/ana/";
        if (metodo == "PROPFIND" && ruta == base)
            return mandar("207 Multi-Status", "Content-Type: application/xml\r\n",
                          "<?xml version=\"1.0\"?><d:multistatus xmlns:d=\"DAV:\">"
                          "<d:response><d:href>" + base + "</d:href><d:propstat><d:prop><d:resourcetype><d:collection/></d:resourcetype></d:prop></d:propstat></d:response>"
                          "<d:response><d:href>" + base + "playa%20sol.jpg</d:href><d:propstat><d:prop><d:resourcetype/><d:getcontentlength>5</d:getcontentlength>"
                          "<d:getcontenttype>image/jpeg</d:getcontenttype></d:prop></d:propstat></d:response>"
                          "<d:response><d:href>" + base + "notas.txt</d:href><d:propstat><d:prop><d:resourcetype/></d:prop></d:propstat></d:response>"
                          "<d:response><d:href>https://otro.ejemplo/robo.jpg</d:href><d:propstat><d:prop><d:resourcetype/></d:prop></d:propstat></d:response>"
                          "<d:response><d:href>" + base + "Viaje/</d:href><d:propstat><d:prop><d:resourcetype><d:collection/></d:resourcetype></d:prop></d:propstat></d:response>"
                          "</d:multistatus>");
        if (metodo == "GET" && ruta == base + "playa%20sol.jpg")
            return mandar("200 OK", "Content-Type: image/jpeg\r\n", "FOTO!");
        if (metodo == "PUT") {
            subido = ruta.mid(base.size()) + '=' + cuerpo;
            return mandar("201 Created", {}, {});
        }
        mandar("404 Not Found", {}, {});
    }
};

class PruebaNube : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("Maneja-Fotos-MX"));
        QCoreApplication::setApplicationName(QStringLiteral("prueba-nube"));
    }

    void enlaces()
    {
        QCOMPARE(Nube::enlaceDirecto("https://www.dropbox.com/s/abc/foto.jpg?dl=0").toString(), "https://www.dropbox.com/s/abc/foto.jpg?dl=1");
        QCOMPARE(Nube::enlaceDirecto("https://drive.google.com/file/d/1A-b_C/view?usp=sharing").toString(), "https://drive.google.com/uc?export=download&id=1A-b_C");
        QCOMPARE(Nube::enlaceDirecto("https://nube.ejemplo.mx/s/AbCdEfGh12").toString(), "https://nube.ejemplo.mx/s/AbCdEfGh12/download");
        QCOMPARE(Nube::enlaceDirecto("https://ejemplo.mx/a.jpg").toString(), "https://ejemplo.mx/a.jpg");
        for (const char *malo : {"http://ejemplo.mx/a.jpg", "file:///etc/passwd", "ftp://x/y", "hola", "https://yo:clave@ejemplo.mx/a"})
            QVERIFY2(Nube::enlaceDirecto(malo).isEmpty(), malo);
    }

    void conectarTraerYSubir()
    {
        Servidor s;
        const QString casa = QStringLiteral("http://127.0.0.1:%1").arg(s.serverPort());
        Nube n;
        n.conectar(QStringLiteral("http://nube.ejemplo.mx"), "ana", "x");
        QVERIFY(!n.error().isEmpty() && !n.ocupada()); // sin cifrado, no
        n.conectar(casa, "ana", "mala");
        QTRY_VERIFY(!n.ocupada());
        QVERIFY(!n.conectada() && !n.error().isEmpty());
        n.conectar(casa, "ana", QString::fromUtf8("cl\u00e1ve"));
        QTRY_VERIFY(!n.ocupada());
        QVERIFY2(n.conectada(), qPrintable(n.error()));
        // Ni notas, ni archivos de otro servidor.
        QCOMPARE(n.archivos().size(), 2);
        QCOMPARE(n.archivos()[0].toMap()["nombre"].toString(), "Viaje");
        const QVariantMap foto = n.archivos()[1].toMap();
        QCOMPARE(foto["nombre"].toString(), "playa sol.jpg");

        QSignalSpy traidos(&n, &Nube::traidos);
        n.traer({foto["direccion"].toString(), QStringLiteral("https://otro.ejemplo/robo.jpg")});
        QTRY_COMPARE(traidos.size(), 1);
        const auto lista = traidos[0][0].value<QList<QUrl>>();
        QCOMPARE(lista.size(), 1);
        QFile f(lista[0].toLocalFile());
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), "FOTO!");
        QVERIFY(QFileInfo(f).fileName().startsWith(u"playa sol"));

        QSignalSpy enviado(&n, &Nube::enviado);
        n.enviar(lista[0]);
        QTRY_COMPARE(enviado.size(), 1);
        QVERIFY2(s.subido.endsWith("=FOTO!"), s.subido.constData());
        QTRY_VERIFY(!n.ocupada());

        // La contraseña no se va a otra máquina.
        s.desviar = true;
        n.abrir(casa + "/remote.php/dav/files/ana/Viaje/");
        QTRY_VERIFY(!n.ocupada());
        QVERIFY(!n.error().isEmpty());
        QVERIFY(!s.pedidos.last().contains(u"/otra"));
        QFile::remove(lista[0].toLocalFile());
    }

    void traerDeEnlaces()
    {
        Servidor s;
        const QString casa = QStringLiteral("http://127.0.0.1:%1").arg(s.serverPort());
        Nube n;
        QSignalSpy traidos(&n, &Nube::traidos);
        n.traerEnlaces(casa + "/publica/1\n\n" + casa + "/publica/2");
        QTRY_COMPARE(traidos.size(), 1);
        const auto lista = traidos[0][0].value<QList<QUrl>>();
        QCOMPARE(lista.size(), 2);
        for (const QUrl &u : lista) {
            // El nombre del servidor no saca el archivo de su carpeta.
            QCOMPARE(QFileInfo(u.toLocalFile()).absolutePath(), QFileInfo(Nube::destino()).absoluteFilePath());
            QVERIFY(QFile::remove(u.toLocalFile()));
        }
        n.traerEnlaces(casa + "/pagina");
        QTRY_VERIFY(!n.ocupada());
        QVERIFY(!n.error().isEmpty());
        QCOMPARE(traidos.size(), 1);
        QVERIFY(QDir(Nube::destino()).entryList({".descarga*"}, QDir::Files | QDir::Hidden).isEmpty());
    }
};

QTEST_GUILESS_MAIN(PruebaNube)
#include "prueba_nube.moc"
