// SPDX-License-Identifier: GPL-3.0-or-later
#include "editor.h"
#include "medios/lectores.h"
#include "medios/ritmo.h"
#include "medios/sonidos.h"
#include "nucleo/archivo.h"
#include "nucleo/plantillas.h"
#include "nucleo/titulos.h"
#include "render/compositor.h"
#include "render/iconos.h"
#include "render/paseweb.h"

#include <QCoreApplication>
#include <QDesktopServices>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QMimeDatabase>
#include <QtCore/private/qandroidextras_p.h>
#endif
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPermissions>
#include <QPolygonF>
#include <QRegularExpression>
#include <QRandomGenerator>
#include <QSettings>
#include <QStandardPaths>
#include <QThreadPool>

#include <cmath>

namespace mf {

static Editor *laInstancia = nullptr;

Editor::Editor(QObject *padre) : QObject(padre), m_miniaturas(new Miniaturas)
{
    laInstancia = this;
    m_carpetaAuto = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(m_carpetaAuto);
    leerTemas();
    m_transiciones = QJsonDocument::fromJson(QSettings().value(QStringLiteral("transiciones")).toString().toUtf8()).array();
    m_p = Proyecto::nuevo();
    m_autoguardado.setSingleShot(true);
    m_autoguardado.setInterval(4000);
    connect(&m_autoguardado, &QTimer::timeout, this, &Editor::autoguardar);
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
        // Android puede cerrar la app en cuanto deja de verse.
        if (movil() && s != Qt::ApplicationActive) {
            pausar();
            if (m_modificado)
                autoguardar();
        }
    });
    m_hayRecuperacion = QFileInfo::exists(m_carpetaAuto + QStringLiteral("/recuperacion.mfmx"));
    refrescar();
}

Editor::~Editor()
{
    m_reproductor.detener();
    m_grabador.detener();
    QThreadPool::globalInstance()->waitForDone(); // las tareas avisan a este objeto al terminar
    laInstancia = nullptr;
}

Editor *Editor::create(QQmlEngine *motor, QJSEngine *)
{
    Editor *e = instancia();
    QJSEngine::setObjectOwnership(e, QJSEngine::CppOwnership);
    motor->addImageProvider(QStringLiteral("mini"), e->m_miniaturas); // el motor se queda con él
    return e;
}

Editor *Editor::instancia() { return laInstancia; }

bool Editor::movil()
{
#ifdef Q_OS_ANDROID
    return true;
#else
    static const bool simular = qEnvironmentVariableIsSet("MFMX_MOVIL"); // para probar la interfaz táctil en escritorio
    return simular;
#endif
}

QString Editor::rutaDe(const QUrl &u) { return u.isLocalFile() ? u.toLocalFile() : u.toString(); }

QString Editor::reloj(double s)
{
    const int decimas = int(std::floor(std::max(0.0, s) * 10 + 1e-6));
    const int h = decimas / 36000, m = decimas / 600 % 60;
    const QString resto = QStringLiteral("%1:%2.%3").arg(m, h ? 2 : 1, 10, QLatin1Char('0')).arg(decimas / 10 % 60, 2, 10, QLatin1Char('0')).arg(decimas % 10);
    return h ? QStringLiteral("%1:%2").arg(h).arg(resto) : resto;
}

QString Editor::titulo() const
{
    return m_ruta.isEmpty() ? tr("Pase sin título") : QFileInfo(m_ruta).completeBaseName();
}

// ---------------------------------------------------------------- Listas para la interfaz

QVariantList Editor::listaTransiciones()
{
    QVariantList r;
    for (const TipoTransicion &t : mf::transiciones())
        r.append(QVariantMap{{"id", QLatin1String(t.id)}, {"nombre", QCoreApplication::translate("Transiciones", t.nombre)}});
    return r;
}

QVariantList Editor::listaMovimientos()
{
    auto m = [](const char *id, const QString &nombre) { return QVariantMap{{"id", QLatin1String(id)}, {"nombre", nombre}}; };
    return {m("quieto", tr("Quieto")),        m("acercar", tr("Acercar")),         m("alejar", tr("Alejar")),
            m("izquierda", tr("A la izquierda")), m("derecha", tr("A la derecha")), m("arriba", tr("Hacia arriba")),
            m("abajo", tr("Hacia abajo")),    m("recorrer", tr("Recorrer panorámica")), m("arco", tr("En arco")),
            m("balanceo", tr("Balanceo")),    m("aparecer", tr("Aparecer"))};
}

QStringList Editor::fuentes()
{
    // Solo las incluidas: así un proyecto se ve igual en cualquier equipo.
    return {"Bricolage Grotesque", "Figtree", "Fraunces", "Playfair Display", "Anton", "Caveat", "Pacifico"};
}

// ---------------------------------------------------------------- Cambios

Diapositiva *Editor::d() { return m_actual >= 0 && m_actual < cuenta() ? &m_p.diapositivas[m_actual] : nullptr; }

Capa *Editor::c()
{
    Diapositiva *x = d();
    return x && m_capa >= 0 && m_capa < x->capas.size() ? &x->capas[m_capa] : nullptr;
}

const Capa *Editor::c() const
{
    if (m_actual < 0 || m_actual >= cuenta())
        return nullptr;
    const auto &capas = m_p.diapositivas.at(m_actual).capas;
    return m_capa >= 0 && m_capa < capas.size() ? &capas.at(m_capa) : nullptr;
}

void Editor::tocar(const QString &grupo)
{
    // Arrastrar un control produce muchos cambios seguidos; se deshacen juntos.
    const bool junto = !grupo.isEmpty() && grupo == m_grupo && m_relojGrupo.isValid() && m_relojGrupo.elapsed() < 900;
    if (!junto) {
        m_atras.append(m_p);
        if (m_atras.size() > 300)
            m_atras.removeFirst();
    }
    m_adelante.clear();
    m_grupo = grupo;
    m_relojGrupo.start();
}

void Editor::cambiado()
{
    m_modificado = true;
    m_autoguardado.start();
    refrescar();
    emit archivoCambio();
    if (m_reproductor.activo())
        sonar();
}

void Editor::refrescar()
{
    m_actual = std::clamp(m_actual, cuenta() ? 0 : -1, cuenta() - 1);
    const int capas = m_actual < 0 ? 0 : int(m_p.diapositivas[m_actual].capas.size());
    m_capa = std::clamp(m_capa, capas ? 0 : -1, capas - 1);
    m_posicion = std::clamp<qint64>(m_posicion, 0, m_p.duracion());
    m_miniaturas->fijar(m_p, d() ? d()->id : QString());

    const QStringList faltan = mediosPerdidos(m_p);
    m_idsPerdidos = QSet<QString>(faltan.begin(), faltan.end());
    m_perdidos = int(faltan.size());

    QHash<QString, QString> nombres;
    for (const TipoTransicion &t : mf::transiciones())
        nombres[QLatin1String(t.id)] = QCoreApplication::translate("Transiciones", t.nombre);
    nombres[QStringLiteral("propia")] = tr("Tu transición");
    QList<Modelo::Fila> filas;
    QHash<QString, std::pair<Diapositiva, int>> revisiones;
    const QList<qint64> inicios = m_p.inicios();
    for (int i = 0; i < cuenta(); ++i) {
        const Diapositiva &x = m_p.diapositivas[i];
        auto r = m_revisiones.value(x.id, {x, 0});
        if (r.first != x)
            r = {x, r.second + 1};
        revisiones[x.id] = r;
        bool falta = false, video = false;
        size_t datos = 0; // los textos automáticos cambian aunque la diapositiva siga igual
        for (const Capa &k : x.capas) {
            if (k.texto.contenido.contains(u'{'))
                datos = qHash(textoResuelto(m_p, x, k.texto.contenido), datos);
            falta |= m_idsPerdidos.contains(k.medio);
            video |= k.tipo == TipoCapa::Video;
        }
        filas.append({x.id, {{"nombre", x.nombre},
                             {"duracion", aSegundos(x.duracion)},
                             {"inicio", aSegundos(inicios[i])},
                             {"transicion", x.transicion.tipo},
                             {"nombreTransicion", x.transicion.propia && x.transicion.tipo == u"propia" && !x.transicion.propia->nombre.isEmpty()
                                                       ? x.transicion.propia->nombre : nombres.value(x.transicion.tipo, x.transicion.tipo)},
                             {"solape", aSegundos(m_p.solape(i))},
                             {"falta", falta},
                             {"video", video},
                             {"mini", QStringLiteral("image://mini/%1/%2-%3x%4-%5-%6").arg(x.id).arg(r.second).arg(m_p.lienzo.width()).arg(m_p.lienzo.height()).arg(falta).arg(datos)}}});
    }
    m_revisiones = revisiones;
    m_diapositivas.sincronizar(filas);

    filas.clear();
    if (m_actual >= 0) {
        for (const Capa &k : m_p.diapositivas[m_actual].capas) {
            const char *tipos[] = {"imagen", "video", "texto", "color", "grupo", "ajuste"};
            const Diapositiva &esta = m_p.diapositivas[m_actual];
            filas.append({k.id, {{"nombre", nombreDe(k)}, {"tipo", QLatin1String(k.texto.icono.isEmpty() ? tipos[int(k.tipo)] : "icono")}, {"visible", k.visible},
                                 {"nivel", int(esta.grupos(k).size())},
                                 {"mascara", esta.esMascara(k)},
                                 {"falta", m_idsPerdidos.contains(k.medio)}}});
        }
    }
    m_capas.sincronizar(filas);

    emit proyectoCambio();
    emit seleccionCambio();
    emit fichaCambio();
    emit posicionCambio();
    emit muestraCambio();
}

void Editor::deshacer()
{
    if (m_atras.isEmpty())
        return;
    m_adelante.append(m_p);
    m_p = m_atras.takeLast();
    m_grupo.clear();
    cambiado();
}

void Editor::rehacer()
{
    if (m_adelante.isEmpty())
        return;
    m_atras.append(m_p);
    m_p = m_adelante.takeLast();
    m_grupo.clear();
    cambiado();
}

// ---------------------------------------------------------------- Archivo

void Editor::cargar(const Proyecto &p, const QString &ruta)
{
    pausar();
    m_almacen.olvidarVideos();
    m_p = p;
    m_ruta = ruta;
    m_atras.clear();
    m_adelante.clear();
    m_revisiones.clear();
    m_modificado = false;
    m_actual = m_capa = -1;
    m_instante = 0;
    m_posicion = 0;
    m_editando = true;
    m_autoguardado.stop();
    refrescar();
    emit archivoCambio();
}

void Editor::nuevo()
{
    descartarRecuperacion();
    cargar(Proyecto::nuevo(), {});
}

bool Editor::abrir(const QUrl &archivo)
{
    const QString ruta = rutaDe(archivo);
    if (esRespaldo(ruta)) {
        abrirRespaldo(ruta);
        return true;
    }
    QString error;
    const auto p = abrirProyecto(ruta, &error);
    if (!p) {
        emit aviso(error, true);
        return false;
    }
    descartarRecuperacion();
    cargar(*p, ruta);
    if (soloLectura())
        emit aviso(tr("Este proyecto se hizo con una versión más nueva. Puedes verlo y exportarlo, pero no guardarlo."), true);
    else if (m_perdidos)
        emit aviso(tr("No se encontraron %n archivo(s) de este pase.", nullptr, m_perdidos), true);
    return true;
}

bool Editor::guardar() { return !m_ruta.isEmpty() && guardarComo(m_ruta.startsWith(u"content:") ? QUrl(m_ruta) : QUrl::fromLocalFile(m_ruta)); }

// Una ruta que todavía no existe: «Boda», «Boda 2», «Boda 3»…
static QString rutaLibre(const QString &ruta)
{
    QString r = ruta;
    for (int n = 2; QFileInfo::exists(r); ++n)
        r = ruta + u' ' + QString::number(n);
    return r;
}

void Editor::abrirRespaldo(const QString &ruta)
{
    // En la computadora queda junto al respaldo, a la vista; en el teléfono, dentro de la app.
    const QFileInfo i(ruta);
    const bool uri = ruta.startsWith(u"content:");
    const QString carpeta = uri ? m_carpetaAuto + QStringLiteral("/medios/") + nuevoId()
                                : rutaLibre(i.absolutePath() + u'/' + i.completeBaseName());
    ++m_importando;
    emit importacionCambio();
    QThreadPool::globalInstance()->start([this, ruta, carpeta, uri] {
        QFile f(ruta);
        QString error, pase;
        if (f.open(QIODevice::ReadOnly))
            pase = restaurarRespaldo(&f, carpeta, &error);
        else
            error = f.errorString();
        QMetaObject::invokeMethod(this, [this, pase, error, uri] {
            --m_importando;
            emit importacionCambio();
            if (pase.isEmpty()) {
                emit aviso(error, true);
                return;
            }
            if (!abrir(QUrl::fromLocalFile(pase)) || !uri)
                return;
            // Esa carpeta no se puede ver desde otras apps: el pase se guarda donde la persona elija.
            m_ruta.clear();
            m_modificado = true;
            emit archivoCambio();
        });
    });
}

bool Editor::guardarComo(const QUrl &archivo)
{
    if (soloLectura()) {
        emit aviso(tr("Este proyecto se hizo con una versión más nueva y no se puede guardar aquí."), true);
        return false;
    }
    QString ruta = rutaDe(archivo);
    if (!ruta.startsWith(u"content:") && QFileInfo(ruta).suffix().isEmpty())
        ruta += QStringLiteral(".mfmx");
    QString error;
    if (!guardarProyecto(m_p, ruta, &error)) {
        emit aviso(error, true);
        return false;
    }
    m_ruta = ruta;
    m_modificado = false;
    descartarRecuperacion();
    emit archivoCambio();
    return true;
}

void Editor::autoguardar()
{
    m_autoguardado.stop();
    if (soloLectura())
        return;
    QString error;
    if (guardarProyecto(m_p, m_carpetaAuto + QStringLiteral("/recuperacion.mfmx"), &error))
        QSettings().setValue("recuperacion/ruta", m_ruta);
    else
        qWarning("Autoguardado: %s", qPrintable(error));
}

