// SPDX-License-Identifier: GPL-3.0-or-later
#include "nucleo/archivo.h"

#include <QJsonArray>
#include <QtTest>
#include <QtCore/private/qzipwriter_p.h>

using namespace mf;

static Proyecto pase(std::initializer_list<double> segundos, double cruce = 1)
{
    Proyecto p = Proyecto::nuevo();
    for (double s : segundos) {
        Diapositiva d;
        d.id = nuevoId();
        d.duracion = desdeSegundos(s);
        d.transicion.duracion = desdeSegundos(cruce);
        p.diapositivas.append(d);
    }
    return p;
}

class PruebaNucleo : public QObject {
    Q_OBJECT
private slots:
    void tiempos()
    {
        const Proyecto p = pase({5, 5, 5});
        QCOMPARE(p.duracion(), desdeSegundos(13));
        QCOMPARE(p.inicios(), (QList<qint64>{0, desdeSegundos(4), desdeSegundos(8)}));
        QCOMPARE(p.inicio(2), desdeSegundos(8));
        Instante i = p.en(desdeSegundos(4.5));
        QCOMPARE(i.a, 0);
        QCOMPARE(i.b, 1);
        QCOMPARE(i.avance, 0.5);
        i = p.en(desdeSegundos(5));
        QCOMPARE(i.a, 1);
        QCOMPARE(i.b, -1);
        QCOMPARE(i.ta, desdeSegundos(1));
        i = p.en(desdeSegundos(999));
        QCOMPARE(i.a, 2);
    }

    void solapeLimitado()
    {
        // Una transición más larga que sus vecinas se acorta en vez de encimar tres diapositivas.
        const Proyecto p = pase({4, 1, 4}, 10);
        QCOMPARE(p.solape(1), desdeSegundos(0.5));
        QCOMPARE(p.solape(2), desdeSegundos(0.5));
        for (qint64 t = 0; t < p.duracion(); t += 1000) {
            const Instante i = p.en(t);
            QVERIFY(i.a >= 0 && i.avance >= 0 && i.avance < 1);
            QVERIFY(i.ta >= 0 && i.ta < p.diapositivas[i.a].duracion);
        }
    }

    void corteSinSolape()
    {
        Proyecto p = pase({2, 2});
        p.diapositivas[1].transicion.tipo = "corte";
        QCOMPARE(p.duracion(), desdeSegundos(4));
    }

    void cuadrosSinDeriva()
    {
        Proyecto p = pase({3600});
        p.cuadrosNum = 30000;
        p.cuadrosDen = 1001;
        QCOMPARE(p.totalCuadros(), 107893);
        QCOMPARE(p.tiempoDeCuadro(30000), 1001 * baseTiempo);
    }

    void ajustarAMusica()
    {
        Proyecto p = pase({3, 7, 5, 2, 9});
        for (double s : {60.0, 12.345, 200.0}) {
            QVERIFY(p.ajustarDuracion(desdeSegundos(s)));
            QVERIFY(std::abs(p.duracion() - desdeSegundos(s)) <= baseTiempo / 100);
        }
        QVERIFY(!p.ajustarDuracion(100));
    }

    void animacion()
    {
        Animable a = 1.0;
        QCOMPARE(a.en(12345), 1.0);
        a.animar(1, 3, 1000);
        QCOMPARE(a.en(-5), 1.0);
        QCOMPARE(a.en(500), 2.0);
        QCOMPARE(a.en(5000), 3.0);
        a.reescalar(1000, 2000);
        QCOMPARE(a.en(1000), 2.0);
    }

    void geometria()
    {
        Capa c;
        const QSizeF lienzo(1920, 1080);
        // Cubrir: una foto cuadrada llena el ancho y sobra de alto.
        QCOMPARE(tamanoBase(c, {1000, 1000}, lienzo), QSizeF(1920, 1920));
        c.encaje = Encaje::Contener;
        QCOMPARE(tamanoBase(c, {1000, 1000}, lienzo), QSizeF(1080, 1080));
        QCOMPARE(transformar(Diapositiva{}, c, 0, {1000, 1000}, lienzo).map(QPointF(0.5, 0.5)), QPointF(960, 540));
        c.giro.fijar(90);
        const QPointF esquina = transformar(Diapositiva{}, c, 0, {1000, 1000}, lienzo).map(QPointF(0, 0));
        QVERIFY(QLineF(esquina, QPointF(1500, 0)).length() < 1e-6); // la esquina superior izquierda pasa a la derecha
    }

