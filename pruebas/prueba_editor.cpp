// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/editor.h"
#include "app/miniaturas.h"
#include "medios/ritmo.h"
#include "medios/sonidos.h"
#include "medios/mezclador.h"
#include "nucleo/archivo.h"
#include "render/compositor.h"
#include "render/iconos.h"

#include <QAbstractItemModelTester>
#include <QFontDatabase>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QtTest>

#include <numbers>

using namespace mf;

class PruebaEditor : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;
    QList<QUrl> m_fotos;

    static bool esperarImportacion(Editor &e, int cuenta)
    {
        return QTest::qWaitFor([&] { return e.cuenta() == cuenta && !e.importando(); }, 10000);
    }

    // Un WAV de un canal a 48 kHz.
    static void escribirWav(const QString &ruta, int segundos, const std::function<qint16(int)> &onda)
    {
        const int n = 48000 * segundos;
        QByteArray pcm(n * 2, 0);
        for (int i = 0; i < n; ++i)
            reinterpret_cast<qint16 *>(pcm.data())[i] = onda(i);
        auto le = [](quint32 v, int b) { return QByteArray(reinterpret_cast<const char *>(&v), b); };
        QFile f(ruta);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("RIFF" + le(quint32(pcm.size()) + 36, 4) + "WAVEfmt " + le(16, 4) + le(1, 2) + le(1, 2) + le(48000, 4)
                + le(96000, 4) + le(2, 2) + le(16, 2) + "data" + le(quint32(pcm.size()), 4) + pcm);
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        // Sin nombres, QSettings no guarda nada en Windows.
        QCoreApplication::setOrganizationName(QStringLiteral("Maneja-Fotos-MX"));
        QCoreApplication::setApplicationName(QStringLiteral("prueba"));
        for (const QString &f : QDir(":/fuentes").entryList())
            QFontDatabase::addApplicationFont(":/fuentes/" + f);
        for (int i = 0; i < 4; ++i) {
            QImage im(300 + i * 100, 300, QImage::Format_RGB32);
            im.fill(QColor::fromHsv(i * 80, 200, 200));
            const QString ruta = m_dir.filePath(QStringLiteral("foto %1.png").arg(i));
            QVERIFY(im.save(ruta));
            m_fotos.append(QUrl::fromLocalFile(ruta));
        }
    }

    void importarOrdenarDeshacer()
    {
        Editor e(nullptr);
        QAbstractItemModelTester revisor(e.diapositivas(), QAbstractItemModelTester::FailureReportingMode::QtTest);
        e.importar(m_fotos);
        QVERIFY(esperarImportacion(e, 4));
        QCOMPARE(e.duracion(), 17.0);
        QVERIFY(e.modificado());

        auto nombre = [&](int i) { return e.proyecto().diapositivas[i].nombre; };
        QCOMPARE(nombre(0), "foto 0");
        e.moverDiapositiva(0, 3);
        QCOMPARE(nombre(3), "foto 0");
        QCOMPARE(e.actual(), 3);
        e.elegirDiapositiva(1);
        e.quitarDiapositiva();
        QCOMPARE(e.cuenta(), 3);
        e.deshacer();
        QCOMPARE(e.cuenta(), 4);
        e.deshacer();
        QCOMPARE(nombre(0), "foto 0");
        e.rehacer();
        QCOMPARE(nombre(3), "foto 0");
        e.deshacer();
        e.deshacer();
        QCOMPARE(e.cuenta(), 0);
        QVERIFY(!e.puedeDeshacer());
    }

    void arrastreSeDeshaceJunto()
    {
        Editor e(nullptr);
        e.importar({m_fotos[0]});
        QVERIFY(esperarImportacion(e, 1));
        for (int i = 1; i <= 50; ++i)
            e.cambiarCapa("escala", 1 + i * 0.01);
        QCOMPARE(e.capa()["escala"].toDouble(), 1.5);
        e.deshacer();
        QCOMPARE(e.capa()["escala"].toDouble(), 1.0);
    }

    void inicioYFinal()
    {
        Editor e(nullptr);
        e.importar({m_fotos[0]});
        QVERIFY(esperarImportacion(e, 1));
        e.cambiarCapa("animada", true);
        e.fijarInstante(e.diapositiva()["duracion"].toDouble());
        e.cambiarCapa("x", 0.25);
        e.fijarInstante(0);
        QCOMPARE(e.capa()["x"].toDouble(), 0.0);
        auto x = [&] { return e.proyecto().diapositivas[0].capas[0].x; };
        QCOMPARE(x().inicial(), 0.0);
        QCOMPARE(x().final(), 0.25);
        // Al cambiar la duración, el movimiento sigue abarcando toda la diapositiva.
        e.cambiarDiapositiva("duracion", 8.0);
        QCOMPARE(x().claves().last().t, desdeSegundos(8));
        QCOMPARE(e.contorno(0).size(), 4);

        // Una clave a la mitad, que se mueve, cambia de curva y se quita.
        e.fijarInstante(4);
        QCOMPARE(e.capa()["x"].toDouble(), 0.125);
        e.cambiarCapa("x", -0.2);
        QCOMPARE(x().claves().size(), 3);
        e.cambiarCurva(int(Curva::Escalon));
        e.moverClave(5);
        QCOMPARE(e.instante(), 5.0);
        QCOMPARE(x().en(desdeSegundos(7)), -0.2);
        QCOMPARE(x().en(desdeSegundos(8)), 0.25);
        e.quitarClave();
        QCOMPARE(x().claves().size(), 2);
        // Un ajuste que no se animaba empieza a hacerlo al cambiarlo en otro momento.
        e.fijarInstante(8);
        e.cambiarCapa("desenfoque", 1.0);
        QCOMPARE(e.proyecto().diapositivas[0].capas[0].ajustes.desenfoque.en(0), 0.0);
        e.fijarInstante(0);
        QCOMPARE(e.capaEn(0.5, 0.5), 0);
    }

    void gruposYMascaras()
    {
        Editor e(nullptr);
        e.importar({m_fotos[0]});
        QVERIFY(esperarImportacion(e, 1));
        e.agruparCapa();
        QCOMPARE(e.capa()["tipo"].toInt(), int(TipoCapa::Grupo));
        const QString grupo = e.proyecto().diapositivas[0].capas[1].id;
        e.cambiarCapa("grupo", grupo); // un grupo no cabe en sí mismo
        QCOMPARE(e.capa()["grupo"].toString(), QString());
        e.agregarColor();
        const QString color = e.proyecto().diapositivas[0].capas[2].id;
        e.elegirCapa(0);
        QCOMPARE(e.capa()["grupo"].toString(), grupo);
        e.cambiarCapa("mascara", color);
        e.duplicarDiapositiva();
        const Diapositiva &copia = e.proyecto().diapositivas[1];
        QCOMPARE(copia.capas[0].grupo, copia.capas[1].id);
        QCOMPARE(copia.capas[0].mascara, copia.capas[2].id);
        QVERIFY(copia.capas[0].grupo != grupo);
        e.elegirCapa(1);
        e.quitarCapa();
        QVERIFY(e.proyecto().diapositivas[1].capas[0].grupo.isEmpty());
    }

    void copiarAspecto()
    {
        Editor e(nullptr);
        e.importar({m_fotos[0], m_fotos[1]});
        QVERIFY(esperarImportacion(e, 2));
        e.elegirDiapositiva(0);
        e.cambiarCapa("brillo", 0.5);
        e.cambiarCapa("esquinas", 0.3);
        e.copiarAspecto();
        e.pegarAspecto(true);
        const Capa &otra = e.proyecto().diapositivas[1].capas[0];
        QCOMPARE(otra.ajustes.brillo.inicial(), 0.5);
        QCOMPARE(otra.silueta.esquinas, 0.3);
        QVERIFY(otra.medio != e.proyecto().diapositivas[0].capas[0].medio);
    }

    void guardarYRecuperar()
    {
        const QString ruta = m_dir.filePath("pase.mfmx");
        {
            Editor e(nullptr);
            e.descartarRecuperacion();
            e.importar(m_fotos);
            QVERIFY(esperarImportacion(e, 4));
            QVERIFY(e.guardarComo(QUrl::fromLocalFile(m_dir.filePath("pase"))));
            QVERIFY(QFile::exists(ruta));
            QVERIFY(!e.modificado());
            e.quitarDiapositiva();
            e.autoguardar(); // y se cierra sin guardar
        }
        Editor e(nullptr);
        QVERIFY(e.hayRecuperacion());
        e.recuperar();
        QCOMPARE(e.cuenta(), 3);
        QVERIFY(e.modificado());
        QCOMPARE(e.titulo(), "pase");
        QVERIFY(e.abrir(QUrl::fromLocalFile(ruta)));
        QCOMPARE(e.cuenta(), 4);
        QCOMPARE(e.perdidos(), 0);
        QVERIFY(!e.hayRecuperacion());
    }

    void exportar()
    {
        Editor e(nullptr);
        e.importar({m_fotos[0], m_fotos[1]});
        QVERIFY(esperarImportacion(e, 2));
        e.cambiarDiapositiva("duracion", 1.0);
        e.aplicarATodas("duracion");
        e.cambiarLienzo(1080, 1920);
        QSignalSpy lista(&e, &Editor::exportacionLista), aviso(&e, &Editor::aviso);
        e.exportar(QUrl::fromLocalFile(m_dir.filePath("vertical")), 180, 28);
        QVERIFY(e.exportando());
        QVERIFY(QTest::qWaitFor([&] { return !e.exportando(); }, 60000));
        QVERIFY2(aviso.isEmpty(), aviso.isEmpty() ? "" : qPrintable(aviso[0][0].toString()));
        QCOMPARE(lista.size(), 1);
        const auto m = analizarMedio(m_dir.filePath("vertical.mp4"), nullptr);
        QVERIFY(m);
        QCOMPARE(m->tamano, QSize(180, 320));
        // Cancelar no deja archivos a medias.
        e.exportar(QUrl::fromLocalFile(m_dir.filePath("cancelado.mp4")), 1080, 20);
        e.quitarExportacion(e.listaExportaciones().last().toMap()["id"].toString());
        QVERIFY(QTest::qWaitFor([&] { return !e.exportando(); }, 60000));
        QCOMPARE(lista.size(), 1);
        QVERIFY(QDir(m_dir.path()).entryList({"cancelado*"}).isEmpty());
    }

    void recorrerPanoramica()
    {
        QImage im(1200, 200, QImage::Format_RGB32);
        im.fill(Qt::blue);
        const QString ruta = m_dir.filePath("panorama.png");
        QVERIFY(im.save(ruta));
        Editor e(nullptr);
        e.importar({QUrl::fromLocalFile(ruta)});
        QVERIFY(esperarImportacion(e, 1));
        e.aplicarMovimiento("recorrer");
        // Empieza con la orilla izquierda pegada a la de la pantalla y termina con la derecha.
        const Diapositiva &d = e.proyecto().diapositivas[0];
        const QSizeF lienzo = e.proyecto().lienzo;
        const QRectF ini = transformar(d, d.capas[0], 0, im.size(), lienzo).mapRect(QRectF(0, 0, 1, 1)),
                     fin = transformar(d, d.capas[0], d.duracion, im.size(), lienzo).mapRect(QRectF(0, 0, 1, 1));
        QVERIFY(std::abs(ini.left()) < 1 && std::abs(fin.right() - lienzo.width()) < 1 && ini.width() > lienzo.width() * 3);
        QVERIFY(std::abs(ini.top()) < 1 && std::abs(ini.height() - lienzo.height()) < 1);
    }

    void iconosTrayectoriaYTemas()
    {
        Editor e(nullptr);
        e.importar({m_fotos[0], m_fotos[1]});
        QVERIFY(esperarImportacion(e, 2));
        e.elegirDiapositiva(0);
        QVERIFY(!e.listaIconos().isEmpty());
        e.agregarIcono("estrella");
        QCOMPARE(e.capa()["icono"].toString(), QString("estrella"));
        QVERIFY(e.trayectoria().isEmpty());
        QVERIFY(!e.contorno(1).isEmpty());
        e.aplicarMovimiento("arco");
        QVERIFY(e.capa()["curva"].toBool());
        QVERIFY(e.trayectoria().size() > 10);
        e.cambiarCapa("icono", "corazon");
        QCOMPARE(e.capa()["icono"].toString(), QString("corazon"));

        QVERIFY(!e.guardarTema("  "));
        QVERIFY(e.guardarTema("Mi tema"));
        QString id;
        for (const QVariant &t : e.temas())
            if (t.toMap()["nombre"] == "Mi tema")
                id = t.toMap()["id"].toString();
        QVERIFY(!id.isEmpty());
        Editor otro(nullptr);
        otro.importar({m_fotos[1]});
        QVERIFY(esperarImportacion(otro, 1));
        otro.usarTema(id);
        QCOMPARE(otro.cuenta(), 1);
        QCOMPARE(otro.proyecto().diapositivas[0].capas.size(), 2);
        QCOMPARE(otro.proyecto().diapositivas[0].capas[1].texto.icono, QString("corazon"));
        QVERIFY(otro.proyecto().diapositivas[0].capas[1].trayectoriaCurva);
        QCOMPARE(otro.proyecto().medios.size(), 1);
        otro.deshacer();
        QCOMPARE(otro.proyecto().diapositivas[0].capas.size(), 1);
        otro.borrarTema(id);
        for (const QVariant &t : otro.temas())
            QVERIFY(t.toMap()["id"] != id);
    }

    void reglasYColorPorCanal()
    {
        Editor e(nullptr);
        e.importar({m_fotos[0]});
        QVERIFY(esperarImportacion(e, 1));
        QCOMPARE(e.listaReglas().size(), cuantasReglas);
        QCOMPARE(e.listaOrdenes().size(), cuantosOrdenes);
        e.agregarRegla(2);
        e.cambiarRegla(0, 0.9, 1.5);
        QCOMPARE(e.capa()["reglas"].toList()[0].toMap()["fuerza"].toDouble(), 0.9);
        e.cambiarRegla(5, 1, 1);
        e.quitarRegla(0);
        QVERIFY(e.capa()["reglas"].toList().isEmpty());
        e.cambiarCapa("rojo", -0.4);
        e.cambiarCapa("mapa", 0.5);
        e.cambiarCapa("columnas", 200);
        QCOMPARE(e.capa()["rojo"].toDouble(), -0.4);
        QCOMPARE(e.capa()["columnas"].toInt(), maximoCortes);
        e.cambiarCapa("sinAjustes", true);
        QCOMPARE(e.capa()["mapa"].toDouble(), 0.0);
        e.congelarVideo(1); // una foto no se congela
        QCOMPARE(e.capa()["ritmo"].toDouble(), 1.0);
    }

    void transicionesYEstilosGuardados()
    {
        Editor e(nullptr);
        e.importar({m_fotos[0], m_fotos[1]});
        QVERIFY(esperarImportacion(e, 2));
        e.elegirDiapositiva(1);
        e.cambiarTransicion("cortina", 3);
        e.cambiarTransicion("entra.escala", 2.5);
        const QVariantMap t = e.diapositiva()["propia"].toMap();
        QCOMPARE(e.diapositiva()["transicion"].toString(), QString("propia"));
        QCOMPARE(t["cortina"].toInt(), 3);
        QCOMPARE(t["entra"].toMap()["escala"].toDouble(), 2.5);
        const int antes = int(e.transicionesPropias().size());
        e.guardarTransicion("Zoom");
        QCOMPARE(e.transicionesPropias().size(), antes + 1);
        e.elegirDiapositiva(0);
        e.usarTransicion(antes);
        QCOMPARE(e.diapositiva()["propia"].toMap()["nombre"].toString(), QString("Zoom"));
        e.borrarTransicion(antes);
        QCOMPARE(e.transicionesPropias().size(), antes);

        e.cambiarDiapositiva("fondo", QColor(Qt::red));
        QVERIFY(e.guardarEstilo("Rojo"));
        QString id;
        for (const QVariant &x : e.estilosPropios())
            if (x.toMap()["nombre"] == "Rojo")
                id = x.toMap()["id"].toString();
        QVERIFY(!id.isEmpty());
        e.elegirDiapositiva(1);
        e.usarEstilo(id, false);
        QCOMPARE(e.diapositiva()["fondo"].value<QColor>(), QColor(Qt::red));
        QCOMPARE(e.diapositiva()["transicion"].toString(), QString("propia"));
        e.borrarEstilo(id);
        for (const QVariant &x : e.estilosPropios())
            QVERIFY(x.toMap()["id"] != id);
    }

    void presentarConBotones()
    {
        Editor e(nullptr);
        e.importar({m_fotos[0], m_fotos[1], m_fotos[2]});
        QVERIFY(esperarImportacion(e, 3));
        e.elegirDiapositiva(0);
        e.cambiarDiapositiva("duracion", 1.0);
        e.cambiarDiapositiva("espera", true);
        e.agregarIcono("flecha");
        e.cambiarCapa("accion", int(TipoAccion::IrA));
        e.cambiarCapa("destinoNumero", 2);
        QCOMPARE(e.capa()["destinoNumero"].toInt(), 2);
        e.presentar(true);
        QVERIFY(e.presentando() && e.reproduciendo());
        QVERIFY(e.botonEn(0.5, 0.5) >= 0);
        QCOMPARE(e.botonEn(0.05, 0.05), -1);
        // Se detiene sola antes de la segunda.
        QTRY_VERIFY_WITH_TIMEOUT((e.latir(), !e.reproduciendo()), 4000);
        QVERIFY(e.posicion() < 1.01 && e.posicion() > 0.4);
        e.tocarPase(0.05, 0.05); // fuera del botón: sigue
        QVERIFY(e.reproduciendo());
        QTest::qWait(100);
        e.latir();
        QVERIFY(e.reproduciendo());
        e.pasar(-5);
        QCOMPARE(e.actual(), 0);
        e.tocarPase(0.5, 0.5);
        QCOMPARE(e.actual(), 2);
        QVERIFY(e.reproduciendo());
        e.presentar(false);
        QVERIFY(!e.presentando() && !e.reproduciendo());
    }

    void filaDeExportaciones()
    {
        Editor e(nullptr);
        e.importar({m_fotos[0], m_fotos[1]});
        QVERIFY(esperarImportacion(e, 2));
        e.cambiarDiapositiva("duracion", 1.0);
        e.aplicarATodas("duracion");
        QSignalSpy lista(&e, &Editor::exportacionLista), aviso(&e, &Editor::aviso);
        e.exportar(QUrl::fromLocalFile(m_dir.filePath("uno.mp4")), 180, 28);
        e.pausarExportacion(true);
        // Termina el cuadro que estaba haciendo; en una máquina ocupada, el primero puede tardar.
        double quieto = -1;
        for (int i = 0; i < 20 && quieto != e.avance(); ++i) {
            quieto = e.avance();
            QTest::qWait(500);
        }
        // En pausa no avanza, y lo que se edite no toca lo ya encargado.
        e.exportar(QUrl::fromLocalFile(m_dir.filePath("dos.mp4")), 180, 28, false, true);
        e.elegirDiapositiva(1);
        e.quitarDiapositiva();
        e.exportar(QUrl::fromLocalFile(m_dir.filePath("tres.mp4")), 180, 28);
        QCOMPARE(e.listaExportaciones().size(), 3);
        QTest::qWait(300);
        QCOMPARE(e.avance(), quieto);
        QVERIFY(lista.isEmpty());
        e.pausarExportacion(false);
        QVERIFY(QTest::qWaitFor([&] { return lista.size() + aviso.size() == 3; }, 60000));
        QVERIFY2(aviso.isEmpty(), aviso.isEmpty() ? "" : qPrintable(aviso[0][0].toString()));
        QVERIFY(!e.exportando());
        for (const auto &[nombre, codigo, dura] : {std::tuple("uno", "avc1", 1.5), {"dos", "av01", 1.5}, {"tres", "avc1", 1.0}}) {
            const QString ruta = m_dir.filePath(QString::fromLatin1(nombre) + ".mp4");
            const auto m = analizarMedio(ruta, nullptr);
            QVERIFY(m);
            QVERIFY2(std::abs(aSegundos(m->duracion) - dura) < 0.1, qPrintable(QString::number(aSegundos(m->duracion))));
            QFile f(ruta);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QVERIFY2(f.readAll().contains(codigo), nombre);
            // Se lee de vuelta con el color de la primera foto.
            bool cambio = false;
            const QColor c = LectorVideo(ruta).en(0, {320, 180}, &cambio).pixelColor(160, 90);
            QVERIFY2(std::abs(c.red() - 200) < 12 && c.green() < 60, qPrintable(c.name()));
        }
    }

    void pistasDeAudio()
    {
        const QString tono = m_dir.filePath("tono.wav");
        escribirWav(tono, 2, [](int i) { return qint16(i % 100 < 50 ? 8000 : -8000); });
        Editor e(nullptr);
        e.importar({m_fotos[0]});
        QVERIFY(esperarImportacion(e, 1));
        const QUrl wav = QUrl::fromLocalFile(tono);
        e.importarMusica(wav);
        QTRY_COMPARE(e.pistas().size(), 1);
        e.irA(3);
        e.importarMusica(wav, true);
        QTRY_COMPARE(e.pistas().size(), 2);
        QCOMPARE(e.pistaActual(), 1);
        QCOMPARE(e.musica()["inicio"].toDouble(), 3.0);
        QCOMPARE(e.musica()["enPase"].toDouble(), 2.0);

        auto volumen = [&](double t) {
            Mezclador m(e.proyecto());
            float b[400];
            m.leer(qint64(t * muestreo), 200, b);
            float pico = 0;
            for (float v : b)
                pico = std::max(pico, std::abs(v));
            return pico;
        };
        const float normal = volumen(4);
        QVERIFY(normal > 0.1f);
        QVERIFY(volumen(2.5) < 0.001f); // entre las dos pistas no suena nada
        e.ponerPuntoVolumen(-1, 1, 0.5);
        QCOMPARE(e.musica()["puntos"].toList().size(), 3);
        QVERIFY(std::abs(volumen(4) - normal / 2) < 0.02f);
        QVERIFY(std::abs(volumen(3.5) - normal * 0.75f) < 0.02f);
        e.quitarPuntoVolumen(1);
        QVERIFY(std::abs(volumen(4) - normal) < 0.02f);
        e.cambiarMusica("silencio", true);
        QVERIFY(volumen(4) < 0.001f);
        e.quitarMusica();
        QCOMPARE(e.pistas().size(), 1);
    }

    void titulosDeCine()
    {
        Editor e(nullptr);
        // Sin ninguna foto, el título hace su propia diapositiva.
        e.usarTitulo("estreno", "Mi boda", "", false);
        QCOMPARE(e.cuenta(), 1);
        QCOMPARE(e.capa()["texto"].toString(), QString("Mi boda"));
        e.deshacer();
        QCOMPARE(e.cuenta(), 0);
        e.importar(m_fotos);
        QVERIFY(esperarImportacion(e, 4));
        e.elegirDiapositiva(1);
        const Proyecto antes = e.proyecto();
        QCOMPARE(e.listaMovimientosTexto().size(), cuantosMovimientosTexto);
        QCOMPARE(e.listaPermanencias().size(), cuantasPermanencias);
        QCOMPARE(e.listaRecorridos().size(), cuantosRecorridos);
        QCOMPARE(e.listaTitulos().size(), 25);
        for (const QVariant &k : e.listaTitulos()) {
            const QString id = k.toMap()["id"].toString();
            for (bool aparte : {false, true}) {
                e.usarTitulo(id, "Hola", "a todos", aparte);
                QCOMPARE(e.cuenta(), aparte ? 5 : 4);
                QVERIFY2(e.capa()["texto"].toString().contains("Hola"), qPrintable(id));
                const Diapositiva &d = e.proyecto().diapositivas[e.actual()];
                QCOMPARE(principalDe(d) != nullptr, !aparte);
                for (const Capa &c : d.capas) {
                    QVERIFY(c.termina(d.duracion) > c.desde && c.termina(d.duracion) <= d.duracion);
                    QVERIFY(c.tipo != TipoCapa::Texto || !c.texto.icono.isEmpty() || QFontDatabase::families().contains(c.texto.fuente));
                    QVERIFY2(c.texto.icono.isEmpty() || !caminoIcono(c.texto.icono).isEmpty(), qPrintable(c.texto.icono));
                }
                // Queda en un momento en que ya se ve.
                const double t = e.instante();
                QVERIFY(t >= e.capa()["desde"].toDouble() && t < e.capa()["hasta"].toDouble());
                e.deshacer();
                QCOMPARE(e.proyecto(), antes);
                e.elegirDiapositiva(1);
            }
        }
        // El de apertura, estando en la primera foto, va antes de ella.
        e.elegirDiapositiva(0);
        e.usarTitulo("neon", "Hola", "", true);
        QCOMPARE(e.actual(), 0);
        QVERIFY(!principalDe(e.proyecto().diapositivas[0]));

        e.cambiarCapa("acabado", 2);
        e.cambiarCapa("contorno", 0.05);
        e.cambiarCapa("caja", "#D81E72");
        e.cambiarCapa("queda", 3);
        e.cambiarCapa("recorrido", 3);
        const Capa &c = e.proyecto().diapositivas[0].capas[e.capaActual()];
        QVERIFY(c.texto.acabado == 2 && c.texto.contorno == 0.05 && c.texto.caja == QColor("#D81E72") && c.texto.corrido);
        QVERIFY(c.animaTexto.queda == Permanencia::Mecer && c.animaTexto.recorrido == Recorrido::Izquierda);
        const double dura = e.diapositiva()["duracion"].toDouble();
        e.cambiarCapa("hasta", 2);
        e.cambiarCapa("desde", 5);
        QVERIFY(e.capa()["desde"].toDouble() < 2);
        e.cambiarCapa("hasta", dura);
        QCOMPARE(e.capa()["hasta"].toDouble(), dura);
        QCOMPARE(e.proyecto().diapositivas[0].capas[e.capaActual()].hasta, 0);

        Miniaturas m;
        const auto pedir = [&m](const char *cual) {
            std::unique_ptr<QQuickImageResponse> r(m.requestImageResponse(QLatin1String(cual), QSize(0, 36)));
            QSignalSpy lista(r.get(), &QQuickImageResponse::finished);
            lista.wait(20000);
            const std::unique_ptr<QQuickTextureFactory> t(r->textureFactory());
            return t ? t->image() : QImage();
        };
        m.fijar(e.proyecto(), e.proyecto().diapositivas[1].id);
        m.fijarTexto(c, "Hola", "");
        QCOMPARE(pedir("titulo/neon/1").size(), QSize(64 * 6, 36 * 8));
        QCOMPARE(pedir("titulo-foto/rotulo-lugar/1").size(), QSize(64 * 6, 36 * 8));
        const QImage hoja = pedir("texto-entra/11/1");
        QCOMPARE(hoja.size(), QSize(72 * 6, 36 * 4));
        QVERIFY(hoja.copy(0, 0, 72, 36) != hoja.copy(72 * 5, 36 * 3, 72, 36));
    }

    void plantillas()
    {
        Editor e(nullptr);
        e.importar(m_fotos);
        QVERIFY(esperarImportacion(e, 4));
        const QString cancion = m_dir.filePath("cancion.wav");
        escribirWav(cancion, 20, [](int i) { return qint16(i % 100 < 50 ? 8000 : -8000); });
        e.importarMusica(QUrl::fromLocalFile(cancion));
        QTRY_COMPARE(e.pistas().size(), 1);
        const Proyecto antes = e.proyecto();
        QVERIFY(e.listaPlantillas().size() >= 15);
        for (const QVariant &pl : e.listaPlantillas()) {
            const QString id = pl.toMap()["id"].toString();
            e.usarPlantilla(id, "Boda de Ana", "Fin", false, true);
            QCOMPARE(e.cuenta(), 6);
            const auto con = [](const Diapositiva &d, const char *t) {
                return std::any_of(d.capas.begin(), d.capas.end(), [&](const Capa &c) { return c.texto.contenido == QLatin1String(t); });
            };
            QVERIFY2(con(e.proyecto().diapositivas.first(), "Boda de Ana") && con(e.proyecto().diapositivas.last(), "Fin"), qPrintable(id));
            // Cada foto sigue en su lugar, y no aparece ningún archivo que el pase no tuviera.
            for (int i = 0; i < 4; ++i)
                QCOMPARE(principalDe(e.proyecto().diapositivas[i + 1])->medio, principalDe(antes.diapositivas[i])->medio);
            QCOMPARE(e.proyecto().medios, antes.medios);
            for (const Diapositiva &d : e.proyecto().diapositivas)
                for (const Capa &c : d.capas) {
                    QVERIFY((c.tipo != TipoCapa::Imagen && c.tipo != TipoCapa::Video) || e.proyecto().medio(c.medio));
                    QVERIFY2(c.texto.icono.isEmpty() || !caminoIcono(c.texto.icono).isEmpty(), qPrintable(c.texto.icono));
                }
            QVERIFY(std::abs(e.duracion() - 20) < 0.05);
            for (const Diapositiva &d : e.proyecto().diapositivas)
                QVERIFY2(std::any_of(mf::transiciones().begin(), mf::transiciones().end(), [&](const auto &t) { return d.transicion.tipo == QLatin1String(t.id); }),
                         qPrintable(d.transicion.tipo));
            for (const Diapositiva &d : e.proyecto().diapositivas)
                for (const Capa &c : d.capas)
                    QVERIFY(c.tipo != TipoCapa::Texto || QFontDatabase::families().contains(c.texto.fuente));
            e.deshacer();
            QCOMPARE(e.proyecto(), antes);
        }
        // Cambiar de plantilla no deja nada de la anterior.
        e.usarPlantilla("fiesta", "Uno", "", true, false);
        QCOMPARE(e.cuenta(), 5);
        for (int i = 0; i < 4; ++i)
            QCOMPARE(e.proyecto().diapositivas[i + 1].duracion, antes.diapositivas[i].duracion);
        e.usarPlantilla("clasico", "", "", true, false);
        QCOMPARE(e.cuenta(), 4);
        const QList<Capa> una = e.proyecto().diapositivas[0].capas;
        QVERIFY(una.size() <= 2);

        e.variarTransiciones();
        QSet<QString> tipos;
        for (int i = 1; i < 4; ++i)
            tipos.insert(e.proyecto().diapositivas[i].transicion.tipo);
        QCOMPARE(tipos.size(), 3);

        // Las muestras en movimiento, pedidas como las pide la ventana.
        Miniaturas m;
        const auto pedir = [&m](const char *cual) {
            std::unique_ptr<QQuickImageResponse> r(m.requestImageResponse(QLatin1String(cual), QSize(0, 36)));
            QSignalSpy lista(r.get(), &QQuickImageResponse::finished);
            lista.wait(20000);
            const std::unique_ptr<QQuickTextureFactory> t(r->textureFactory());
            return t ? t->image() : QImage();
        };
        m.fijar(e.proyecto(), e.proyecto().diapositivas[2].id);
        const QImage hoja = pedir("transicion/cubo/1");
        QCOMPARE(hoja.size(), QSize(64 * 6, 36 * 4));
        QVERIFY(hoja.copy(0, 0, 64, 36) != hoja.copy(64 * 5, 36 * 3, 64, 36));
        QCOMPARE(pedir("plantilla/boda/1").size(), QSize(64 * 6, 36 * 7));
        m.fijar(Proyecto::nuevo()); // sin fotos usa colores
        QCOMPARE(pedir("transicion/talavera/2").size(), QSize(64 * 6, 36 * 4));
    }

    void ritmo()
    {
        // Un bombo a 100 golpes por minuto sobre un acorde sostenido, y el primero a los 0.35 s.
        const QString ruta = m_dir.filePath("ritmo.wav");
        escribirWav(ruta, 30, [](int i) {
            const double t = i / 48000.0, g = std::fmod(t - 0.35 + 0.6, 0.6);
            const double bombo = t < 0.35 ? 0 : 14000 * std::exp(-g * 25) * std::sin(2 * std::numbers::pi * 60 * g);
            return qint16(bombo + 3000 * std::sin(t * 2 * std::numbers::pi * 330) + 3000 * std::sin(t * 2 * std::numbers::pi * 415));
        });
        const QList<qint64> golpes = golpesDe(ruta);
        QVERIFY2(golpes.size() >= 45 && golpes.size() <= 51, qPrintable(QString::number(golpes.size())));
        for (qint64 g : golpes) {
            const double lugar = (aSegundos(g) - 0.35) / 0.6;
            QVERIFY2(std::abs(lugar - std::round(lugar)) * 0.6 < 0.03, qPrintable(QString::number(aSegundos(g))));
        }
        const QString callado = m_dir.filePath("callado.wav");
        escribirWav(callado, 10, [](int) { return qint16(0); });
        QVERIFY(golpesDe(callado).isEmpty());

        Editor e(nullptr);
        e.importar(m_fotos);
        QVERIFY(esperarImportacion(e, 4));
        e.importarMusica(QUrl::fromLocalFile(ruta));
        QTRY_COMPARE(e.pistas().size(), 1);
        const Proyecto antes = e.proyecto();
        e.ajustarAlRitmo(4);
        QVERIFY(e.buscandoRitmo());
        QTRY_VERIFY(!e.buscandoRitmo());
        const Proyecto &p = e.proyecto();
        for (int i = 1; i < 4; ++i)
            QVERIFY(std::abs(aSegundos(p.inicio(i) + p.solape(i) / 2) - (0.35 + 0.6 * (4 * i - 1))) < 0.05);
        e.deshacer();
        QCOMPARE(e.proyecto(), antes);
    }

    void efectosDeSonido()
    {
        for (const EfectoSonido &e : efectosSonido()) {
            const std::vector<float> b = generarSonido(QLatin1String(e.id));
            QVERIFY2(b.size() > 48000 * 2 / 5, e.id);
            double suma = 0;
            float mayor = 0;
            for (float v : b) {
                suma += v * v;
                mayor = std::max(mayor, std::abs(v));
            }
            QVERIFY2(mayor > 0.4 && mayor < 0.95 && std::sqrt(suma / double(b.size())) > 0.01, e.id);
            // Ni truena al terminar ni se nota la unión de los que se repiten.
            const size_t n = b.size();
            QVERIFY2(std::abs(b[n - 2] - (e.ambiente ? b[0] : 0)) < 0.25, e.id);
        }
        Editor e(nullptr);
        e.importar(m_fotos);
        QVERIFY(esperarImportacion(e, 4));
        e.irA(3);
        e.agregarSonido("campanita");
        QTRY_COMPARE(e.pistas().size(), 1);
        QCOMPARE(e.proyecto().audio[0].inicio, 3 * baseTiempo);
        e.agregarSonido("olas");
        QTRY_COMPARE(e.pistas().size(), 2);
        QVERIFY(e.proyecto().audio[1].repetir);
    }

    void laVozBajaLaMusica()
    {
        const QString ruta = m_dir.filePath("fondo.wav"), voz = m_dir.filePath("voz.wav");
        escribirWav(ruta, 12, [](int i) { return qint16(i % 100 < 50 ? 8000 : -8000); });
        escribirWav(voz, 2, [](int) { return qint16(0); });
        Proyecto p = Proyecto::nuevo();
        Diapositiva d;
        d.duracion = 12 * baseTiempo;
        p.diapositivas = {d};
        for (const QString &r : {ruta, voz}) {
            p.medios.append(*analizarMedio(r, nullptr));
            PistaAudio a;
            a.medio = p.medios.last().id;
            a.subida = a.bajada = 0;
            p.audio.append(a);
        }
        p.audio[0].atenuar = 0.5;
        p.audio[1].voz = true;
        p.audio[1].inicio = 5 * baseTiempo;
        Mezclador m(p);
        auto nivel = [&](double s) {
            std::vector<float> b(2000);
            m.leer(qint64(s * 48000), 1000, b.data());
            return std::abs(b[1000]);
        };
        const float normal = nivel(2);
        QVERIFY(normal > 0.1);
        QVERIFY(std::abs(nivel(6) / normal - 0.5) < 0.02);
        QVERIFY(std::abs(nivel(9) / normal - 1) < 0.02);
        const auto otra = Proyecto::deJson(p.aJson(), {}, nullptr);
        QVERIFY(otra && otra->audio[1].voz && !otra->audio[0].voz);
    }

    void velocidadSinCambiarElTono()
    {
        // Un tono de 440 Hz; al doble o a la mitad de velocidad debe seguir siendo de 440 Hz y no tener cortes.
        const QString ruta = m_dir.filePath("la.wav");
        escribirWav(ruta, 4, [](int i) { return qint16(12000 * std::sin(i * 2 * std::numbers::pi * 440 / 48000)); });
        auto nivel = [](const std::vector<float> &b) {
            double e = 0;
            for (size_t i = 0; i < b.size(); i += 2)
                e += b[i] * b[i];
            return std::sqrt(e * 2 / double(b.size()));
        };
        std::vector<float> original(48000 * 2);
        LectorAudio(ruta).leer(4800, 48000, original.data());
        for (const double v : {0.5, 1.7, 2.0}) {
            LectorAudio l(ruta);
            Estirador e(&l, 4800, v);
            std::vector<float> b(48000 * 2);
            for (int i = 0; i < 48000; i += 480)
                e.leer(i, 480, b.data() + i * 2);
            int cruces = 0;
            float brinco = 0;
            for (size_t i = 1; i < 48000; ++i) {
                cruces += b[i * 2 - 2] < 0 && b[i * 2] >= 0;
                brinco = std::max(brinco, std::abs(b[i * 2] - b[i * 2 - 2]));
            }
            QVERIFY2(std::abs(cruces - 440) <= 2, qPrintable(QString::number(cruces)));
            QVERIFY2(std::abs(nivel(b) / nivel(original) - 1) < 0.03, qPrintable(QString::number(nivel(b))));
            QVERIFY2(brinco < 0.03f, qPrintable(QString::number(brinco)));
        }
    }

    void imagenesMarcaYRespaldo()
    {
        Editor e(nullptr);
        e.importar({m_fotos[0], m_fotos[1]});
        QVERIFY(esperarImportacion(e, 2));
        const QString logo = m_dir.filePath("logo.png");
        QImage im(100, 100, QImage::Format_ARGB32);
        im.fill(QColor(0, 0, 255));
        QVERIFY(im.save(logo));
        e.importarMarca(QUrl::fromLocalFile(logo));
        QTRY_COMPARE(e.marca()["nombre"].toString(), "logo.png");
        e.cambiarMarca("opacidad", 1);
        e.cambiarMarca("lugar", 2);

        QSignalSpy lista(&e, &Editor::exportacionLista);
        QVERIFY(QDir(m_dir.path()).mkpath("salida"));
        e.exportarImagenes(QUrl::fromLocalFile(m_dir.filePath("salida")), 360, "png");
        QVERIFY(lista.wait(30000));
        const QString carpeta = lista.first()[0].toUrl().toLocalFile();
        QCOMPARE(QDir(carpeta).entryList(QDir::Files), QStringList({"001.png", "002.png"}));
        for (int i = 0; i < 2; ++i) {
            const QImage r(carpeta + QStringLiteral("/00%1.png").arg(i + 1));
            QCOMPARE(r.size(), QSize(640, 360));
            QVERIFY(std::abs(r.pixelColor(320, 180).hsvHue() - i * 80) <= 2);
            // La marca está arriba a la derecha, a la distancia pedida de la orilla.
            QVERIFY(r.pixelColor(581, 58).blue() > 250 && r.pixelColor(581, 58).red() < 5);
            QVERIFY(r.pixelColor(635, 5).blue() < 250);
        }

        // El respaldo lleva todo: se abre aunque los originales ya no estén.
        const QString zip = m_dir.filePath("mi respaldo.zip");
        lista.clear();
        e.exportarRespaldo(QUrl::fromLocalFile(zip));
        QVERIFY(lista.wait(10000));
        const QString otra = m_dir.filePath("otra");
        QVERIFY(QDir().mkpath(otra));
        QVERIFY(QFile::rename(zip, otra + "/viaje.zip"));
        Editor r(nullptr);
        QVERIFY(r.abrir(QUrl::fromLocalFile(otra + "/viaje.zip")));
        QVERIFY(esperarImportacion(r, 2));
        QCOMPARE(r.perdidos(), 0);
        QCOMPARE(r.proyecto().medios.size(), 3);
        for (const Medio &m : r.proyecto().medios) {
            QVERIFY(m.ruta.startsWith(QFileInfo(otra).absoluteFilePath() + "/viaje/medios/"));
            QCOMPARE(huellaDe(m.ruta), m.huella);
        }
        QCOMPARE(r.marca()["lugar"].toInt(), 2);
    }

    void archivoInservible()
    {
        QFile f(m_dir.filePath("nota.jpg"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("esto no es una foto");
        f.close();
        Editor e(nullptr);
        QSignalSpy aviso(&e, &Editor::aviso);
        e.importar({QUrl::fromLocalFile(f.fileName()), m_fotos[0]});
        QVERIFY(esperarImportacion(e, 1));
        QTRY_COMPARE(aviso.size(), 1);
    }

    void formatoMasNuevo()
    {
        Proyecto p = Proyecto::nuevo();
        p.formato = versionFormato + 1;
        p.diapositivas.append(Diapositiva{});
        QVERIFY(guardarProyecto(p, m_dir.filePath("futuro.mfmx"), nullptr));
        Editor e(nullptr);
        QVERIFY(e.abrir(QUrl::fromLocalFile(m_dir.filePath("futuro.mfmx"))));
        QVERIFY(e.soloLectura());
        QVERIFY(!e.guardar());
    }

    void reproducir()
    {
        Editor e(nullptr);
        e.importar({m_fotos[0], m_fotos[1]});
        QVERIFY(esperarImportacion(e, 2));
        e.irA(3.9);
        e.reproducir();
        QVERIFY(e.reproduciendo());
        QVERIFY(QTest::qWaitFor([&] { e.latir(); return e.posicion() > 4.8; }, 5000));
        QCOMPARE(e.actual(), 1); // la lista sigue al pase
        e.pausar();
        const double t = e.posicion();
        QTest::qWait(60);
        e.latir();
        QCOMPARE(e.posicion(), t);
    }
};

QTEST_MAIN(PruebaEditor)
#include "prueba_editor.moc"
