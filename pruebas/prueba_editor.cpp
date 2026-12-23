// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/editor.h"
#include "nucleo/archivo.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QtTest>

using namespace mf;

class PruebaEditor : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;
    QList<QUrl> m_fotos;

    static bool esperarImportacion(Editor &e, int cuenta)
    {
        return QTest::qWaitFor([&] { return e.cuenta() == cuenta && !e.importando(); }, 10000);
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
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
        e.fijarEstado(1);
        e.cambiarCapa("x", 0.25);
        e.fijarEstado(0);
        QCOMPARE(e.capa()["x"].toDouble(), 0.0);
        auto x = [&] { return e.proyecto().diapositivas[0].capas[0].x; };
        QCOMPARE(x().inicial(), 0.0);
        QCOMPARE(x().final(), 0.25);
        // Al cambiar la duración, el movimiento sigue abarcando toda la diapositiva.
        e.cambiarDiapositiva("duracion", 8.0);
        QCOMPARE(x().claves().last().t, desdeSegundos(8));
        QCOMPARE(e.contorno(0).size(), 4);
        QCOMPARE(e.capaEn(0.5, 0.5), 0);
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
        e.cancelarExportacion();
        QVERIFY(QTest::qWaitFor([&] { return !e.exportando(); }, 60000));
        QCOMPARE(lista.size(), 1);
        QVERIFY(QDir(m_dir.path()).entryList({"cancelado*"}).isEmpty());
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
