// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QQmlEngine>
#include <QUrl>
#include <QVariantList>

class QFile;

namespace mf {

// Trae fotos de una nube propia (Nextcloud, ownCloud y cualquier otra con WebDAV) o de enlaces, y sube videos a esa nube.
// No necesita cuentas ni permisos de ninguna empresa. La contraseña vive solo mientras la app está abierta.
class Nube : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString servidor READ servidor NOTIFY cambio)
    Q_PROPERTY(QString usuario READ usuario NOTIFY cambio)
    Q_PROPERTY(bool conectada READ conectada NOTIFY cambio)
    Q_PROPERTY(bool ocupada READ ocupada NOTIFY cambio)
    Q_PROPERTY(double avance READ avance NOTIFY avanceCambio)
    Q_PROPERTY(QString error READ error NOTIFY cambio)
    Q_PROPERTY(QString carpeta READ carpeta NOTIFY cambio)     // la que se muestra, a partir de la inicial
    Q_PROPERTY(QVariantList archivos READ archivos NOTIFY cambio) // carpetas primero: nombre, carpeta, tamano, direccion
public:
    explicit Nube(QObject *padre = nullptr);
    ~Nube() override;

    QString servidor() const { return m_servidor; }
    QString usuario() const { return m_usuario; }
    bool conectada() const { return m_conectada; }
    bool ocupada() const { return m_respuesta != nullptr; }
    double avance() const { return m_avance; }
    QString error() const { return m_error; }
    QString carpeta() const;
    QVariantList archivos() const { return m_archivos; }

    Q_INVOKABLE void conectar(const QString &servidor, const QString &usuario, const QString &clave);
    Q_INVOKABLE void desconectar();
    Q_INVOKABLE void abrir(const QString &direccion);
    Q_INVOKABLE void subirNivel();
    Q_INVOKABLE void traer(const QStringList &direcciones); // de la nube conectada
    Q_INVOKABLE void traerEnlaces(const QString &texto);    // uno por renglón
    Q_INVOKABLE void enviar(const QUrl &archivo);           // a la carpeta que se muestra
    Q_INVOKABLE void cancelar();

    // El enlace para bajar el archivo, cuando el que se comparte abre una página. Vacío si no se puede usar.
    static QUrl enlaceDirecto(const QString &enlace);
    // Dónde se guarda lo que se trae.
    static QString destino();

signals:
    void cambio();
    void avanceCambio();
    void traidos(const QList<QUrl> &archivos);
    void enviado(const QString &nombre);

private:
    struct Pedido {
        QUrl url;
        bool conClave;
    };
    QNetworkRequest pedir(const QUrl &u, bool conClave) const;
    void listar(const QUrl &u);
    void siguiente();
    void seguir(QNetworkReply *r);
    void fallar(const QString &que);
    QString explicar(QNetworkReply *r) const;

    QNetworkAccessManager m_red;
    QNetworkReply *m_respuesta = nullptr;
    QString m_servidor, m_usuario, m_clave, m_error;
    QUrl m_raiz, m_actual;
    bool m_conectada = false;
    double m_avance = 0;
    QVariantList m_archivos;
    QList<Pedido> m_faltan;
    QList<QUrl> m_listos;
    qsizetype m_total = 0;
};

} // namespace mf