    void idaYVuelta()
    {
        QTemporaryDir dir;
        Proyecto p = pase({5, 5});
        Medio m;
        m.id = "m1";
        m.ruta = dir.filePath("fotos/año nuevo.jpg");
        m.tamano = {4000, 3000};
        p.medios.append(m);
        Capa c;
        c.id = "c1";
        c.medio = "m1";
        c.escala.animar(1, 1.2, desdeSegundos(5));
        c.recorte = {0.125, 0.25, 0.5, 0.5};
        p.diapositivas[0].capas.append(c);
        Capa t;
        t.id = "c2";
        t.tipo = TipoCapa::Texto;
        t.texto.contenido = "Línea 1\nLínea 2";
        t.texto.color = QColor(255, 0, 0, 128);
        p.diapositivas[1].capas.append(t);
        Capa k;
        k.id = "c3";
        k.tipo = TipoCapa::Color;
        k.relleno = {2, QColor(1, 2, 3, 4), QColor(5, 6, 7), 30};
        k.silueta = {Forma::Flor, 0.1, 0.2, 0.03, QColor(9, 8, 7), 0.5, 0.6};
        k.ajustes.temperatura = -0.4;
        k.ajustes.desenfoque.animar(0, 1, desdeSegundos(5));
        k.ajustes.desenfoque.curvaEn(0, Curva::Rebote);
        k.inclinaX = 20;
        k.sesgoY = -5;
        k.fusion = Fusion::Luminosidad;
        k.grupo = "c4";
        k.mascara = "c2";
        k.mascaraLuz = k.mascaraInvertida = true;
        Capa g;
        g.id = "c4";
        g.tipo = TipoCapa::Grupo;
        p.diapositivas[1].capas += {k, g};
        QString error;
        const QString ruta = dir.filePath("p.mfmx");
        QVERIFY2(guardarProyecto(p, ruta, &error), qPrintable(error));
        const auto q = abrirProyecto(ruta, &error);
        QVERIFY2(q, qPrintable(error));
        QCOMPARE(q->aJson(), p.aJson());
        const Capa &r = q->diapositivas[1].capas[1];
        QCOMPARE(r.relleno, k.relleno);
        QCOMPARE(r.silueta, k.silueta);
        QCOMPARE(r.ajustes, k.ajustes);
        QCOMPARE(r.inclinaX, k.inclinaX);
        QCOMPARE(r.sesgoY, k.sesgoY);
        QCOMPARE(r.fusion, k.fusion);
        QVERIFY(r.mascara == "c2" && r.grupo == "c4" && r.mascaraLuz && r.mascaraInvertida);
        QVERIFY(!q->diapositivas[1].cabeEn(q->diapositivas[1].capas[2], "c3"));
        QCOMPARE(q->medios[0].ruta, m.ruta);
        QVERIFY(p.aJson(dir.path())["medios"][0]["ruta"].toString() == "fotos/año nuevo.jpg");
    }

    void conservaLoDesconocido()
    {
        QJsonObject j = pase({5}).aJson();
        j["futuro"] = "algo";
        QJsonArray d = j["diapositivas"].toArray();
        QJsonObject d0 = d[0].toObject();
        d0["sello"] = 7;
        d[0] = d0;
        j["diapositivas"] = d;
        const auto p = Proyecto::deJson(j, {}, nullptr);
        QVERIFY(p);
        QCOMPARE(p->aJson()["futuro"].toString(), "algo");
        QCOMPARE(p->aJson()["diapositivas"][0]["sello"].toInt(), 7);
    }

    void rechazaArchivosAjenos()
    {
        QTemporaryDir dir;
        QString error;
        QVERIFY(!abrirProyecto(dir.filePath("no-existe.mfmx"), &error));
        QVERIFY(!error.isEmpty());
        QFile f(dir.filePath("basura.mfmx"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(5000, 'x'));
        f.close();
        error.clear();
        QVERIFY(!abrirProyecto(f.fileName(), &error));
        QVERIFY(!error.isEmpty());
        {
            QZipWriter z(dir.filePath("malo.mfmx"));
            z.addFile("../../fuera.txt", "hola");
            z.addFile("proyecto.json", "{\"formato\":1,\"baseTiempo\":90000,\"lienzo\":{\"ancho\":-4},\"diapositivas\":[]}");
            z.close();
        }
        QVERIFY(!abrirProyecto(dir.filePath("malo.mfmx"), &error));
        QVERIFY(!QFile::exists(dir.filePath("../../fuera.txt")));
    }

    void encuentraPerdidos()
    {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("viejo") && QDir(dir.path()).mkpath("nuevo/sub"));
        QFile f(dir.filePath("viejo/a.jpg"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(1000, 'a'));
        f.close();
        Proyecto p = Proyecto::nuevo();
        Medio m;
        m.id = "m";
        m.ruta = f.fileName();
        m.bytes = 1000;
        m.huella = huellaDe(m.ruta);
        p.medios.append(m);
        QVERIFY(mediosPerdidos(p).isEmpty());
        QVERIFY(QFile::rename(m.ruta, dir.filePath("nuevo/sub/otro nombre.jpg")));
        QCOMPARE(mediosPerdidos(p).size(), 1);
        QCOMPARE(buscarPerdidos(p, dir.path()), 1);
        QVERIFY(mediosPerdidos(p).isEmpty());
    }
};

QTEST_GUILESS_MAIN(PruebaNucleo)
#include "prueba_nucleo.moc"