void Editor::recuperar()
{
    QString error;
    const auto p = abrirProyecto(m_carpetaAuto + QStringLiteral("/recuperacion.mfmx"), &error);
    m_hayRecuperacion = false;
    if (!p) {
        emit aviso(error, true);
        emit archivoCambio();
        return;
    }
    cargar(*p, QSettings().value("recuperacion/ruta").toString());
    m_modificado = true;
    emit archivoCambio();
}

void Editor::descartarRecuperacion()
{
    m_autoguardado.stop();
    QFile::remove(m_carpetaAuto + QStringLiteral("/recuperacion.mfmx"));
    if (m_hayRecuperacion) {
        m_hayRecuperacion = false;
        emit archivoCambio();
    }
}

// ---------------------------------------------------------------- Importar

// Los archivos de Android llegan como content:// y el permiso se pierde al cerrar la app,
// así que se copian a su carpeta privada.
QString Editor::traerALaApp(const QUrl &u) const
{
    if (u.isLocalFile())
        return QFileInfo(u.toLocalFile()).absoluteFilePath();
    QFile de(u.toString());
    if (!de.open(QIODevice::ReadOnly))
        return {};
    const QString carpeta = m_carpetaAuto + QStringLiteral("/medios");
    QDir().mkpath(carpeta);
    QString nombre = QFileInfo(u.toString()).fileName();
    nombre.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
    QFile a(carpeta + u'/' + nuevoId() + u'-' + nombre);
    if (!a.open(QIODevice::WriteOnly))
        return {};
    while (true) {
        const QByteArray trozo = de.read(1 << 20);
        if (trozo.isEmpty())
            break;
        if (a.write(trozo) != trozo.size()) {
            a.remove();
            return {};
        }
    }
    return a.fileName();
}

void Editor::leerArchivos(const QList<QUrl> &archivos, const std::function<void(const QList<Medio> &)> &alTerminar)
{
    if (archivos.isEmpty())
        return;
    m_importando += int(archivos.size());
    emit importacionCambio();
    QThreadPool::globalInstance()->start([this, archivos, alTerminar] {
        QList<Medio> medios;
        QStringList errores;
        for (const QUrl &u : archivos) {
            QString error;
            const QString ruta = traerALaApp(u);
            if (ruta.isEmpty())
                errores.append(tr("No se pudo leer %1").arg(u.fileName()));
            else if (const auto m = analizarMedio(ruta, &error))
                medios.append(*m);
            else
                errores.append(error);
            QMetaObject::invokeMethod(this, [this] {
                --m_importando;
                emit importacionCambio();
            });
        }
        QMetaObject::invokeMethod(this, [this, medios, errores, alTerminar] {
            if (!medios.isEmpty())
                alTerminar(medios);
            if (!errores.isEmpty())
                emit aviso(errores.size() == 1 ? errores.first()
                                               : tr("%1 archivos no se pudieron usar. El primero: %2").arg(errores.size()).arg(errores.first()), true);
        });
    });
}

Capa Editor::capaDe(const Medio &m)
{
    // El mismo archivo usado varias veces se registra una sola.
    QString id = m.id;
    bool existe = false;
    for (const Medio &otro : std::as_const(m_p.medios)) {
        if (otro.ruta == m.ruta && otro.huella == m.huella) {
            id = otro.id;
            existe = true;
        }
    }
    if (!existe)
        m_p.medios.append(m);
    Capa c;
    c.id = nuevoId();
    c.medio = id;
    c.tipo = m.tipo == TipoMedio::Video ? TipoCapa::Video : TipoCapa::Imagen;
    return c;
}

void Editor::importar(const QList<QUrl> &archivos)
{
    if (archivos.size() == 1 && archivos.first().path().endsWith(u".mfmx", Qt::CaseInsensitive)) {
        abrir(archivos.first());
        return;
    }
    leerArchivos(archivos, [this](const QList<Medio> &medios) {
        tocar();
        const int primera = cuenta();
        for (const Medio &m : medios) {
            if (m.tipo == TipoMedio::Audio) {
                PistaAudio a;
                a.id = nuevoId();
                a.medio = capaDe(m).medio;
                m_p.audio = {a};
                continue;
            }
            Diapositiva n;
            n.id = nuevoId();
            n.nombre = QFileInfo(m.ruta).completeBaseName();
            if (m.tipo == TipoMedio::Video)
                n.duracion = std::max<qint64>(baseTiempo / 2, m.duracion);
            n.capas.append(capaDe(m));
            m_p.diapositivas.append(n);
        }
        if (cuenta() > primera) {
            m_actual = primera;
            m_capa = 0;
            m_posicion = m_p.inicio(primera) + m_p.solape(primera);
        }
        cambiado();
    });
}

void Editor::importarCapas(const QList<QUrl> &archivos)
{
    leerArchivos(archivos, [this](const QList<Medio> &medios) {
        if (!d())
            return;
        tocar();
        for (const Medio &m : medios) {
            if (m.tipo == TipoMedio::Audio)
                continue;
            Capa k = capaDe(m);
            k.encaje = Encaje::Contener;
            k.escala.fijar(0.6);
            d()->capas.append(k);
        }
        m_capa = int(d()->capas.size()) - 1;
        cambiado();
    });
}

void Editor::importarMusica(const QUrl &archivo, bool otraPista)
{
    leerArchivos({archivo}, [this, otraPista](const QList<Medio> &medios) {
        const Medio &m = medios.first();
        if (!m.tieneAudio) {
            emit aviso(tr("Ese archivo no tiene sonido."), true);
            return;
        }
        tocar();
        const QString medio = capaDe(m).medio;
        if (otraPista || m_p.audio.isEmpty()) {
            PistaAudio a;
            a.id = nuevoId();
            // Una pista nueva empieza donde está el cursor, salvo la primera, que es la música de todo el pase.
            if (!m_p.audio.isEmpty()) {
                a.inicio = m_posicion;
                a.subida = a.bajada = baseTiempo / 5;
            }
            m_p.audio.append(a);
            m_pista = int(m_p.audio.size()) - 1;
        }
        PistaAudio &a = m_p.audio[pistaActual()];
        a.medio = medio;
        a.entrada = a.salida = 0;
        cambiado();
    });
}

void Editor::buscarPerdidos(const QUrl &carpeta)
{
    tocar();
    const int n = mf::buscarPerdidos(m_p, rutaDe(carpeta));
    if (!n) {
        m_atras.removeLast();
        emit aviso(tr("En esa carpeta no están los archivos que faltan."), true);
        return;
    }
    m_almacen.olvidarVideos();
    cambiado();
    emit aviso(m_perdidos ? tr("Se encontraron %1; aún faltan %2.").arg(n).arg(m_perdidos) : tr("Se encontraron todos los archivos."), m_perdidos > 0);
}

// ---------------------------------------------------------------- Selección y tiempo

std::pair<Proyecto, qint64> Editor::muestra() const
{
    if (!m_editando || m_actual < 0)
        return {m_p, m_posicion};
    Proyecto p = m_p;
    p.diapositivas = {m_p.diapositivas[m_actual]};
    return {p, std::clamp<qint64>(m_instante, 0, p.diapositivas[0].duracion - 1)};
}

void Editor::elegirDiapositiva(int i)
{
    if (i < 0 || i >= cuenta())
        return;
    pausar();
    m_editando = true;
    if (i != m_actual) {
        m_actual = i;
        m_capa = int(m_p.diapositivas[i].capas.size()) - 1;
        m_instante = 0;
    }
    m_posicion = m_p.inicio(i) + m_p.solape(i);
    refrescar();
}

void Editor::elegirCapa(int i)
{
    if (i == m_capa && m_editando)
        return;
    pausar();
    m_editando = true;
    m_capa = i;
    // Un título se elige para verlo: si en este momento aún no entra, se pasa a uno en que ya está.
    if (const Capa *k = c(); k && k->tipo == TipoCapa::Texto && !k->animada()) {
        m_instante = momentoVisible(*d(), *k);
        m_posicion = m_p.inicio(m_actual) + std::min(m_instante, d()->duracion - 1);
    }
    refrescar();
}

void Editor::fijarInstante(double segundos)
{
    const Diapositiva *x = d();
    if (!x)
        return;
    pausar();
    m_instante = std::clamp<qint64>(desdeSegundos(segundos), 0, x->duracion);
    // Cerca de una clave se queda en ella, para no crear otra pegada por accidente.
    if (const Capa *k = std::as_const(*this).c())
        for (const qint64 t : k->instantes())
            if (std::abs(t - m_instante) <= baseTiempo / 40)
                m_instante = t;
    m_editando = true;
    m_posicion = m_p.inicio(m_actual) + std::min(m_instante, x->duracion - 1);
    emit fichaCambio();
    emit posicionCambio();
    emit muestraCambio();
}

void Editor::editarAqui()
{
    if (!m_editando && m_actual >= 0)
        fijarInstante(aSegundos(m_posicion - m_p.inicio(m_actual)));
}

void Editor::ponerValor(Animable &a, double v, bool animada)
{
    if (!std::isfinite(v))
        return;
    if (!animada) {
        a.fijar(v);
        return;
    }
    if (!a.animado()) {
        if (a.inicial() == v)
            return;
        a.animar(a.inicial(), a.inicial(), d()->duracion);
    }
    a.ponerEn(m_instante, v);
}

void Editor::agregarClave()
{
    if (!c() || !c()->animada())
        return;
    tocar();
    c()->cadaAnimable([this](Animable &a) {
        if (a.animado())
            a.ponerEn(m_instante, a.en(m_instante));
    });
    cambiado();
}

void Editor::quitarClave()
{
    if (!c() || !c()->instantes().contains(m_instante))
        return;
    tocar();
    c()->cadaAnimable([this](Animable &a) { a.quitarEn(m_instante); });
    cambiado();
}

void Editor::moverClave(double a)
{
    if (!c())
        return;
    const qint64 destino = std::clamp<qint64>(desdeSegundos(a), 0, d()->duracion);
    const auto lista = c()->instantes();
    if (!lista.contains(m_instante) || lista.contains(destino))
        return;
    tocar(c()->id + QStringLiteral("clave"));
    c()->cadaAnimable([&](Animable &x) { x.moverClave(m_instante, destino); });
    m_instante = destino;
    cambiado();
}

void Editor::cambiarCurva(int curva)
{
    if (!c())
        return;
    tocar();
    c()->cadaAnimable([&](Animable &a) { a.curvaEn(m_instante, Curva(std::clamp(curva, 0, cuantasCurvas - 1))); });
    cambiado();
}

QVariantList Editor::listaCurvas()
{
    return {tr("Suave"), tr("Constante"), tr("Arranca lento"), tr("Frena al final"), tr("Rebota"), tr("Elástica"), tr("De golpe")};
}

void Editor::copiarAspecto()
{
    if (const Capa *k = std::as_const(*this).c()) {
        m_aspecto = *k;
        m_duracionAspecto = d()->duracion;
        emit fichaCambio();
    }
}

void Editor::pegarAspecto(bool enTodas)
{
    if (!m_aspecto || !d())
        return;
    tocar();
    auto pegar = [this](Capa &k, qint64 dura) {
        Capa o = *m_aspecto;
        o.cadaAnimable([&](Animable &a) { a.reescalar(m_duracionAspecto, dura); });
        k.x = o.x;
        k.y = o.y;
        k.escala = o.escala;
        k.giro = o.giro;
        k.opacidad = o.opacidad;
        k.inclinaX = o.inclinaX;
        k.inclinaY = o.inclinaY;
        k.sesgoX = o.sesgoX;
        k.sesgoY = o.sesgoY;
        k.reglas = o.reglas;
        k.trayectoriaCurva = o.trayectoriaCurva;
        k.ajustes = o.ajustes;
        k.silueta = o.silueta;
        k.fusion = o.fusion;
        k.encaje = o.encaje;
    };
    if (enTodas) {
        // A la primera capa del mismo tipo de cada diapositiva.
        for (Diapositiva &x : m_p.diapositivas)
            for (Capa &k : x.capas)
                if (k.tipo == m_aspecto->tipo) {
                    pegar(k, x.duracion);
                    break;
                }
    } else if (c()) {
        pegar(*c(), d()->duracion);
    }
    cambiado();
}

void Editor::reproducir()
{
    if (!cuenta())
        return;
    if (m_posicion >= m_p.duracion() - 1)
        m_posicion = 0;
    m_editando = false;
    sonar();
    emit reproduccionCambio();
    emit muestraCambio();
}

void Editor::pausar()
{
    if (!m_reproductor.activo())
        return;
    m_reproductor.detener();
    terminarGrabacion();
    emit reproduccionCambio();
}

void Editor::sonar()
{
    m_posicion = std::min(m_posicion, m_p.duracion());
    if (!m_grabador.activo()) {
        m_reproductor.iniciar(m_p, m_posicion);
        return;
    }
    // Mientras se graba, el pase va callado para que las bocinas no se metan en el micrófono.
    Proyecto callado = m_p;
    callado.audio.clear();
    for (Diapositiva &x : callado.diapositivas)
        for (Capa &k : x.capas)
            k.silencio = true;
    m_reproductor.iniciar(callado, m_posicion);
}

void Editor::irA(double segundos)
{
    // Saltar a otra parte cortaría la voz: primero se termina la grabación.
    if (m_grabador.activo())
        pausar();
    const bool sonaba = m_reproductor.activo();
    m_posicion = std::clamp<qint64>(desdeSegundos(segundos), 0, m_p.duracion());
    m_editando = false;
    if (sonaba)
        sonar();
    const Instante i = m_p.en(m_posicion);
    if (const int cual = i.b >= 0 && i.avance > 0.5 ? i.b : i.a; cual >= 0 && cual != m_actual) {
        m_actual = cual;
        m_capa = int(m_p.diapositivas[cual].capas.size()) - 1;
        refrescar();
    }
    emit posicionCambio();
    emit muestraCambio();
}

void Editor::latir()
{
    if (!m_reproductor.activo())
        return;
    m_posicion = m_reproductor.posicion();
    if (m_presentando) {
        // Se detiene justo antes de que empiece a entrar la siguiente.
        const int i = m_p.en(std::min(m_posicion, m_p.duracion() - 1)).a;
        for (int k : {i - 1, i}) {
            if (k < 0 || k + 1 >= cuenta() || !m_p.diapositivas[k].espera || k <= m_yaEspero || m_posicion < m_p.inicio(k + 1))
                continue;
            m_posicion = m_p.inicio(k + 1) - 1;
            m_yaEspero = k;
            pausar();
            break;
        }
    }
    if (m_posicion >= m_p.duracion()) {
        m_posicion = m_p.duracion();
        pausar();
    }
    const Instante i = m_p.en(m_posicion);
    if (const int cual = i.b >= 0 && i.avance > 0.5 ? i.b : i.a; cual != m_actual) {
        m_actual = cual;
        m_capa = int(m_p.diapositivas[cual].capas.size()) - 1;
        refrescar();
        return;
    }
    emit posicionCambio();
    emit muestraCambio();
}

// ---------------------------------------------------------------- Diapositivas

QVariantMap Editor::diapositiva() const
{
    if (m_actual < 0 || m_actual >= cuenta())
        return {};
    const Diapositiva &x = m_p.diapositivas[m_actual];
    return {{"nombre", x.nombre},
            {"duracion", aSegundos(x.duracion)},
            {"fondo", x.fondo},
            {"transicion", x.transicion.tipo},
            {"duracionTransicion", aSegundos(x.transicion.duracion)},
            {"propia", x.transicion.propia ? x.transicion.propia->aJson().toVariantMap() : QVariantMap()},
            {"espera", x.espera},
            {"solape", aSegundos(m_p.solape(m_actual))}};
}

void Editor::cambiarDiapositiva(const QString &campo, const QVariant &valor)
{
    Diapositiva *x = d();
    if (!x)
        return;
    tocar(x->id + campo);
    x = d();
    if (campo == u"duracion")
    {
        const qint64 antes = x->duracion;
        x->cambiarDuracion(desdeSegundos(valor.toDouble()));
        m_instante = qRound64(double(m_instante) * x->duracion / antes);
    }
    else if (campo == u"fondo")
        x->fondo = valor.value<QColor>();
    else if (campo == u"transicion")
        x->transicion.tipo = valor.toString();
    else if (campo == u"duracionTransicion")
        x->transicion.duracion = desdeSegundos(std::max(0.0, valor.toDouble()));
    else if (campo == u"espera")
        x->espera = valor.toBool();
    else if (campo == u"nombre")
        x->nombre = valor.toString();
    cambiado();
}

void Editor::aplicarATodas(const QString &campo)
{
    const Diapositiva *x = d();
    if (!x)
        return;
    tocar();
    const Diapositiva modelo = *x;
    for (Diapositiva &o : m_p.diapositivas) {
        if (campo == u"transicion") {
            o.transicion.tipo = modelo.transicion.tipo;
            o.transicion.propia = modelo.transicion.propia;
            o.transicion.duracion = modelo.transicion.duracion;
        } else if (campo == u"duracion") {
            // Una diapositiva con video dura lo que dura su video.
            const bool video = std::any_of(o.capas.cbegin(), o.capas.cend(), [](const Capa &k) { return k.tipo == TipoCapa::Video; });
            if (!video)
                o.cambiarDuracion(modelo.duracion);
        } else if (campo == u"fondo") {
            o.fondo = modelo.fondo;
        }
    }
    cambiado();
}

void Editor::agregarDiapositiva()
{
    tocar();
    Diapositiva n;
    n.id = nuevoId();
    n.nombre = tr("Diapositiva");
    n.fondo = QColor(0x3A, 0x10, 0x29);
    m_actual = std::min(m_actual + 1, cuenta());
    m_p.diapositivas.insert(m_actual, n);
    m_capa = -1;
    m_editando = true;
    m_posicion = m_p.inicio(m_actual) + m_p.solape(m_actual);
    cambiado();
}

void Editor::duplicarDiapositiva()
{
    if (!d())
        return;
    tocar();
    Diapositiva n = *d();
    n.id = nuevoId();
    QHash<QString, QString> ids;
    for (Capa &k : n.capas)
        k.id = *ids.insert(k.id, nuevoId());
    for (Capa &k : n.capas) {
        k.grupo = ids.value(k.grupo);
        k.mascara = ids.value(k.mascara);
    }
    m_p.diapositivas.insert(++m_actual, n);
    m_editando = true;
    m_posicion = m_p.inicio(m_actual) + m_p.solape(m_actual);
    cambiado();
}

void Editor::quitarDiapositiva()
{
    if (!d())
        return;
    tocar();
    m_p.diapositivas.removeAt(m_actual);
    m_actual = std::min(m_actual, cuenta() - 1);
    m_capa = m_actual < 0 ? -1 : int(m_p.diapositivas[m_actual].capas.size()) - 1;
    m_posicion = m_actual < 0 ? 0 : m_p.inicio(m_actual) + m_p.solape(m_actual);
    m_editando = true;
    cambiado();
}

void Editor::moverDiapositiva(int de, int a)
{
    if (de == a || de < 0 || a < 0 || de >= cuenta() || a >= cuenta())
        return;
    tocar(QStringLiteral("orden") + m_p.diapositivas[de].id);
    m_p.diapositivas.move(de, a);
    m_actual = a;
    m_posicion = m_p.inicio(a) + m_p.solape(a);
    cambiado();
}

// ---------------------------------------------------------------- Capas

QSizeF Editor::natural(const Capa &k) const { return tamanoNatural(m_p, m_p.diapositivas[m_actual], k); }

QVariantMap Editor::capa() const
{
    const Capa *k = c();
    if (!k)
        return {};
    auto v = [this](const Animable &a) { return a.en(m_instante); };
    const bool animada = k->animada();
    QVariantList claves;
    for (const qint64 t : k->instantes()) {
        int curva = int(Curva::Suave);
        k->cadaAnimable([&](const Animable &a) {
            if (const Clave *q = a.animado() ? a.claveEn(t) : nullptr)
                curva = int(q->curva);
        });
        claves.append(QVariantMap{{"t", aSegundos(t)}, {"curva", curva}, {"actual", t == m_instante}});
    }
    QVariantList reglas;
    for (const Modificador &g : k->reglas)
        reglas.append(QVariantMap{{"regla", int(g.regla)}, {"fuerza", g.fuerza}, {"ritmo", g.ritmo}});
    const Medio *m = m_p.medio(k->medio);
    const Ajustes &aj = k->ajustes;
    return {{"tipo", int(k->tipo)},
            {"inclinaX", v(k->inclinaX)},
            {"inclinaY", v(k->inclinaY)},
            {"sesgoX", v(k->sesgoX)},
            {"sesgoY", v(k->sesgoY)},
            {"brillo", v(aj.brillo)},
            {"contraste", v(aj.contraste)},
            {"saturacion", v(aj.saturacion)},
            {"temperatura", v(aj.temperatura)},
            {"tinte", v(aj.tinte)},
            {"desenfoque", v(aj.desenfoque)},
            {"vineta", v(aj.vineta)},
            {"enfoque", v(aj.enfoque)},
            {"rojo", v(aj.rojo)},
            {"verde", v(aj.verde)},
            {"azul", v(aj.azul)},
            {"separacion", v(aj.separacion)},
            {"mapa", v(aj.mapa)},
            {"mapaOscuro", aj.mapaOscuro},
            {"mapaClaro", aj.mapaClaro},
            {"ritmo", v(k->ritmo)},
            {"reglas", reglas},
            {"columnas", k->animaTexto.columnas},
            {"filas", k->animaTexto.filas},
            {"orden", int(k->animaTexto.orden)},
            {"accion", int(k->accion.tipo)},
            {"destino", k->accion.destino},
            {"destinoNumero", numeroDeDiapositiva(k->accion.destino)},
            {"clave", k->clave.activa},
            {"claveColor", k->clave.color},
            {"claveAlcance", k->clave.alcance},
            {"claveSuavidad", k->clave.suavidad},
            {"fusion", int(k->fusion)},
            {"grupo", k->grupo},
            {"mascara", k->mascara},
            {"mascaraLuz", k->mascaraLuz},
            {"mascaraInvertida", k->mascaraInvertida},
            {"mascaraDesplaza", k->mascaraDesplaza},
            {"desplaza", v(k->desplaza)},
            {"mezclarCuadros", k->mezclarCuadros},
            {"forma", int(k->silueta.forma)},
            {"esquinas", k->silueta.esquinas},
            {"suavizado", k->silueta.suavizado},
            {"borde", k->silueta.borde},
            {"colorBorde", k->silueta.colorBorde},
            {"sombraCapa", k->silueta.sombra},
            {"tamanoSombra", k->silueta.tamanoSombra},
            {"relleno", k->relleno.tipo},
            {"color1", k->relleno.color1},
            {"color2", k->relleno.color2},
            {"angulo", k->relleno.angulo},
            {"x", k->posicion(m_instante).x()},
            {"y", k->posicion(m_instante).y()},
            {"curva", k->trayectoriaCurva},
            {"icono", k->texto.icono},
            {"escala", v(k->escala)},
            {"giro", v(k->giro)},
            {"opacidad", v(k->opacidad)},
            {"animada", animada},
            {"claves", claves},
            {"cubrir", k->encaje == Encaje::Cubrir},
            {"visible", k->visible},
            {"recorte", k->recorte},
            {"texto", k->texto.contenido},
            {"fuente", k->texto.fuente},
            {"tamano", k->texto.tamano},
            {"color", k->texto.color},
            {"alineacion", k->texto.alineacion},
            {"negrita", k->texto.negrita},
            {"cursiva", k->texto.cursiva},
            {"sombra", k->texto.sombra},
            {"acabado", k->texto.acabado},
            {"colorAcabado", k->texto.color2},
            {"contorno", k->texto.contorno},
            {"colorContorno", k->texto.colorContorno},
            {"espaciado", k->texto.espaciado},
            {"resplandor", k->texto.resplandor},
            {"colorResplandor", k->texto.colorResplandor},
            {"caja", k->texto.caja},
            {"esquinasCaja", k->texto.esquinasCaja},
            {"corrido", k->texto.corrido},
            {"queda", int(k->animaTexto.queda)},
            {"fuerza", k->animaTexto.fuerza},
            {"ritmoTexto", k->animaTexto.ritmo},
            {"recorrido", int(k->animaTexto.recorrido)},
            {"desde", aSegundos(k->desde)},
            {"hasta", aSegundos(k->termina(m_p.diapositivas[m_actual].duracion))},
            {"franjaAncho", k->franja.width()},
            {"franjaAlto", k->franja.height()},
            {"textoEntra", int(k->animaTexto.entra)},
            {"textoSale", int(k->animaTexto.sale)},
            {"textoPieza", int(k->animaTexto.pieza)},
            {"textoDuraEntrada", aSegundos(k->animaTexto.duraEntrada)},
            {"textoDuraSalida", aSegundos(k->animaTexto.duraSalida)},
            {"entrada", aSegundos(k->entrada)},
            {"salida", aSegundos(k->salida > 0 || !m ? k->salida : m->duracion)},
            {"largo", m ? aSegundos(m->duracion) : 0.0},
            {"velocidad", k->velocidad},
            {"volumen", k->volumen},
            {"silencio", k->silencio},
            {"conSonido", m && m->tieneAudio}};
}

void Editor::cambiarCapa(const QString &campo, const QVariant &valor)
{
    Capa *k = c();
    if (!k)
        return;
    tocar(k->id + campo);
    k = c();
    m_editando = true;
    const bool animada = k->animada();
    auto poner = [&](Animable &a, double v) { ponerValor(a, v, animada); };
    const double n = valor.toDouble();
    if (campo == u"x") poner(k->x, n);
    else if (campo == u"y") poner(k->y, n);
    else if (campo == u"curva") k->trayectoriaCurva = valor.toBool();
    else if (campo == u"icono") k->texto.icono = valor.toString();
    else if (campo == u"escala") poner(k->escala, std::max(0.01, n));
    else if (campo == u"giro") poner(k->giro, n);
    else if (campo == u"opacidad") poner(k->opacidad, std::clamp(n, 0.0, 1.0));
    else if (campo == u"inclinaX") poner(k->inclinaX, std::clamp(n, -85.0, 85.0));
    else if (campo == u"inclinaY") poner(k->inclinaY, std::clamp(n, -85.0, 85.0));
    else if (campo == u"sesgoX") poner(k->sesgoX, std::clamp(n, -80.0, 80.0));
    else if (campo == u"sesgoY") poner(k->sesgoY, std::clamp(n, -80.0, 80.0));
    else if (campo == u"brillo") poner(k->ajustes.brillo, std::clamp(n, -1.0, 1.0));
    else if (campo == u"contraste") poner(k->ajustes.contraste, std::clamp(n, -1.0, 1.0));
    else if (campo == u"saturacion") poner(k->ajustes.saturacion, std::clamp(n, -1.0, 1.0));
    else if (campo == u"temperatura") poner(k->ajustes.temperatura, std::clamp(n, -1.0, 1.0));
    else if (campo == u"tinte") poner(k->ajustes.tinte, std::clamp(n, -1.0, 1.0));
    else if (campo == u"desenfoque") poner(k->ajustes.desenfoque, std::clamp(n, 0.0, 1.0));
    else if (campo == u"vineta") poner(k->ajustes.vineta, std::clamp(n, 0.0, 1.0));
    else if (campo == u"enfoque") poner(k->ajustes.enfoque, std::clamp(n, 0.0, 1.0));
    else if (campo == u"clave") k->clave.activa = valor.toBool();
    else if (campo == u"claveColor") k->clave.color = valor.value<QColor>();
    else if (campo == u"claveAlcance") k->clave.alcance = std::clamp(n, 0.0, 1.0);
    else if (campo == u"claveSuavidad") k->clave.suavidad = std::clamp(n, 0.0, 1.0);
    else if (campo == u"rojo") poner(k->ajustes.rojo, std::clamp(n, -1.0, 1.0));
    else if (campo == u"verde") poner(k->ajustes.verde, std::clamp(n, -1.0, 1.0));
    else if (campo == u"azul") poner(k->ajustes.azul, std::clamp(n, -1.0, 1.0));
    else if (campo == u"separacion") poner(k->ajustes.separacion, std::clamp(n, 0.0, 1.0));
    else if (campo == u"mapa") poner(k->ajustes.mapa, std::clamp(n, 0.0, 1.0));
    else if (campo == u"mapaOscuro") k->ajustes.mapaOscuro = valor.value<QColor>();
    else if (campo == u"mapaClaro") k->ajustes.mapaClaro = valor.value<QColor>();
    else if (campo == u"ritmo") poner(k->ritmo, std::clamp(n, 0.0, 8.0));
    else if (campo == u"columnas") k->animaTexto.columnas = std::clamp(valor.toInt(), 1, maximoCortes);
    else if (campo == u"filas") k->animaTexto.filas = std::clamp(valor.toInt(), 1, maximoCortes);
    else if (campo == u"orden") k->animaTexto.orden = OrdenPiezas(std::clamp(valor.toInt(), 0, cuantosOrdenes - 1));
    else if (campo == u"accion") k->accion = {TipoAccion(std::clamp(valor.toInt(), 0, cuantasAcciones - 1)), {}};
    else if (campo == u"destino") k->accion.destino = valor.toString();
    else if (campo == u"destinoNumero") k->accion.destino = m_p.diapositivas[std::clamp(valor.toInt(), 0, cuenta() - 1)].id;
    else if (campo == u"sinAjustes") k->ajustes = {};
    else if (campo == u"fusion") k->fusion = Fusion(std::clamp(valor.toInt(), 0, cuantasFusiones - 1));
    else if (campo == u"forma") k->silueta.forma = Forma(std::clamp(valor.toInt(), 0, cuantasFormas - 1));
    else if (campo == u"esquinas") k->silueta.esquinas = std::clamp(n, 0.0, 1.0);
    else if (campo == u"suavizado") k->silueta.suavizado = std::clamp(n, 0.0, 1.0);
    else if (campo == u"borde") k->silueta.borde = std::clamp(n, 0.0, 0.5);
    else if (campo == u"colorBorde") k->silueta.colorBorde = valor.value<QColor>();
    else if (campo == u"sombraCapa") k->silueta.sombra = std::clamp(n, 0.0, 1.0);
    else if (campo == u"tamanoSombra") k->silueta.tamanoSombra = std::clamp(n, 0.0, 1.0);
    else if (campo == u"relleno") k->relleno.tipo = std::clamp(valor.toInt(), 0, 2);
    else if (campo == u"color1") k->relleno.color1 = valor.value<QColor>();
    else if (campo == u"color2") k->relleno.color2 = valor.value<QColor>();
    else if (campo == u"angulo") k->relleno.angulo = n;
    else if (campo == u"mascara") k->mascara = valor.toString();
    else if (campo == u"mascaraLuz") k->mascaraLuz = valor.toBool();
    else if (campo == u"mascaraDesplaza") k->mascaraDesplaza = valor.toBool();
    else if (campo == u"desplaza") poner(k->desplaza, std::clamp(n, 0.0, 1.0));
    else if (campo == u"mezclarCuadros") k->mezclarCuadros = valor.toBool();
    else if (campo == u"mascaraInvertida") k->mascaraInvertida = valor.toBool();
    else if (campo == u"grupo") {
        if (d()->cabeEn(*k, valor.toString()))
            k->grupo = valor.toString();
    }
    else if (campo == u"animada") {
        const qint64 dura = d()->duracion;
        if (valor.toBool() && !k->animada()) {
            for (Animable *a : {&k->x, &k->y, &k->escala, &k->giro, &k->opacidad})
                a->animar(a->inicial(), a->inicial(), dura);
        } else if (!valor.toBool()) {
            k->cadaAnimable([&](Animable &a) { a.fijar(a.en(m_instante)); });
        }
    }
    else if (campo == u"cubrir") k->encaje = valor.toBool() ? Encaje::Cubrir : Encaje::Contener;
    else if (campo == u"visible") k->visible = valor.toBool();
    else if (campo == u"recorte") {
        const QRectF r = valor.toRectF().intersected(QRectF(0, 0, 1, 1));
        if (r.width() > 0.01 && r.height() > 0.01)
            k->recorte = r;
    }
    else if (campo == u"texto") k->texto.contenido = valor.toString();
    else if (campo == u"fuente") k->texto.fuente = valor.toString();
    else if (campo == u"tamano") k->texto.tamano = std::clamp(n, 0.005, 2.0);
    else if (campo == u"color") k->texto.color = valor.value<QColor>();
    else if (campo == u"alineacion") k->texto.alineacion = valor.toInt();
    else if (campo == u"negrita") k->texto.negrita = valor.toBool();
    else if (campo == u"cursiva") k->texto.cursiva = valor.toBool();
    else if (campo == u"sombra") k->texto.sombra = valor.toBool();
    else if (campo == u"textoEntra") k->animaTexto.entra = MovimientoTexto(std::clamp(valor.toInt(), 0, cuantosMovimientosTexto - 1));
    else if (campo == u"textoSale") k->animaTexto.sale = MovimientoTexto(std::clamp(valor.toInt(), 0, cuantosMovimientosTexto - 1));
    else if (campo == u"textoPieza") k->animaTexto.pieza = PiezaTexto(std::clamp(valor.toInt(), 0, 2));
    else if (campo == u"textoDuraEntrada") k->animaTexto.duraEntrada = desdeSegundos(std::clamp(n, 0.1, 30.0));
    else if (campo == u"textoDuraSalida") k->animaTexto.duraSalida = desdeSegundos(std::clamp(n, 0.1, 30.0));
    else if (campo == u"acabado") k->texto.acabado = std::clamp(valor.toInt(), 0, 3);
    else if (campo == u"colorAcabado") k->texto.color2 = valor.value<QColor>();
    else if (campo == u"contorno") k->texto.contorno = std::clamp(n, 0.0, 0.2);
    else if (campo == u"colorContorno") k->texto.colorContorno = valor.value<QColor>();
    else if (campo == u"espaciado") k->texto.espaciado = std::clamp(n, -0.1, 1.0);
    else if (campo == u"resplandor") k->texto.resplandor = std::clamp(n, 0.0, 1.0);
    else if (campo == u"colorResplandor") k->texto.colorResplandor = valor.value<QColor>();
    else if (campo == u"caja") k->texto.caja = valor.value<QColor>();
    else if (campo == u"esquinasCaja") k->texto.esquinasCaja = std::clamp(n, 0.0, 1.0);
    else if (campo == u"corrido") k->texto.corrido = valor.toBool();
    else if (campo == u"queda") k->animaTexto.queda = Permanencia(std::clamp(valor.toInt(), 0, cuantasPermanencias - 1));
    else if (campo == u"fuerza") k->animaTexto.fuerza = std::clamp(n, 0.0, 1.0);
    else if (campo == u"ritmoTexto") k->animaTexto.ritmo = std::clamp(n, 0.02, 4.0);
    else if (campo == u"recorrido") {
        k->animaTexto.recorrido = Recorrido(std::clamp(valor.toInt(), 0, cuantosRecorridos - 1));
        k->texto.corrido = k->animaTexto.recorrido == Recorrido::Izquierda || k->animaTexto.recorrido == Recorrido::Derecha;
    }
    else if (campo == u"desde" || campo == u"hasta") {
        const qint64 dura = d()->duracion, minimo = baseTiempo / 10, t = desdeSegundos(n);
        if (campo == u"desde")
            k->desde = std::clamp<qint64>(t, 0, std::max<qint64>(0, k->termina(dura) - minimo));
        else // hasta el final se guarda como cero: así sigue siéndolo si la diapositiva se alarga
            k->hasta = t >= dura - minimo / 2 ? 0 : std::max<qint64>(t, k->desde + minimo);
    }
    else if (campo == u"franjaAncho") k->franja.setWidth(std::clamp(n, 0.001, 1.0));
    else if (campo == u"franjaAlto") k->franja.setHeight(std::clamp(n, 0.001, 1.0));
    else if (campo == u"entrada" || campo == u"salida") {
        const Medio *m = m_p.medio(k->medio);
        const qint64 largo = m ? m->duracion : 0;
        const qint64 minimo = baseTiempo / 5;
        const qint64 fin = k->salida > 0 ? k->salida : largo;
        if (campo == u"entrada")
            k->entrada = std::clamp<qint64>(desdeSegundos(n), 0, std::max<qint64>(0, fin - minimo));
        else
            k->salida = std::clamp<qint64>(desdeSegundos(n), k->entrada + minimo, std::max(largo, k->entrada + minimo));
        // El video recortado manda en la duración de su diapositiva.
        if (d()->capas.first().id == k->id)
            d()->cambiarDuracion(k->duracionVideo(largo));
    }
    else if (campo == u"velocidad") {
        k->velocidad = std::clamp(n, velocidadMinima, velocidadMaxima);
        if (const Medio *m = m_p.medio(k->medio); m && d()->capas.first().id == k->id)
            d()->cambiarDuracion(k->duracionVideo(m->duracion));
    }
    else if (campo == u"volumen") k->volumen = std::clamp(n, 0.0, 4.0);
    else if (campo == u"silencio") k->silencio = valor.toBool();
    cambiado();
}

void Editor::moverYEscalar(double x, double y, double escala, double giro)
{
    Capa *k = c();
    if (!k)
        return;
    tocar(k->id + QStringLiteral("arrastre"));
    k = c();
    const bool animada = k->animada();
    auto poner = [&](Animable &a, double v) { ponerValor(a, v, animada); };
    poner(k->x, x);
    poner(k->y, y);
    poner(k->escala, std::max(0.01, escala));
    poner(k->giro, giro);
    cambiado();
}

void Editor::agregarTexto(const QString &contenido)
{
    if (!d())
        agregarDiapositiva();
    tocar();
    Capa k;
    k.id = nuevoId();
    k.tipo = TipoCapa::Texto;
    k.texto.contenido = contenido;
    d()->capas.append(k);
    m_capa = int(d()->capas.size()) - 1;
    m_editando = true;
    cambiado();
}

void Editor::agregarIcono(const QString &icono)
{
    agregarTexto({});
    Capa &k = *c();
    k.texto.icono = icono;
    k.texto.tamano = 0.3;
    cambiado();
}

QVariantList Editor::listaIconos() const
{
    QVariantList r;
    for (const Icono &i : iconos())
        r.append(QVariantMap{{"id", i.id}, {"nombre", QCoreApplication::translate("mf::Iconos", i.nombre)},
                             {"trazo", svgDeCamino(caminoIcono(QLatin1String(i.id)))}});
    return r;
}

// ---------------------------------------------------------------- Temas
//
// Cada tema es una carpeta con un pase sin fotos y copias de los adornos y la música que usa.

QVariantList Editor::leerCarpeta(const QString &nombre) const
{
    QVariantList r;
    const QDir carpeta(m_carpetaAuto + u'/' + nombre);
    for (const QString &id : carpeta.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (const auto t = abrirProyecto(carpeta.filePath(id + QStringLiteral("/tema.mfmx")), nullptr))
            r.append(QVariantMap{{"id", id}, {"nombre", t->extra["nombreTema"].toString()}});
    std::sort(r.begin(), r.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["nombre"].toString().localeAwareCompare(b.toMap()["nombre"].toString()) < 0;
    });
    return r;
}

void Editor::leerTemas()
{
    m_temas = leerCarpeta(QStringLiteral("temas"));
    m_estilos = leerCarpeta(QStringLiteral("estilos"));
    emit temasCambio();
}

bool Editor::guardarDiseno(Proyecto t, const QString &tipo, const QString &nombre)
{
    if (t.diapositivas.isEmpty() || nombre.trimmed().isEmpty())
        return false;
    t.extra["nombreTema"] = nombre.trimmed();
    const QString carpeta = m_carpetaAuto + u'/' + tipo + u'/' + nuevoId();
    QString error;
    bool bien = QDir().mkpath(carpeta + QStringLiteral("/medios"));
    for (qsizetype i = 0; bien && i < t.medios.size(); ++i) {
        Medio &m = t.medios[i];
        const QString copia = carpeta + QStringLiteral("/medios/%1-%2").arg(i + 1).arg(QFileInfo(m.ruta).fileName());
        bien = QFile::copy(m.ruta, copia);
        if (!bien)
            error = tr("No se pudo copiar %1.").arg(QFileInfo(m.ruta).fileName());
        m.ruta = copia;
    }
    bien = bien && guardarProyecto(t, carpeta + QStringLiteral("/tema.mfmx"), &error);
    if (!bien) {
        QDir(carpeta).removeRecursively();
        emit aviso(error.isEmpty() ? tr("No se pudo guardar.") : error, true);
        return false;
    }
    leerTemas();
    emit aviso(tr("«%1» ya está en tu lista.").arg(nombre.trimmed()), false);
    return true;
}

bool Editor::guardarTema(const QString &nombre) { return guardarDiseno(comoTema(m_p), QStringLiteral("temas"), nombre); }

bool Editor::guardarEstilo(const QString &nombre)
{
    if (!d())
        return false;
    Proyecto t = m_p;
    t.diapositivas = {*d()};
    t.audio.clear();
    t.marca = {};
    return guardarDiseno(comoTema(t), QStringLiteral("estilos"), nombre);
}

void Editor::usarEstilo(const QString &id, bool todas)
{
    if (!d() || std::none_of(m_estilos.cbegin(), m_estilos.cend(), [&](const QVariant &e) { return e.toMap()["id"] == id; }))
        return;
    QString error;
    const auto t = abrirProyecto(m_carpetaAuto + QStringLiteral("/estilos/") + id + QStringLiteral("/tema.mfmx"), &error);
    if (!t) {
        emit aviso(error, true);
        return;
    }
    const Proyecto nuevo = ponerEstilo(m_p, *t, todas ? -1 : m_actual);
    if (nuevo == m_p) {
        emit aviso(tr("Este estilo necesita una foto o un video en la diapositiva."), true);
        return;
    }
    tocar();
    m_p = nuevo;
    m_capa = -1;
    cambiado();
}

void Editor::borrarDiseno(const QVariantList &lista, const QString &tipo, const QString &id)
{
    if (std::none_of(lista.cbegin(), lista.cend(), [&](const QVariant &e) { return e.toMap()["id"] == id; }))
        return;
    QDir carpeta(m_carpetaAuto + u'/' + tipo + u'/' + id);
    carpeta.remove(QStringLiteral("tema.mfmx"));
    // Los pases que ya lo usan siguen necesitando sus adornos y su música: esos archivos se quedan.
    carpeta.rmdir(QStringLiteral("medios"));
    QDir().rmdir(carpeta.path());
    leerTemas();
}

void Editor::borrarTema(const QString &id) { borrarDiseno(m_temas, QStringLiteral("temas"), id); }
void Editor::borrarEstilo(const QString &id) { borrarDiseno(m_estilos, QStringLiteral("estilos"), id); }

// ---------------------------------------------------------------- Transiciones propias

QStringList Editor::listaCortinas() const
{
    return {tr("Fundido"), tr("Pasar encima"), tr("Línea"), tr("Círculo"), tr("Rombo"), tr("Reloj"), tr("Manchas")};
}

QStringList Editor::transicionesPropias() const
{
    QStringList r;
    for (const QJsonValue t : m_transiciones)
        r.append(t["nombre"].toString());
    return r;
}

void Editor::guardarTransiciones()
{
    QSettings().setValue(QStringLiteral("transiciones"), QString::fromUtf8(QJsonDocument(m_transiciones).toJson(QJsonDocument::Compact)));
    emit transicionesPropiasCambio();
}

void Editor::cambiarTransicion(const QString &campo, const QVariant &valor)
{
    Diapositiva *x = d();
    const double n = valor.toDouble();
    if (!x || !std::isfinite(n))
        return;
    tocar(x->id + QStringLiteral("transicion") + campo);
    x = d();
    x->transicion.tipo = QStringLiteral("propia");
    if (!x->transicion.propia)
        x->transicion.propia = TransicionPropia();
    QJsonObject o = x->transicion.propia->aJson();
    if (const qsizetype punto = campo.indexOf(u'.'); punto > 0) {
        QJsonObject viaje = o[campo.left(punto)].toObject();
        viaje[campo.mid(punto + 1)] = n;
        o[campo.left(punto)] = viaje;
    } else if (!campo.isEmpty()) {
        o[campo] = campo == u"cortina" || campo == u"repetir" ? QJsonValue(int(std::lround(n))) : QJsonValue(n);
    }
    x->transicion.propia = TransicionPropia::deJson(o);
    cambiado();
}

void Editor::guardarTransicion(const QString &nombre)
{
    if (!d() || !d()->transicion.propia || nombre.trimmed().isEmpty())
        return;
    tocar();
    d()->transicion.propia->nombre = nombre.trimmed();
    m_transiciones.append(d()->transicion.propia->aJson());
    guardarTransiciones();
    cambiado();
}

void Editor::usarTransicion(int i)
{
    if (!d() || i < 0 || i >= m_transiciones.size())
        return;
    tocar();
    d()->transicion.tipo = QStringLiteral("propia");
    d()->transicion.propia = TransicionPropia::deJson(m_transiciones[i]);
    cambiado();
}

void Editor::borrarTransicion(int i)
{
    if (i < 0 || i >= m_transiciones.size())
        return;
    m_transiciones.removeAt(i);
    guardarTransiciones();
}

void Editor::probarTransicion()
{
    if (m_actual < 1)
        return;
    pausar();
    irA(aSegundos(std::max<qint64>(0, m_p.inicio(m_actual) - baseTiempo / 2)));
    reproducir();
}

void Editor::usarTema(const QString &id)
{
    for (const QVariant &t : std::as_const(m_temas))
        if (t.toMap()["id"] == id)
            usarPaseComoTema(QUrl::fromLocalFile(m_carpetaAuto + QStringLiteral("/temas/") + id + QStringLiteral("/tema.mfmx")));
}

void Editor::usarPaseComoTema(const QUrl &archivo)
{
    if (!cuenta())
        return;
    const QString ruta = rutaDe(archivo);
    if (esRespaldo(ruta)) {
        emit aviso(tr("Abre primero ese respaldo y guárdalo como tema."), true);
        return;
    }
    QString error;
    const auto t = abrirProyecto(ruta, &error);
    if (!t) {
        emit aviso(error, true);
        return;
    }
    pausar();
    tocar();
    m_p = vestir(m_p, *t);
    m_actual = 0;
    m_capa = -1;
    m_instante = 0;
    m_posicion = 0;
    cambiado();
}

QStringList Editor::listaReglas() const
{
    return {tr("Flotar"), tr("Vaivén"), tr("Mecer"), tr("Latir"), tr("Dar vueltas"), tr("Temblar"), tr("Parpadear")};
}

QStringList Editor::listaOrdenes() const
{
    return {tr("En orden"), tr("Al revés"), tr("Al azar"), tr("Desde el centro"), tr("En diagonal")};
}

void Editor::agregarRegla(int regla)
{
    if (!c() || regla < 0 || regla >= cuantasReglas || c()->reglas.size() >= 8)
        return;
    tocar();
    c()->reglas.append({Regla(regla), 0.3, 0.5});
    cambiado();
}

void Editor::cambiarRegla(int i, double fuerza, double ritmo)
{
    if (!c() || i < 0 || i >= c()->reglas.size())
        return;
    tocar(c()->id + QStringLiteral("regla") + QString::number(i));
    c()->reglas[i].fuerza = std::clamp(fuerza, 0.0, 1.0);
    c()->reglas[i].ritmo = std::clamp(ritmo, 0.01, 10.0);
    cambiado();
}

void Editor::quitarRegla(int i)
{
    if (!c() || i < 0 || i >= c()->reglas.size())
        return;
    tocar();
    c()->reglas.removeAt(i);
    cambiado();
}

void Editor::congelarVideo(double segundos)
{
    Capa *k = c();
    if (!k || k->tipo != TipoCapa::Video || segundos <= 0)
        return;
    tocar();
    k = c();
    const qint64 dura = desdeSegundos(segundos), de = m_instante, a = de + dura;
    const bool manda = d()->capas.first().id == k->id;
    const double antes = k->ritmo.en(de);
    // Lo que venía después se recorre: el video sigue justo donde se detuvo.
    QList<Clave> claves;
    for (const Clave &x : k->ritmo.animado() ? k->ritmo.claves() : QList<Clave>{{0, k->ritmo.inicial()}}) {
        if (x.t < de)
            claves.append(x);
    }
    if (!claves.isEmpty())
        claves.last().curva = k->ritmo.animado() ? claves.last().curva : Curva::Escalon;
    claves.append({de, 0, Curva::Escalon});
    claves.append({a, antes});
    for (const Clave &x : k->ritmo.animado() ? k->ritmo.claves() : QList<Clave>{})
        if (x.t > de)
            claves.append({x.t + dura, x.v, x.curva});
    k->ritmo = Animable(claves);
    if (manda) {
        // Sin estirar los movimientos: solo se hace lugar para la pausa.
        const Medio *m = m_p.medio(k->medio);
        d()->duracion = std::max(d()->duracion, std::min(d()->duracion + dura, m ? k->duracionVideo(m->duracion) : d()->duracion));
    }
    cambiado();
}

// ---------------------------------------------------------------- Presentar

int Editor::numeroDeDiapositiva(const QString &id) const
{
    for (int i = 0; i < cuenta(); ++i)
        if (m_p.diapositivas[i].id == id)
            return i;
    return -1;
}

QStringList Editor::listaAcciones() const
{
    return {tr("No hace nada"), tr("Ir a la siguiente"), tr("Ir a la anterior"), tr("Ir a otra diapositiva"), tr("Abrir una página"), tr("Pausar o seguir")};
}

QStringList Editor::nombresDeDiapositivas() const
{
    QStringList r;
    for (int i = 0; i < cuenta(); ++i) {
        const Diapositiva &x = m_p.diapositivas[i];
        r.append(QString::number(i + 1) + (x.nombre.isEmpty() ? QString() : QStringLiteral(". ") + x.nombre));
    }
    return r;
}

void Editor::presentar(bool si)
{
    if (si == m_presentando || (si && !cuenta()))
        return;
    m_presentando = si;
    m_yaEspero = -1;
    emit presentandoCambio();
    if (si) {
        // Desde la diapositiva que se está editando, ya sin la transición anterior.
        irADiapositiva(std::max(0, m_actual));
        reproducir();
    } else {
        pausar();
    }
}

void Editor::irADiapositiva(int i)
{
    if (i < 0 || i >= cuenta())
        return;
    m_yaEspero = i - 1;
    irA(aSegundos(m_p.inicio(i) + m_p.solape(i)));
}

void Editor::pasar(int cuantas)
{
    const Instante ahora = m_p.en(std::min(m_posicion, m_p.duracion() - 1));
    irADiapositiva(std::clamp((ahora.b >= 0 ? ahora.b : ahora.a) + cuantas, 0, cuenta() - 1));
    if (!m_reproductor.activo())
        reproducir();
}

int Editor::botonEn(double px, double py) const
{
    const Instante ahora = m_p.en(std::min(m_posicion, m_p.duracion() - 1));
    const bool entra = ahora.b >= 0 && ahora.avance > 0.5;
    const int cual = entra ? ahora.b : ahora.a;
    if (cual < 0)
        return -1;
    const Diapositiva &x = m_p.diapositivas[cual];
    const QPointF punto(px * m_p.lienzo.width(), py * m_p.lienzo.height());
    for (qsizetype i = x.capas.size(); i-- > 0;) {
        const Capa &k = x.capas[i];
        const QSizeF n = tamanoNatural(m_p, x, k);
        if (k.accion.tipo == TipoAccion::Ninguna || !x.visible(k) || n.isEmpty())
            continue;
        if (transformar(x, k, entra ? ahora.tb : ahora.ta, n, m_p.lienzo).map(QPolygonF(QRectF(0, 0, 1, 1))).containsPoint(punto, Qt::WindingFill))
            return int(i);
    }
    return -1;
}

void Editor::tocarPase(double px, double py)
{
    const Instante ahora = m_p.en(std::min(m_posicion, m_p.duracion() - 1));
    const int i = botonEn(px, py);
    const Accion a = i < 0 ? Accion{TipoAccion::Pausa, {}} : m_p.diapositivas[ahora.b >= 0 && ahora.avance > 0.5 ? ahora.b : ahora.a].capas[i].accion;
    switch (a.tipo) {
    case TipoAccion::Ninguna: break;
    case TipoAccion::Siguiente: pasar(1); break;
    case TipoAccion::Anterior: pasar(-1); break;
    case TipoAccion::IrA:
        irADiapositiva(numeroDeDiapositiva(a.destino));
        if (!m_reproductor.activo())
            reproducir();
        break;
    case TipoAccion::Web:
        if (const QString u = direccionSegura(a.destino); !u.isEmpty()) {
            pausar();
            QDesktopServices::openUrl(QUrl(u));
        }
        break;
    case TipoAccion::Pausa: m_reproductor.activo() ? pausar() : reproducir(); break;
    }
}

void Editor::agregarColor()
{
    if (!d())
        agregarDiapositiva();
    tocar();
    Capa k;
    k.id = nuevoId();
    k.nombre = tr("Color");
    k.tipo = TipoCapa::Color;
    k.escala.fijar(0.5);
    d()->capas.append(k);
    m_capa = int(d()->capas.size()) - 1;
    m_editando = true;
    cambiado();
}

void Editor::agregarAjuste()
{
    if (!d())
        return;
    tocar();
    Capa k;
    k.id = nuevoId();
    k.nombre = tr("Ajuste");
    k.tipo = TipoCapa::Ajuste;
    d()->capas.append(k);
    m_capa = int(d()->capas.size()) - 1;
    m_editando = true;
    cambiado();
}

void Editor::copiarCapaATodas()
{
    if (!c() || cuenta() < 2)
        return;
    tocar();
    Capa k = *c();
    const qint64 dura = d()->duracion;
    // Los grupos y las máscaras son capas de esta diapositiva: en las demás no existen.
    k.grupo.clear();
    k.mascara.clear();
    for (int i = 0; i < cuenta(); ++i) {
        if (i == m_actual)
            continue;
        Diapositiva &x = m_p.diapositivas[i];
        Capa copia = k;
        copia.id = nuevoId();
        copia.cadaAnimable([&](Animable &a) { a.reescalar(dura, x.duracion); });
        x.capas.append(copia);
    }
    cambiado();
    emit aviso(tr("La capa ya está en todas las diapositivas."), false);
}

void Editor::agruparCapa()
{
    if (!c())
        return;
    tocar();
    // El grupo nuevo ocupa el lugar de la capa y la contiene.
    Capa g;
    g.id = nuevoId();
    g.nombre = tr("Grupo");
    g.tipo = TipoCapa::Grupo;
    g.grupo = c()->grupo;
    c()->grupo = g.id;
    d()->capas.insert(m_capa + 1, g);
    ++m_capa;
    m_editando = true;
    cambiado();
}

QVariantList Editor::gruposPosibles() const
{
    QVariantList r{QVariantMap{{"id", QString()}, {"nombre", tr("Ninguno")}}};
    const Capa *k = c();
    if (!k)
        return r;
    const Diapositiva &x = m_p.diapositivas[m_actual];
    for (const Capa &g : x.capas)
        if (g.tipo == TipoCapa::Grupo && x.cabeEn(*k, g.id))
            r.append(QVariantMap{{"id", g.id}, {"nombre", nombreDe(g)}});
    return r;
}

QVariantList Editor::mascarasPosibles() const
{
    QVariantList r{QVariantMap{{"id", QString()}, {"nombre", tr("Ninguna")}}};
    const Capa *k = c();
    if (!k)
        return r;
    for (const Capa &g : m_p.diapositivas[m_actual].capas)
        if (g.tipo != TipoCapa::Grupo && g.tipo != TipoCapa::Ajuste && g.id != k->id && g.mascara != k->id)
            r.append(QVariantMap{{"id", g.id}, {"nombre", nombreDe(g)}});
    return r;
}

QString Editor::nombreDe(const Capa &k) const
{
    if (k.tipo == TipoCapa::Texto && !k.texto.icono.isEmpty()) {
        for (const Icono &i : iconos())
            if (k.texto.icono == QLatin1String(i.id))
                return QCoreApplication::translate("mf::Iconos", i.nombre);
        return tr("Icono");
    }
    if (k.tipo == TipoCapa::Texto)
        return k.texto.contenido.simplified();
    const Medio *m = m_p.medio(k.medio);
    return m && k.nombre.isEmpty() ? QFileInfo(m->ruta).completeBaseName() : k.nombre;
}

QVariantList Editor::listaFusiones()
{
    return {tr("Normal"), tr("Oscurecer"), tr("Multiplicar"), tr("Quemar color"), tr("Aclarar"), tr("Pantalla"),
            tr("Sobreexponer"), tr("Sumar"), tr("Superponer"), tr("Luz suave"), tr("Luz fuerte"), tr("Diferencia"),
            tr("Exclusión"), tr("Restar"), tr("Tono"), tr("Saturación"), tr("Color"), tr("Luminosidad")};
}

QVariantList Editor::listaFormas()
{
    return {tr("Rectángulo"), tr("Círculo"), tr("Elipse"), tr("Rombo"), tr("Hexágono"), tr("Estrella"), tr("Corazón"), tr("Flor")};
}

void Editor::quitarCapa()
{
    if (!c())
        return;
    tocar();
    // Lo que estaba en un grupo pasa al grupo de afuera.
    const QString id = c()->id, afuera = c()->grupo;
    for (Capa &k : d()->capas) {
        if (k.grupo == id)
            k.grupo = afuera;
        if (k.mascara == id)
            k.mascara.clear();
    }
    d()->capas.removeAt(m_capa);
    m_capa = std::min(m_capa, int(d()->capas.size()) - 1);
    cambiado();
}

void Editor::moverCapa(int de, int a)
{
    Diapositiva *x = d();
    if (!x || de == a || de < 0 || a < 0 || de >= x->capas.size() || a >= x->capas.size())
        return;
    tocar(QStringLiteral("capas") + x->capas[de].id);
    x = d();
    x->capas.move(de, a);
    m_capa = a;
    cambiado();
}

void Editor::mover(Capa &k, const QString &tipo, qint64 dura)
{
    const double e = k.escala.inicial(), x = k.x.inicial(), y = k.y.inicial(), g = k.giro.inicial();
    for (Animable *a : {&k.x, &k.y, &k.escala, &k.giro, &k.opacidad})
        a->fijar(a->inicial());
    k.trayectoriaCurva = false;
    k.opacidad.fijar(std::max(k.opacidad.inicial(), tipo == u"aparecer" ? 1.0 : 0.0));
    if (k.opacidad.inicial() <= 0)
        k.opacidad.fijar(1);
    // Al desplazarse, una foto a pantalla completa crece lo justo para no descubrir el fondo.
    constexpr double paso = 0.05;
    const double amplia = k.tipo != TipoCapa::Texto && k.encaje == Encaje::Cubrir ? std::max(e, 1 + 2 * paso) : e;
    if (tipo == u"acercar") {
        k.escala.animar(e, e * 1.15, dura);
    } else if (tipo == u"alejar") {
        k.escala.animar(e * 1.15, e, dura);
    } else if (tipo == u"izquierda" || tipo == u"derecha") {
        const double s = tipo == u"izquierda" ? 1 : -1;
        k.escala.fijar(amplia);
        k.x.animar(x + s * paso, x - s * paso, dura);
    } else if (tipo == u"arriba" || tipo == u"abajo") {
        const double s = tipo == u"arriba" ? 1 : -1;
        k.escala.fijar(amplia);
        k.y.animar(y + s * paso, y - s * paso, dura);
    } else if (tipo == u"balanceo") {
        k.escala.fijar(k.tipo == TipoCapa::Texto ? e : std::max(e, 1.14));
        k.giro.animar(g - 2, g + 2, dura);
    } else if (tipo == u"arco") {
        k.escala.fijar(amplia);
        k.trayectoriaCurva = true;
        k.x = Animable(QList<Clave>{{0, x - paso, Curva::Lineal}, {dura / 2, x, Curva::Lineal}, {dura, x + paso}});
        k.y = Animable(QList<Clave>{{0, y + paso / 2, Curva::Lineal}, {dura / 2, y - paso / 2, Curva::Lineal}, {dura, y + paso / 2}});
    } else if (tipo == u"aparecer") {
        const qint64 cuarto = std::min(dura / 3, baseTiempo);
        k.opacidad = Animable(QList<Clave>{{0, 0}, {cuarto, 1}, {dura, 1}});
    }
}

void Editor::aplicarMovimiento(const QString &tipo)
{
    if (!c())
        return;
    tocar();
    if (tipo == u"recorrer") {
        // De una orilla a la otra de lo que no cabe en la pantalla.
        Capa &k = *c();
        k.encaje = Encaje::Cubrir;
        mover(k, QStringLiteral("quieto"), d()->duracion);
        k.giro.fijar(0);
        const QSizeF visto = tamanoBase(k, natural(k), m_p.lienzo) * k.escala.inicial();
        const double sobraX = std::max(0.0, visto.width() / m_p.lienzo.width() - 1) / 2,
                     sobraY = std::max(0.0, visto.height() / m_p.lienzo.height() - 1) / 2;
        k.x.animar(sobraX, -sobraX, d()->duracion);
        k.y.animar(sobraY, -sobraY, d()->duracion);
        if (sobraX < sobraY)
            k.x.fijar(0);
        else
            k.y.fijar(0);
    } else {
        mover(*c(), tipo, d()->duracion);
    }
    m_instante = 0;
    m_editando = true;
    cambiado();
}

void Editor::movimientoATodas(const QString &tipo)
{
    tocar();
    // «variado» alterna movimientos para que el pase no se sienta repetitivo.
    static const char *const ciclo[] = {"acercar", "izquierda", "alejar", "derecha", "arriba"};
    int n = 0;
    for (Diapositiva &x : m_p.diapositivas)
        if (Capa *foto = fotoDe(x))
            mover(*foto, tipo == u"variado" ? QLatin1String(ciclo[n++ % 5]) : tipo, x.duracion);
    cambiado();
}

void Editor::darEstiloFoto(int estilo, bool todas)
{
    if (!d() || estilo < 0 || estilo >= cuantosEstilosFoto)
        return;
    tocar();
    int n = 0;
    for (int i = 0; i < cuenta(); ++i)
        if (todas || i == m_actual)
            n += darEstilo(m_p.diapositivas[i], EstiloFoto(estilo));
    if (n == 0) {
        m_p = m_atras.takeLast();
        emit aviso(tr("Esta diapositiva no tiene una foto."), true);
        return;
    }
    if (const Capa *foto = fotoDe(*d()))
        m_capa = int(foto - d()->capas.constData());
    cambiado();
}

QVariantList Editor::trayectoria() const
{
    const Capa *k = c();
    if (!k || !m_editando || !(k->x.animado() || k->y.animado()))
        return {};
    const Diapositiva &x = m_p.diapositivas[m_actual];
    const QSizeF n = natural(*k);
    if (n.isEmpty())
        return {};
    QVariantList r;
    constexpr int pasos = 80;
    for (int i = 0; i <= pasos; ++i) {
        const QPointF q = transformar(x, *k, x.duracion * i / pasos, n, m_p.lienzo).map(QPointF(0.5, 0.5));
        r.append(QPointF(q.x() / m_p.lienzo.width(), q.y() / m_p.lienzo.height()));
    }
    return r;
}

QVariantList Editor::contorno(int i) const
{
    if (!m_editando || m_actual < 0 || i < 0 || i >= m_p.diapositivas[m_actual].capas.size())
        return {};
    const Diapositiva &x = m_p.diapositivas[m_actual];
    const QSizeF n = natural(x.capas[i]);
    // En el relato al infinito hay partes detrás de quien mira: no tiene un contorno que se pueda dibujar.
    if (n.isEmpty() || x.capas[i].animaTexto.recorrido == Recorrido::Infinito)
        return {};
    const QTransform t = transformar(x, x.capas[i], std::clamp<qint64>(m_instante, 0, x.duracion - 1), n, m_p.lienzo);
    QVariantList r;
    for (const QPointF &p : {QPointF(0, 0), QPointF(1, 0), QPointF(1, 1), QPointF(0, 1)}) {
        const QPointF q = t.map(p);
        r.append(QPointF(q.x() / m_p.lienzo.width(), q.y() / m_p.lienzo.height()));
    }
    return r;
}

int Editor::capaEn(double px, double py) const
{
    if (m_actual < 0)
        return -1;
    for (int i = int(m_p.diapositivas[m_actual].capas.size()) - 1; i >= 0; --i) {
        QPolygonF f;
        for (const QVariant &v : contorno(i))
            f << v.toPointF();
        if (m_p.diapositivas[m_actual].capas[i].visible && f.containsPoint({px, py}, Qt::WindingFill))
            return i;
    }
    return -1;
}

// ---------------------------------------------------------------- Música y lienzo

int Editor::pistaActual() const
{
    return m_p.audio.isEmpty() ? -1 : std::clamp(m_pista, 0, int(m_p.audio.size()) - 1);
}

void Editor::elegirPista(int i)
{
    m_pista = i;
    emit fichaCambio();
}

QVariantList Editor::pistas() const
{
    QVariantList r;
    for (const PistaAudio &a : m_p.audio) {
        const Medio *m = m_p.medio(a.medio);
        r.append(QVariantMap{{"nombre", m ? QFileInfo(m->ruta).completeBaseName() : QString()},
                             {"inicio", aSegundos(a.inicio)},
                             {"duracion", aSegundos(m_p.duracion(a))},
                             {"silencio", a.silencio},
                             {"falta", m_idsPerdidos.contains(a.medio)}});
    }
    return r;
}

QVariantMap Editor::musica() const
{
    if (m_p.audio.isEmpty())
        return {};
    const PistaAudio &a = m_p.audio[pistaActual()];
    const Medio *m = m_p.medio(a.medio);
    const qint64 salida = a.salida > 0 || !m ? a.salida : m->duracion;
    QVariantList puntos;
    if (a.curva.animado())
        for (const Clave &k : a.curva.claves())
            puntos.append(QPointF(aSegundos(k.t), k.v));
    return {{"nombre", m ? QFileInfo(m->ruta).completeBaseName() : QString()},
            {"ruta", m ? m->ruta : QString()},
            {"duracion", aSegundos(salida - a.entrada)},
            {"enPase", aSegundos(m_p.duracion(a))},
            {"largo", m ? aSegundos(m->duracion) : 0.0},
            {"inicio", aSegundos(a.inicio)},
            {"entrada", aSegundos(a.entrada)},
            {"salida", aSegundos(salida)},
            {"volumen", a.volumen},
            {"puntos", puntos},
            {"atenuar", a.atenuar},
            {"voz", a.voz},
            {"silencio", a.silencio},
            {"subida", aSegundos(a.subida)},
            {"bajada", aSegundos(a.bajada)},
            {"repetir", a.repetir},
            {"falta", m_idsPerdidos.contains(a.medio)}};
}

void Editor::cambiarMusica(const QString &campo, const QVariant &valor)
{
    if (m_p.audio.isEmpty())
        return;
    tocar(QStringLiteral("musica%1").arg(pistaActual()) + campo);
    PistaAudio &a = m_p.audio[pistaActual()];
    const Medio *m = m_p.medio(a.medio);
    const qint64 largo = m ? m->duracion : 0, minimo = baseTiempo / 5;
    const qint64 t = desdeSegundos(std::max(0.0, valor.toDouble()));
    if (campo == u"volumen") a.volumen = std::clamp(valor.toDouble(), 0.0, 4.0);
    else if (campo == u"subida") a.subida = t;
    else if (campo == u"bajada") a.bajada = t;
    else if (campo == u"inicio") a.inicio = t;
    else if (campo == u"entrada") a.entrada = std::min(t, std::max<qint64>(0, (a.salida > 0 ? a.salida : largo) - minimo));
    else if (campo == u"salida") a.salida = t >= largo ? 0 : std::max(t, a.entrada + minimo);
    else if (campo == u"repetir") a.repetir = valor.toBool();
    else if (campo == u"silencio") a.silencio = valor.toBool();
    else if (campo == u"voz") a.voz = valor.toBool();
    else if (campo == u"atenuar") a.atenuar = std::clamp(valor.toDouble(), 0.0, 1.0);
    else if (campo == u"sinCurva") a.curva.fijar(1);
    cambiado();
}

int Editor::ponerPuntoVolumen(int i, double t, double v)
{
    if (m_p.audio.isEmpty())
        return -1;
    tocar(QStringLiteral("curva%1").arg(pistaActual()));
    PistaAudio &a = m_p.audio[pistaActual()];
    QList<Clave> claves = a.curva.claves();
    const qint64 dura = m_p.duracion(a);
    if (!a.curva.animado()) // la primera vez, la línea va de extremo a extremo
        claves = {{0, claves.first().v}, {dura, claves.first().v}};
    qint64 en = std::clamp<qint64>(desdeSegundos(t), 0, dura);
    v = std::clamp(v, 0.0, 2.0);
    if (i < 0) {
        i = 0;
        while (i < claves.size() && claves[i].t <= en)
            ++i;
        claves.insert(i, {en, v});
    } else if (i < claves.size()) {
        // Un punto no rebasa a sus vecinos.
        if (i > 0)
            en = std::max(en, claves[i - 1].t + 1);
        if (i + 1 < claves.size())
            en = std::min(en, claves[i + 1].t - 1);
        claves[i] = {en, v};
    }
    for (Clave &k : claves)
        k.curva = Curva::Lineal;
    a.curva = Animable(claves);
    cambiado();
    return i;
}

void Editor::quitarPuntoVolumen(int i)
{
    if (m_p.audio.isEmpty())
        return;
    tocar();
    PistaAudio &a = m_p.audio[pistaActual()];
    QList<Clave> claves = a.curva.claves();
    if (i >= 0 && i < claves.size() && claves.size() > 1)
        claves.removeAt(i);
    a.curva = Animable(claves);
    cambiado();
}

QVariantList Editor::listaSonidos() const
{
    QVariantList r;
    for (const EfectoSonido &e : efectosSonido())
        r.append(QVariantMap{{"id", QLatin1String(e.id)},
                             {"nombre", QCoreApplication::translate("Sonidos", e.nombre)},
                             {"ambiente", e.ambiente}});
    return r;
}

void Editor::ponerPista(const Medio &m, PistaAudio a)
{
    a.id = nuevoId();
    a.medio = capaDe(m).medio;
    m_p.audio.append(a);
    m_pista = int(m_p.audio.size()) - 1;
}

void Editor::agregarSonido(const QString &id)
{
    const auto &lista = efectosSonido();
    const auto e = std::find_if(lista.begin(), lista.end(), [&](const EfectoSonido &x) { return id == QLatin1String(x.id); });
    if (e == lista.end())
        return;
    // El nombre del archivo es el que se ve en la pista.
    const QString carpeta = m_carpetaAuto + QStringLiteral("/sonidos"),
                  ruta = carpeta + u'/' + QCoreApplication::translate("Sonidos", e->nombre) + QStringLiteral(".wav");
    const qint64 donde = m_posicion;
    QThreadPool::globalInstance()->start([this, id, carpeta, ruta, donde, ambiente = e->ambiente] {
        std::optional<Medio> m;
        QDir().mkpath(carpeta);
        if (QFileInfo::exists(ruta) || escribirWav(ruta, generarSonido(id), 2))
            m = analizarMedio(ruta, nullptr);
        QMetaObject::invokeMethod(this, [=, this] {
            if (!m) {
                emit aviso(tr("No se pudo crear el sonido."), true);
                return;
            }
            tocar();
            PistaAudio a;
            a.inicio = donde;
            a.subida = a.bajada = ambiente ? baseTiempo : 0;
            a.repetir = ambiente;
            a.volumen = ambiente ? 0.5 : 0.9;
            ponerPista(*m, a);
            cambiado();
        });
    });
}

void Editor::grabarVoz()
{
    if (!cuenta() || m_grabador.activo())
        return;
#if QT_CONFIG(permissions)
    const QMicrophonePermission permiso;
    switch (qApp->checkPermission(permiso)) {
    case Qt::PermissionStatus::Undetermined:
        qApp->requestPermission(permiso, this, [this](const QPermission &p) {
            if (p.status() == Qt::PermissionStatus::Granted)
                empezarGrabacion();
            else
                emit aviso(tr("Sin permiso para usar el micrófono no se puede grabar."), true);
        });
        return;
    case Qt::PermissionStatus::Denied:
        emit aviso(tr("La app no tiene permiso para usar el micrófono. Puedes darlo en los ajustes de tu equipo."), true);
        return;
    case Qt::PermissionStatus::Granted:
        break;
    }
#endif
    empezarGrabacion();
}

void Editor::empezarGrabacion()
{
    pausar();
    if (m_posicion >= m_p.duracion() - 1)
        m_posicion = 0;
    const QString carpeta = m_carpetaAuto + QStringLiteral("/medios");
    QDir().mkpath(carpeta);
    m_rutaVoz = carpeta + u'/' + tr("Voz %1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"))) + QStringLiteral(".wav");
    if (!m_grabador.iniciar(m_rutaVoz)) {
        emit aviso(tr("No se pudo usar el micrófono. Revisa que esté conectado."), true);
        return;
    }
    m_inicioVoz = m_posicion;
    emit cambioGrabacion();
    reproducir();
}

void Editor::terminarGrabacion()
{
    if (!m_grabador.activo())
        return;
    const double segundos = m_grabador.detener();
    emit cambioGrabacion();
    const auto m = segundos > 0.2 ? analizarMedio(m_rutaVoz, nullptr) : std::nullopt;
    if (!m) {
        QFile::remove(m_rutaVoz);
        emit aviso(tr("La grabación quedó vacía. Revisa el micrófono."), true);
        return;
    }
    tocar();
    // La música que ya estaba baja sola mientras se escucha la voz.
    for (PistaAudio &a : m_p.audio)
        if (!a.voz && a.atenuar == 0)
            a.atenuar = 0.6;
    PistaAudio a;
    a.inicio = m_inicioVoz;
    a.subida = a.bajada = baseTiempo / 20;
    a.voz = true;
    ponerPista(*m, a);
    cambiado();
}

void Editor::quitarMusica()
{
    if (m_p.audio.isEmpty())
        return;
    tocar();
    m_p.audio.removeAt(pistaActual());
    cambiado();
}

QStringList Editor::listaMovimientosTexto() const
{
    // En el orden de MovimientoTexto.
    return {tr("Sin animación"), tr("Aparecer"), tr("Subir"), tr("Bajar"), tr("De lado"), tr("Crecer"), tr("Girar"),
            tr("Máquina de escribir"), tr("Enfocarse"), tr("Estreno de cine"), tr("Caer"), tr("Rebotar"), tr("Golpe"),
            tr("Resorte"), tr("Voltearse"), tr("Puerta"), tr("Rodar"), tr("Ola"), tr("Remolino"), tr("Reunirse"),
            tr("Descubrir"), tr("Asomarse"), tr("Abrirse"), tr("Destello"), tr("Al rojo vivo"), tr("Prender neón"),
            tr("Falla digital"), tr("Ráfaga"), tr("Caída libre"), tr("Desde lejos"), tr("Humo"), tr("Polvo"), tr("Tinta"),
            tr("Persiana"), tr("Acordeón")};
}

QStringList Editor::listaPermanencias() const
{
    // En el orden de Permanencia.
    return {tr("Quieto"), tr("Ola"), tr("Saltos"), tr("Mecerse"), tr("Temblor"), tr("Flotar"), tr("Latido"), tr("Vueltas"),
            tr("Neón que parpadea"), tr("Falla digital"), tr("Separarse poco a poco"), tr("Acercarse poco a poco"),
            tr("Brillo que pasa"), tr("Reflector"), tr("Arcoíris"), tr("Fuego")};
}

QStringList Editor::listaRecorridos() const
{
    // En el orden de Recorrido.
    return {tr("Se queda en su lugar"), tr("Sube, como los créditos"), tr("Baja"), tr("Cruza hacia la izquierda"), tr("Cruza hacia la derecha"),
            tr("Se aleja hacia el horizonte")};
}

QVariantList Editor::listaTitulos() const
{
    QVariantList r;
    const auto t = [](const char *x) { return *x ? QCoreApplication::translate("Titulos", x) : QString(); };
    for (const TipoTitulo &k : mf::titulos())
        r.append(QVariantMap{{"id", QLatin1String(k.id)}, {"nombre", t(k.nombre)}, {"nota", t(k.nota)}, {"clase", int(k.clase)},
                             {"linea1", t(k.linea1)}, {"linea2", t(k.linea2)}});
    return r;
}

void Editor::usarTitulo(const QString &id, const QString &linea1, const QString &linea2, bool enDiapositivaNueva)
{
    const auto &todos = mf::titulos();
    const auto k = std::find_if(todos.begin(), todos.end(), [&](const TipoTitulo &x) { return id == QLatin1String(x.id); });
    if (k == todos.end())
        return;
    const auto ejemplo = [](const char *x) { return *x ? QCoreApplication::translate("Titulos", x) : QString(); };
    const bool propio = !linea1.trimmed().isEmpty();
    const QString uno = propio ? linea1.trimmed() : ejemplo(k->linea1), dos = propio || !linea2.trimmed().isEmpty() ? linea2.trimmed() : ejemplo(k->linea2);
    pausar();
    tocar();
    const bool nueva = enDiapositivaNueva || m_actual < 0;
    if (nueva) {
        Diapositiva n;
        n.id = nuevoId();
        n.nombre = QCoreApplication::translate("Titulos", k->nombre);
        n.fondo = Qt::black;
        // Un título de apertura va antes de la primera foto; los demás, después de la elegida.
        m_actual = m_actual == 0 && k->clase == ClaseTitulo::Apertura ? 0 : std::min(m_actual + 1, cuenta());
        m_p.diapositivas.insert(m_actual, n);
    }
    const qint64 antes = m_p.solape(m_actual);
    Titulo r = armarTitulo(id, uno, dos, m_p.lienzo, antes, antes + 6 * baseTiempo);
    Diapositiva &x = *d();
    const Capa *foto = principalDe(x);
    const bool pasa = r.capas[r.principal].animaTexto.recorrido != Recorrido::Ninguno && r.capas[r.principal].animaTexto.recorrido != Recorrido::Izquierda;
    if (nueva)
        x.duracion = desdeSegundos(r.segundos) + antes;
    else if (pasa && !(foto && foto->tipo == TipoCapa::Video) && x.duracion < desdeSegundos(r.segundos) + antes)
        x.cambiarDuracion(desdeSegundos(r.segundos) + antes); // los créditos necesitan tiempo para leerse
    // Termina antes de que empiece el cambio a la siguiente.
    qint64 fin = x.duracion - (m_actual + 1 < cuenta() ? m_p.solape(m_actual + 1) : 0);
    if (fin < antes + baseTiempo)
        fin = x.duracion;
    r = armarTitulo(id, uno, dos, m_p.lienzo, antes, fin);
    if (!nueva) {
        r.capas = r.velo + r.capas;
        r.principal += int(r.velo.size());
    }
    for (Capa &c : r.capas)
        if (c.hasta == 0 && fin < x.duracion)
            c.hasta = fin;
    if (nueva)
        x.capas = r.fondo;
    if (r.capas.size() > 1) {
        // Juntas en un grupo, se mueven y se escalan como una sola.
        Capa g;
        g.id = nuevoId();
        g.nombre = QCoreApplication::translate("Titulos", k->nombre);
        g.tipo = TipoCapa::Grupo;
        for (Capa &c : r.capas)
            c.grupo = g.id;
        r.capas.append(g);
    }
    m_capa = int(x.capas.size()) + r.principal;
    x.capas += r.capas;
    m_instante = momentoVisible(x, x.capas[m_capa]);
    m_editando = true;
    m_posicion = m_p.inicio(m_actual) + std::min(m_instante, x.duracion - 1);
    cambiado();
}

qint64 Editor::momentoVisible(const Diapositiva &x, const Capa &c) const
{
    const auto &a = c.animaTexto;
    const qint64 fin = c.termina(x.duracion), dura = fin - c.desde;
    if (a.recorrido != Recorrido::Ninguno)
        return c.desde + dura / 2;
    const qint64 desde = c.desde + (a.entra == MovimientoTexto::Ninguno ? 0 : std::min(a.duraEntrada, dura / 2));
    const qint64 hasta = fin - (a.sale == MovimientoTexto::Ninguno ? 1 : std::min(a.duraSalida, dura / 2));
    return m_instante >= desde && m_instante <= hasta ? m_instante : desde;
}

void Editor::verTitulo()
{
    if (!d())
        return;
    pausar();
    irA(aSegundos(m_p.inicio(m_actual) + std::max<qint64>(0, (c() ? c()->desde : 0) - baseTiempo / 4)));
    reproducir();
}

void Editor::escribirMuestras(const QString &linea1, const QString &linea2)
{
    m_miniaturas->fijarTexto(c() ? *c() : Capa(), linea1, linea2);
    ++m_muestras;
    emit muestrasCambio();
}

QVariantMap Editor::marca() const
{
    const Medio *m = m_p.medio(m_p.marca.medio);
    if (!m)
        return {};
    return {{"nombre", QFileInfo(m->ruta).fileName()},
            {"lugar", m_p.marca.lugar},
            {"tamano", m_p.marca.tamano},
            {"margen", m_p.marca.margen},
            {"opacidad", m_p.marca.opacidad}};
}

void Editor::importarMarca(const QUrl &archivo)
{
    leerArchivos({archivo}, [this](const QList<Medio> &medios) {
        if (medios.first().tipo != TipoMedio::Imagen) {
            emit aviso(tr("Elige una imagen para tu marca."), true);
            return;
        }
        tocar();
        m_p.marca.medio = capaDe(medios.first()).medio;
        cambiado();
    });
}

void Editor::cambiarMarca(const QString &campo, double valor)
{
    if (m_p.marca.medio.isEmpty())
        return;
    tocar(QStringLiteral("marca") + campo);
    Marca &m = m_p.marca;
    if (campo == u"lugar") m.lugar = std::clamp(int(valor), 0, 8);
    else if (campo == u"tamano") m.tamano = std::clamp(valor, 0.01, 1.0);
    else if (campo == u"margen") m.margen = std::clamp(valor, 0.0, 0.5);
    else if (campo == u"opacidad") m.opacidad = std::clamp(valor, 0.0, 1.0);
    cambiado();
}

void Editor::quitarMarca()
{
    if (m_p.marca.medio.isEmpty())
        return;
    tocar();
    m_p.marca = {};
    cambiado();
}

QVariantList Editor::listaPlantillas() const
{
    QVariantList r;
    for (const InfoPlantilla &p : mf::plantillas())
        r.append(QVariantMap{{"id", QLatin1String(p.id)}, {"nombre", QCoreApplication::translate("Plantillas", p.nombre)}, {"nota", QCoreApplication::translate("Plantillas", p.nota)}});
    return r;
}

void Editor::usarPlantilla(const QString &id, const QString &titulo, const QString &cierre, bool conservar, bool conMusica)
{
    if (!cuenta())
        return;
    pausar();
    tocar();
    m_p = conPlantilla(m_p, id, titulo, cierre, conservar);
    m_actual = 0;
    m_capa = -1;
    m_instante = 0;
    m_posicion = 0;
    bool cabe = true;
    if (conMusica && !conservar && !m_p.audio.isEmpty()) {
        const Proyecto antes = m_p;
        // Con menos de un segundo por foto no se alcanza a ver nada.
        const double cancion = musica()["duracion"].toDouble();
        cabe = cancion >= cuenta() && m_p.ajustarDuracion(desdeSegundos(cancion));
        if (!cabe)
            m_p = antes;
    }
    cambiado();
    if (!cabe)
        emit aviso(tr("La canción es demasiado corta para tantas diapositivas, así que el pase conservó su duración."), true);
}

void Editor::prepararMuestras()
{
    m_miniaturas->fijar(m_p, d() ? d()->id : QString());
    escribirMuestras({}, {});
}

void Editor::variarTransiciones()
{
    if (cuenta() < 2)
        return;
    tocar();
    // Todas menos el corte, sin repetir hasta agotarlas y en otro orden cada vez.
    QStringList tipos;
    for (const TipoTransicion &t : mf::transiciones())
        if (t.numero > 0)
            tipos.append(QLatin1String(t.id));
    std::shuffle(tipos.begin(), tipos.end(), *QRandomGenerator::global());
    for (int i = 1; i < cuenta(); ++i) {
        Transicion &t = m_p.diapositivas[i].transicion;
        t.tipo = tipos[i % tipos.size()];
        t.duracion = std::max<qint64>(t.duracion, baseTiempo * 3 / 2);
    }
    cambiado();
}

void Editor::ajustarAMusica()
{
    const QVariantMap m = musica();
    if (m.isEmpty())
        return;
    tocar();
    if (!m_p.ajustarDuracion(desdeSegundos(m["duracion"].toDouble()))) {
        m_p = m_atras.takeLast();
        emit aviso(tr("La canción es demasiado corta para tantas diapositivas."), true);
        return;
    }
    cambiado();
}

void Editor::ajustarAlRitmo(int cada)
{
    const Medio *m = m_p.audio.isEmpty() ? nullptr : m_p.medio(m_p.audio[pistaActual()].medio);
    if (!m || cuenta() < 2 || m_buscandoRitmo)
        return;
    m_buscandoRitmo = true;
    emit cambioRitmo();
    QThreadPool::globalInstance()->start([this, cada, ruta = m->ruta, proyecto = m_p.id, id = m_p.audio[pistaActual()].id] {
        const QList<qint64> golpes = golpesDe(ruta);
        QMetaObject::invokeMethod(this, [=, this] {
            m_buscandoRitmo = false;
            emit cambioRitmo();
            // Mientras se buscaba, la persona pudo abrir otro pase o quitar la pista.
            const auto a = std::find_if(m_p.audio.cbegin(), m_p.audio.cend(), [&](const PistaAudio &x) { return x.id == id; });
            const Medio *medio = a == m_p.audio.cend() ? nullptr : m_p.medio(a->medio);
            if (m_p.id != proyecto || !medio)
                return;
            const qint64 tramo = (a->salida > 0 ? a->salida : medio->duracion) - a->entrada;
            QList<qint64> enPase;
            for (qint64 vuelta = 0; tramo > 0 && vuelta < (a->repetir ? 3600 * baseTiempo : 1); vuelta += tramo)
                for (qint64 g : golpes)
                    if (g >= a->entrada && g < a->entrada + tramo)
                        enPase.append(a->inicio + vuelta + g - a->entrada);
            Proyecto nuevo = m_p;
            const int n = enPase.size() < 2 ? 0 : nuevo.alRitmo(enPase, cada);
            if (n == 0) {
                emit aviso(tr("No encontré un ritmo claro en esta canción."), true);
                return;
            }
            tocar();
            m_p = nuevo;
            cambiado();
            emit aviso(n == cuenta() - 1 ? tr("Las fotos ya cambian al ritmo de la canción.")
                                         : tr("%1 de %2 cambios quedaron al ritmo: la canción se acaba antes que el pase.").arg(n).arg(cuenta() - 1),
                       false);
        });
    });
}

void Editor::cambiarLienzo(int ancho, int alto)
{
    if (ancho < 16 || alto < 16 || QSize(ancho, alto) == m_p.lienzo)
        return;
    tocar();
    m_p.lienzo = {ancho & ~1, alto & ~1};
    cambiado();
}

void Editor::cambiarGama(bool amplia)
{
    if (amplia == m_p.gamaAmplia)
        return;
    tocar();
    m_p.gamaAmplia = amplia;
    cambiado();
}

void Editor::cambiarCuadros(int num, int den)
{
    if (num < 1 || den < 1)
        return;
    tocar();
    m_p.cuadrosNum = num;
    m_p.cuadrosDen = den;
    cambiado();
}

// ---------------------------------------------------------------- Exportar

QSize Editor::tamanoPara(int alto) const
{
    const double f = double(alto) / std::min(m_p.lienzo.width(), m_p.lienzo.height());
    return QSize(int(std::lround(m_p.lienzo.width() * f / 2)) * 2, int(std::lround(m_p.lienzo.height() * f / 2)) * 2);
}

static QString conExtension(QString ruta, const QString &extension)
{
    if (!ruta.startsWith(u"content:") && QFileInfo(ruta).suffix().isEmpty())
        ruta += extension;
    return ruta;
}

void Editor::exportar(const QUrl &archivo, int alto, int calidad, bool rapido, bool av1, bool estela)
{
    AjustesVideo a;
    a.tamano = tamanoPara(alto);
    a.calidad = calidad;
    a.preferirEquipo = rapido && !av1;
    a.av1 = av1;
    a.desenfoqueMovimiento = estela;
    if (movil())
        a.velocidad = QStringLiteral("veryfast");
    const QString ruta = conExtension(rutaDe(archivo), QStringLiteral(".mp4"));
    encargar(ruta, QStringLiteral("video"), [p = m_p, ruta, a](QOffscreenSurface *s, const auto &avance) {
        return mf::exportar(p, ruta, a, s, avance);
    });
}

void Editor::exportarWeb(const QUrl &archivo, int alto)
{
    AjustesVideo a;
    a.tamano = tamanoPara(alto);
    a.calidad = 22;
    if (movil())
        a.velocidad = QStringLiteral("veryfast");
    const QString ruta = conExtension(rutaDe(archivo), QStringLiteral(".html"));
    encargar(ruta, QStringLiteral("web"), [p = m_p, ruta, a, nombre = titulo()](QOffscreenSurface *s, const auto &avance) {
        return mf::exportarPaseWeb(p, ruta, nombre, a, s, avance);
    });
}

void Editor::compartir([[maybe_unused]] const QUrl &archivo)
{
#ifdef Q_OS_ANDROID
    const auto texto = [](const QString &t) { return QJniObject::fromString(t); };
    const QMimeDatabase tipos;
    const QString tipo = tipos.mimeTypeForFile(rutaDe(archivo), QMimeDatabase::MatchExtension).name();
    const QJniObject uri = QJniObject::callStaticObjectMethod("android/net/Uri", "parse", "(Ljava/lang/String;)Landroid/net/Uri;",
                                                              texto(archivo.toString(QUrl::FullyEncoded)).object<jstring>());
    QJniObject pide("android/content/Intent", "(Ljava/lang/String;)V", texto(QStringLiteral("android.intent.action.SEND")).object<jstring>());
    pide.callObjectMethod("setType", "(Ljava/lang/String;)Landroid/content/Intent;", texto(tipo).object<jstring>());
    pide.callObjectMethod("putExtra", "(Ljava/lang/String;Landroid/os/Parcelable;)Landroid/content/Intent;",
                          texto(QStringLiteral("android.intent.extra.STREAM")).object<jstring>(), uri.object());
    pide.callObjectMethod("addFlags", "(I)Landroid/content/Intent;", jint(1)); // permiso para leerlo
    const QJniObject menu = QJniObject::callStaticObjectMethod(
        "android/content/Intent", "createChooser", "(Landroid/content/Intent;Ljava/lang/CharSequence;)Landroid/content/Intent;",
        pide.object(), texto(tr("Compartir")).object<jstring>());
    QtAndroidPrivate::startActivity(menu, 0);
#endif
}

void Editor::mostrarArchivo(const QUrl &archivo)
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(rutaDe(archivo)).absolutePath()));
}

void Editor::exportarDvd(const QUrl &archivo, bool pal)
{
    const QString ruta = conExtension(rutaDe(archivo), QStringLiteral(".iso"));
    encargar(ruta, QStringLiteral("disco"), [p = m_p, ruta, pal, nombre = titulo()](QOffscreenSurface *s, const auto &avance) {
        return mf::exportarDvd(p, ruta, nombre, pal, s, avance);
    });
}

void Editor::exportarBluRay(const QUrl &carpeta)
{
    const QString ruta = rutaLibre(rutaDe(carpeta) + u'/' + titulo());
    encargar(ruta, QStringLiteral("disco"), [p = m_p, ruta](QOffscreenSurface *s, const auto &avance) {
        return mf::exportarBluRay(p, ruta, s, avance);
    });
}

void Editor::exportarImagenes(const QUrl &destino, int alto, const QString &formato)
{
    if (!cuenta())
        return;
    AjustesImagenes a;
    a.tamano = tamanoPara(alto);
    a.formato = formato;
    QString ruta = rutaDe(destino);
    if (QFileInfo(ruta).isDir()) {
        ruta = rutaLibre(ruta + u'/' + titulo());
        if (!QDir().mkpath(ruta)) {
            emit aviso(tr("No se pudo escribir en la carpeta elegida."), true);
            return;
        }
    }
    encargar(ruta, QStringLiteral("imagenes"), [p = m_p, ruta, a](QOffscreenSurface *s, const auto &avance) {
        return mf::exportarImagenes(p, ruta, a, s, avance);
    });
}

void Editor::exportarRespaldo(const QUrl &archivo)
{
    const QString ruta = conExtension(rutaDe(archivo), QStringLiteral(".zip"));
    encargar(ruta, QStringLiteral("respaldo"), [p = m_p, ruta](QOffscreenSurface *, const auto &avance) {
        return mf::exportarRespaldo(p, ruta, avance);
    });
}

void Editor::encargar(const QString &ruta, const QString &tipo, HiloExportacion::Trabajo trabajo)
{
    if (!cuenta())
        return;
    if (m_perdidos) {
        emit aviso(tr("Faltan archivos en este pase. Búscalos antes de exportar."), true);
        return;
    }
    // Dos encargos al mismo archivo se estorbarían: el que espera se cambia por el nuevo.
    m_encargos.removeIf([&](const Encargo &e) { return e.ruta == ruta && e.estado != Encargo::EnCurso; });
    if (std::any_of(m_encargos.cbegin(), m_encargos.cend(), [&](const Encargo &e) { return e.ruta == ruta; })) {
        emit aviso(tr("Ese archivo se está exportando ahora. Elige otro nombre."), true);
        return;
    }
    pausar();
    m_encargos.append({nuevoId(), ruta, tipo, std::move(trabajo), Encargo::EnEspera, {}});
    emit exportacionesCambio();
    siguienteExportacion();
}

void Editor::siguienteExportacion()
{
    if (m_exportacion)
        return;
    const auto e = std::find_if(m_encargos.begin(), m_encargos.end(), [](const Encargo &x) { return x.estado == Encargo::EnEspera; });
    if (e == m_encargos.end())
        return;
    e->estado = Encargo::EnCurso;
    m_avance = 0;
    m_trabajado = 0;
    m_enPausa = false;
    m_relojExportacion.start();
    m_exportacion = std::make_unique<HiloExportacion>(std::move(e->trabajo));
    e->trabajo = nullptr;
    connect(m_exportacion.get(), &HiloExportacion::avance, this, [this](double v) {
        m_avance = v;
        emit exportacionCambio();
    });
    connect(m_exportacion.get(), &QThread::finished, this, [this, id = e->id] {
        const ResultadoExportacion r = m_exportacion->resultado;
        m_exportacion.reset();
        m_enPausa = false;
        const auto x = std::find_if(m_encargos.begin(), m_encargos.end(), [&](const Encargo &y) { return y.id == id; });
        QString ruta, tipo;
        if (x != m_encargos.end()) {
            ruta = x->ruta;
            tipo = x->tipo;
            x->estado = r.bien ? Encargo::Lista : Encargo::Fallida;
            x->error = r.error;
            if (r.cancelada)
                m_encargos.erase(x);
        }
        siguienteExportacion();
        emit exportacionCambio();
        emit exportacionesCambio();
        if (r.bien)
            emit exportacionLista(ruta.startsWith(u"content:") ? QUrl(ruta) : QUrl::fromLocalFile(ruta), tipo);
        else if (!r.cancelada)
            emit aviso(tr("No se pudo exportar: %1").arg(r.error), true);
    });
    m_exportacion->start(QThread::LowPriority);
    emit exportacionCambio();
    emit exportacionesCambio();
}

double Editor::restante() const
{
    const double ms = double(m_trabajado + (m_enPausa || !m_exportacion ? 0 : m_relojExportacion.elapsed()));
    return m_avance < 0.01 || ms < 2000 ? -1 : ms * (1 - m_avance) / m_avance / 1000;
}

QVariantList Editor::listaExportaciones() const
{
    static const char *const estados[] = {"espera", "curso", "lista", "fallida"};
    QVariantList r;
    for (const Encargo &e : m_encargos) {
        const QUrl url = e.ruta.startsWith(u"content:") ? QUrl(e.ruta) : QUrl::fromLocalFile(e.ruta);
        r.append(QVariantMap{{"id", e.id}, {"nombre", QFileInfo(url.path()).fileName()}, {"archivo", url}, {"tipo", e.tipo},
                             {"estado", QLatin1String(estados[e.estado])}, {"error", e.error}});
    }
    return r;
}

void Editor::pausarExportacion(bool si)
{
    if (!m_exportacion || si == m_enPausa)
        return;
    m_enPausa = si;
    if (si)
        m_trabajado += m_relojExportacion.elapsed();
    else
        m_relojExportacion.restart();
    m_exportacion->pausar(si);
    emit exportacionCambio();
}

void Editor::quitarExportacion(const QString &id)
{
    const auto e = std::find_if(m_encargos.begin(), m_encargos.end(), [&](const Encargo &x) { return x.id == id; });
    if (e == m_encargos.end())
        return;
    if (e->estado == Encargo::EnCurso) {
        m_exportacion->cancelar(); // sale de la lista cuando el hilo termina
        return;
    }
    m_encargos.erase(e);
    emit exportacionesCambio();
}

} // namespace mf
