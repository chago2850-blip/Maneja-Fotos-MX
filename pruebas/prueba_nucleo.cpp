// SPDX-License-Identifier: GPL-3.0-or-later
#include "medios/lectores.h"
#include "nucleo/archivo.h"
#include "nucleo/titulos.h"
#include "nucleo/zip.h"
#include "render/almacen.h"
#include "render/iconos.h"
#include "render/paseweb.h"

#include <QColorSpace>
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

    void alRitmo()
    {
        QList<qint64> golpes;
        for (int i = 0; i < 100; ++i)
            golpes.append(desdeSegundos(0.2 + i * 0.5));
        for (int cada : {0, 4, 8}) {
            Proyecto p = pase({3, 7.3, 5.1, 2, 4.4}, 0.8);
            QCOMPARE(p.alRitmo(golpes, cada), 4);
            for (int i = 1; i < 5; ++i) {
                const double t = aSegundos(p.inicio(i) + p.solape(i) / 2);
                const double lugar = (t - 0.2) / 0.5;
                QVERIFY2(std::abs(lugar - std::round(lugar)) < 0.01, qPrintable(QString::number(t)));
                if (cada)
                    QVERIFY(std::abs(t - 0.2 - 0.5 * cada * i) < 0.005);
            }
        }
        // Cuando se acaba la música, las fotos que siguen no cambian de duración.
        Proyecto p = pase({3, 3, 3, 3, 3}, 0);
        QCOMPARE(p.alRitmo(golpes.first(10), 4), 2);
        QCOMPARE(p.diapositivas[3].duracion, desdeSegundos(3));
        QCOMPARE(pase({3, 3}).alRitmo({}, 0), 0);
    }

    void fotosRaw()
    {
        const QString ruta = QStringLiteral(DATOS "/camara.dng");
        const auto m = analizarMedio(ruta, nullptr);
        QVERIFY(m);
        QCOMPARE(m->tamano, QSize(160, 120));
        QCOMPARE(m->fecha, QDateTime(QDate(2025, 12, 16), QTime(19, 30)));
        const QImage im = leerRaw(ruta);
        QCOMPARE(im.size(), m->tamano);
        const QColor rojo = im.pixelColor(40, 80), verde = im.pixelColor(120, 80), blanco = im.pixelColor(6, 6);
        QVERIFY2(rojo.red() > 150 && rojo.green() < 100, qPrintable(rojo.name()));
        QVERIFY2(verde.green() > 140 && verde.red() < 100, qPrintable(verde.name()));
        QVERIFY2(std::min({blanco.red(), blanco.green(), blanco.blue()}) > 230, qPrintable(blanco.name()));
        QCOMPARE(leerRaw(ruta, 80).size(), QSize(80, 60));
        QCOMPARE(leerRaw(QStringLiteral(DATOS "/no-existe.dng")).isNull(), true);
    }

    void trayectoriaCurva()
    {
        const Animable a(QList<Clave>{{0, 0, Curva::Lineal}, {100, 1, Curva::Lineal}, {200, 0, Curva::Lineal}});
        for (qint64 t : {0, 100, 200})
            QCOMPARE(a.en(t, true), a.en(t));
        QCOMPARE(a.en(50), 0.5);
        QVERIFY(a.en(50, true) > 0.55); // se comba hacia afuera de la recta
        QVERIFY(std::abs(a.en(99, true) - a.en(101, true)) < 1e-9 && a.en(99, true) > 0.999); // sin esquina en la punta
        // Con dos claves, la curva es la misma recta.
        const Animable b(QList<Clave>{{0, 0, Curva::Lineal}, {100, 1}});
        QVERIFY(std::abs(b.en(50, true) - 0.5) < 1e-9);
    }

    void losIconosSeDibujan()
    {
        QSet<QString> vistos;
        for (const Icono &i : iconos()) {
            const QString id = QLatin1String(i.id);
            QVERIFY(!vistos.contains(id));
            vistos.insert(id);
            const QPainterPath c = caminoIcono(id);
            QVERIFY2(!c.isEmpty() && QRectF(0, 0, 24, 24.1).contains(c.boundingRect()), i.id);
            QVERIFY(svgDeCamino(c).startsWith(u'M'));
        }
        QVERIFY(caminoIcono("no-existe").isEmpty());
        EstiloTexto e;
        e.icono = "corazon";
        e.tamano = 0.5;
        e.color = Qt::red;
        e.sombra = false;
        const QImage im = pintarTexto(e, {1920, 1080}, 0.5);
        QCOMPARE(im.pixelColor(im.width() / 2, im.height() / 2), QColor(Qt::red));
        QCOMPARE(im.pixelColor(2, im.height() - 3).alpha(), 0);
    }

    void vestirConUnTema()
    {
        auto medio = [](const char *id) { Medio m; m.id = id; m.ruta = QStringLiteral("/") + id; m.huella = id; m.tamano = {100, 100}; return m; };
        auto capaDe = [](const char *id, const char *m, TipoCapa tipo) { Capa c; c.id = id; c.medio = m; c.tipo = tipo; return c; };
        auto con = [](const char *id, QList<Capa> capas) { Diapositiva d; d.id = id; d.capas = std::move(capas); return d; };

        Proyecto t;
        t.medios = {medio("suya"), medio("marco")};
        Capa titulo = capaDe("ti", "", TipoCapa::Texto);
        titulo.texto.contenido = "Portada";
        Capa principal = capaDe("p", "suya", TipoCapa::Imagen);
        principal.escala.animar(1, 2, 3 * baseTiempo);
        Capa marco = capaDe("m", "marco", TipoCapa::Imagen);
        marco.mascara = "p";
        t.diapositivas = {con("portada", {titulo}), con("foto", {principal, marco}), con("cierre", {titulo})};
        t.diapositivas[1].duracion = 3 * baseTiempo;
        t.diapositivas[1].transicion.tipo = "circulo";

        const Proyecto guardado = comoTema(t);
        QCOMPARE(guardado.medios.size(), 1); // la foto de la persona no viaja con el tema
        QCOMPARE(guardado.medios[0].id, QString("marco"));

        Proyecto p;
        p.medios = {medio("a"), medio("b")};
        Capa nota = capaDe("n", "", TipoCapa::Texto);
        nota.texto.contenido = "Mi nota";
        p.diapositivas = {con("1", {capaDe("c1", "a", TipoCapa::Imagen), nota}), con("2", {capaDe("c2", "b", TipoCapa::Video)})};
        p.diapositivas[1].duracion = 9 * baseTiempo;
        for (const Proyecto &tema : {t, guardado}) {
            Proyecto r = vestir(p, tema);
            for (int vez = 0; vez < 2; ++vez) { // ponerlo otra vez no repite portadas ni adornos
                QCOMPARE(r.diapositivas.size(), 4);
                QCOMPARE(r.medios.size(), 3);
                const Diapositiva &u = r.diapositivas[1], &v = r.diapositivas[2];
                QCOMPARE(u.id, QString("1"));
                QCOMPARE(u.capas.size(), 3);
                QCOMPARE(u.capas[0].id, QString("c1"));
                QCOMPARE(u.capas[0].medio, QString("a"));
                QCOMPARE(u.capas[0].escala.final(), 2.0);
                QCOMPARE(u.capas[1].mascara, QString("c1"));
                QCOMPARE(r.medio(u.capas[1].medio)->huella, QString("marco"));
                QCOMPARE(u.capas[2].texto.contenido, QString("Mi nota"));
                QCOMPARE(u.duracion, 3 * baseTiempo);
                QCOMPARE(u.transicion.tipo, QString("circulo"));
                QCOMPARE(v.capas[0].tipo, TipoCapa::Video);
                QCOMPARE(v.duracion, 9 * baseTiempo);
                QCOMPARE(v.capas[0].escala.en(9 * baseTiempo), 2.0);
                const auto leido = Proyecto::deJson(r.aJson(), {}, nullptr);
                QVERIFY(leido);
                r = vestir(*leido, tema);
            }
        }
    }

    void ritmoVariable()
    {
        Capa k;
        k.entrada = baseTiempo;
        k.velocidad = 2;
        QCOMPARE(k.momentoDeVideo(3 * baseTiempo), 7 * baseTiempo);
        QCOMPARE(k.duracionVideo(11 * baseTiempo), 5 * baseTiempo);
        // Un segundo normal, uno congelado y luego sigue.
        k.velocidad = 1;
        k.ritmo = Animable(QList<Clave>{{0, 1, Curva::Escalon}, {baseTiempo, 0, Curva::Escalon}, {2 * baseTiempo, 1}});
        auto cerca = [](qint64 a, qint64 b) { return std::abs(a - b) < 20; };
        QVERIFY(cerca(k.momentoDeVideo(baseTiempo), 2 * baseTiempo));
        QVERIFY(cerca(k.momentoDeVideo(baseTiempo * 3 / 2), 2 * baseTiempo));
        QVERIFY(cerca(k.momentoDeVideo(3 * baseTiempo), 3 * baseTiempo));
        QVERIFY(cerca(k.duracionVideo(5 * baseTiempo), 5 * baseTiempo));
        // Una aceleración pareja de 0 a 2 recorre lo mismo que ir a 1. Nunca retrocede.
        k.ritmo = Animable(QList<Clave>{{0, 0, Curva::Lineal}, {4 * baseTiempo, 2}});
        QVERIFY(cerca(k.momentoDeVideo(4 * baseTiempo), 5 * baseTiempo));
        qint64 previo = 0;
        for (qint64 t = 0; t < 5 * baseTiempo; t += 1500) {
            QVERIFY(k.momentoDeVideo(t) >= previo);
            previo = k.momentoDeVideo(t);
        }
    }

    void piezasYReglas()
    {
        const QList<QRectF> z = cuadricula(5, 4);
        QCOMPARE(z.size(), 20);
        for (int o = 0; o < cuantosOrdenes; ++o) {
            const QList<double> t = turnosDePiezas(OrdenPiezas(o), z);
            QCOMPARE(*std::min_element(t.begin(), t.end()), 0.0);
            QCOMPARE(*std::max_element(t.begin(), t.end()), 1.0);
            QCOMPARE(t, turnosDePiezas(OrdenPiezas(o), z));
        }
        QCOMPARE(turnosDePiezas(OrdenPiezas::Azar, {QRectF(0, 0, 1, 1)}), QList<double>{0});

        const EstadoRegla nada = estadoDeReglas({}, 12345);
        QVERIFY(nada.x == 0 && nada.y == 0 && nada.giro == 0 && nada.escala == 1 && nada.opacidad == 1);
        QCOMPARE(estadoDeReglas({{Regla::Girar, 1, 1}}, baseTiempo / 4).giro, 90.0);
        QVERIFY(std::abs(estadoDeReglas({{Regla::Parpadear, 1, 1}}, baseTiempo / 2).opacidad) < 1e-9);

        Proyecto p;
        Diapositiva d;
        Capa k;
        k.id = "k";
        k.reglas = {{Regla::Latir, 0.7, 2}, {Regla::Temblar, 0.2, 0.5}};
        k.ajustes.rojo = -0.5;
        k.ajustes.mapa = 0.8;
        k.ajustes.mapaClaro = Qt::yellow;
        k.ajustes.separacion.animar(0, 1, baseTiempo);
        k.ritmo.animar(1, 0, baseTiempo);
        k.animaTexto.entra = MovimientoTexto::Girar;
        k.animaTexto.columnas = 9;
        k.animaTexto.orden = OrdenPiezas::Azar;
        d.capas = {k};
        p.diapositivas = {d};
        const auto leido = Proyecto::deJson(p.aJson(), {}, nullptr);
        QVERIFY(leido);
        Capa r = leido->diapositivas[0].capas[0];
        r.extra = {};
        QCOMPARE(r, k);
    }

    void transicionesYEstilosPropios()
    {
        TransicionPropia t;
        t.nombre = "Mía";
        t.cortina = Cortina::Reloj;
        t.repetir = 4;
        t.angulo = 45;
        t.entra = {1, -0.5, 2, 90};
        QCOMPARE(TransicionPropia::deJson(t.aJson()), t);
        const auto rara = TransicionPropia::deJson(QJsonObject{{"cortina", 99}, {"repetir", -4}, {"entra", QJsonObject{{"escala", 1e9}}}});
        QVERIFY(int(rara.cortina) < cuantasCortinas && rara.repetir == 1 && rara.entra.escala <= 8);

        auto diapositiva = [](const char *id, const char *medio) {
            Diapositiva d;
            d.id = id;
            Capa c;
            c.id = QStringLiteral("c") + id;
            c.medio = medio;
            d.capas = {c};
            return d;
        };
        Proyecto estilo, p;
        estilo.diapositivas = {diapositiva("e", "otra")};
        estilo.diapositivas[0].fondo = Qt::red;
        estilo.diapositivas[0].duracion = 2 * baseTiempo;
        estilo.diapositivas[0].capas[0].silueta.forma = Forma::Corazon;
        p.diapositivas = {diapositiva("1", "a"), diapositiva("2", "b")};
        p.diapositivas[1].transicion.propia = t;
        p.diapositivas[1].transicion.tipo = "propia";
        const Proyecto una = ponerEstilo(p, comoTema(estilo), 1), todas = ponerEstilo(p, comoTema(estilo), -1);
        QCOMPARE(una.diapositivas[0], p.diapositivas[0]);
        QCOMPARE(una.diapositivas[1].fondo, QColor(Qt::red));
        QCOMPARE(una.diapositivas[1].duracion, p.diapositivas[1].duracion);
        QCOMPARE(una.diapositivas[1].transicion, p.diapositivas[1].transicion);
        QCOMPARE(una.diapositivas[1].capas[0].medio, QString("b"));
        QCOMPARE(todas.diapositivas[0].capas[0].silueta.forma, Forma::Corazon);
        const auto leido = Proyecto::deJson(p.aJson(), {}, nullptr);
        QVERIFY(leido);
        QCOMPARE(*leido->diapositivas[1].transicion.propia, t);
    }

    void videoHdr()
    {
        // Mitad gris y mitad rojo de Rec. 2020, a la luz de una hoja blanca: 75 % en HLG y 58 % en PQ.
        for (const char *cual : {"hlg", "pq"}) {
            LectorVideo v(QStringLiteral(DATOS "/hdr-%1.mp4").arg(QLatin1String(cual)));
            bool cambio = false;
            const QImage im = v.en(0, {128, 64}, &cambio);
            QCOMPARE(im.size(), QSize(128, 64));
            const QColor gris = im.pixelColor(30, 32), rojo = im.pixelColor(98, 32);
            QVERIFY2(std::abs(gris.red() - 231) <= 3 && std::abs(gris.red() - gris.green()) <= 2 && std::abs(gris.red() - gris.blue()) <= 2,
                     qPrintable(gris.name()));
            QVERIFY2(rojo.red() > 225 && rojo.green() < 8 && rojo.blue() < 8, qPrintable(rojo.name()));
            v.usarGamaAmplia(true);
            const QImage amplia = v.en(0, {128, 64}, &cambio);
            QVERIFY(cambio && amplia.colorSpace() == QColorSpace(QColorSpace::DisplayP3));
            QVERIFY(std::abs(amplia.pixelColor(30, 32).red() - 231) <= 3);
        }
    }

    void botonesDelPase()
    {
        QCOMPARE(direccionSegura("ejemplo.mx/a b"), QString("https://ejemplo.mx/a%20b"));
        QCOMPARE(direccionSegura("mailto:yo@ejemplo.mx"), QString("mailto:yo@ejemplo.mx"));
        for (const char *mala : {"javascript:alert(1)", "file:///etc/passwd", "data:text/html,x", "", "https://"})
            QVERIFY2(direccionSegura(mala).isEmpty(), mala);

        Proyecto p = Proyecto::nuevo();
        auto boton = [](const char *id, Accion a) {
            Capa c;
            c.id = id;
            c.tipo = TipoCapa::Color;
            c.escala = 0.5;
            c.accion = a;
            return c;
        };
        Diapositiva a, b;
        a.id = "a";
        b.id = "b";
        a.espera = b.espera = true;
        a.capas = {boton("1", {TipoAccion::IrA, "b"}), boton("2", {TipoAccion::IrA, "borrada"}), boton("3", {TipoAccion::Web, "javascript:x"})};
        b.capas = {boton("4", {TipoAccion::Web, "ejemplo.mx"})};
        b.capas[0].x.animar(-0.5, 0.5, b.duracion);
        p.diapositivas = {a, b};
        const QJsonObject g = guionDelPase(p);
        QCOMPARE(g["diapositivas"].toArray().size(), 2);
        QCOMPARE(g["esperas"].toArray(), QJsonArray{4}); // la última no espera: ahí termina el pase
        const QJsonArray botones = g["botones"].toArray();
        QCOMPARE(botones.size(), 2); // ni la diapositiva borrada ni la dirección insegura
        QCOMPARE(botones[0]["va"].toInt(), 1);
        QCOMPARE(botones[0]["lugares"].toArray().size(), 1);
        QCOMPARE(botones[0]["lugares"][0].toArray(), (QJsonArray{0.25, 0.25, 0.75, 0.25, 0.75, 0.75, 0.25, 0.75}));
        QCOMPARE(botones[1]["web"].toString(), QString("https://ejemplo.mx"));
        QCOMPARE(botones[1]["lugares"].toArray().size(), 50);
        const auto leido = Proyecto::deJson(p.aJson(), {}, nullptr);
        QVERIFY(leido && leido->diapositivas[0].espera && leido->diapositivas[0].capas[0].accion == a.capas[0].accion);
    }

    void textosAutomaticos()
    {
        Proyecto p = pase({3, 3, 3});
        Medio m;
        m.id = "m";
        m.ruta = "/fotos/Playa {total}.jpg";
        m.fecha = QDateTime(QDate(2026, 3, 5), QTime(9, 7));
        p.medios = {m};
        Capa foto;
        foto.medio = "m";
        p.diapositivas[1].capas = {foto};
        QCOMPARE(textoResuelto(p, p.diapositivas[1], "{archivo}, {fecha} {hora} ({NÚMERO} de {total}) {otro}"),
                 "Playa {total}, 5 de marzo de 2026 9:07 (2 de 3) {otro}");
        QCOMPARE(textoResuelto(p, p.diapositivas[0], "{fecha}|{numero}"), "|1");
    }

    void estilosDeFoto()
    {
        Diapositiva d;
        Capa titulo;
        titulo.id = nuevoId();
        titulo.tipo = TipoCapa::Texto;
        QVERIFY(!darEstilo(d, EstiloFoto::Marco));
        Capa foto;
        foto.id = nuevoId();
        foto.medio = "m";
        d.capas = {foto, titulo};
        for (int e = cuantosEstilosFoto - 1; e >= 0; --e) {
            QVERIFY(darEstilo(d, EstiloFoto(e)));
            QCOMPARE(fotoDe(d)->id, foto.id);
            QCOMPARE(d.capas.last().id, titulo.id);
            QSet<QString> ids;
            for (const Capa &c : d.capas)
                ids.insert(c.id);
            QCOMPARE(ids.size(), d.capas.size());
        }
        // De regreso en «Sencilla» no queda ningún adorno.
        QCOMPARE(d.capas.size(), 2);
        QCOMPARE(d.capas.first().silueta, Silueta());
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
        k.velocidad = 1.5;
        k.animaTexto = {MovimientoTexto::Subir, MovimientoTexto::Girar, PiezaTexto::Palabra, 777, 888};
        k.clave = {true, QColor(1, 2, 3), 0.4, 0.2};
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
        QCOMPARE(r.clave, k.clave);
        QCOMPARE(r.velocidad, k.velocidad);
        QCOMPARE(r.animaTexto, k.animaTexto);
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

    void zip()
    {
        QBuffer b;
        QVERIFY(b.open(QIODevice::ReadWrite));
        EscritorZip z(&b);
        QVERIFY(z.agregar(QStringLiteral("ñandú.txt"), "hola"));
        QVERIFY(z.agregar(QStringLiteral("vacío"), {}));
        QVERIFY(z.cerrar());
        LectorZip l(&b);
        QVERIFY(l.valido());
        QCOMPARE(l.entradas().size(), 2);
        QCOMPARE(l.entradas()[0].nombre, QStringLiteral("ñandú.txt"));
        QBuffer a;
        QVERIFY(a.open(QIODevice::WriteOnly));
        QVERIFY(l.extraer(l.entradas()[0], &a, {}));
        QCOMPARE(a.data(), QByteArray("hola"));

        // Un byte cambiado se nota, y un archivo cortado no se abre.
        b.buffer()[b.data().indexOf("hola")] = 'H';
        QVERIFY(!l.extraer(l.entradas()[0], &a, {}));
        QBuffer cortado;
        cortado.setData(b.data().first(b.size() - 30));
        QVERIFY(cortado.open(QIODevice::ReadOnly));
        QVERIFY(!LectorZip(&cortado).valido());
    }

    void respaldoNoSaleDeSuCarpeta()
    {
        QTemporaryDir dir;
        QBuffer b;
        QVERIFY(b.open(QIODevice::ReadWrite));
        EscritorZip z(&b);
        for (const char *n : {"pase.mfmx", "../fuera", "medios/../../fuera", "medios/..", "medios/a\\b", "/fuera", "medios/bien.jpg"})
            QVERIFY(z.agregar(QString::fromLatin1(n), "x"));
        QVERIFY(z.cerrar());
        QString error;
        QCOMPARE(restaurarRespaldo(&b, dir.filePath("a/b"), &error), dir.filePath("a/b/pase.mfmx"));
        QCOMPARE(QDir(dir.filePath("a/b/medios")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList{"bien.jpg"});
        QCOMPARE(QDir(dir.filePath("a/b")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList({"medios", "pase.mfmx"}));
        QCOMPARE(QDir(dir.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList{"a"});
        QCOMPARE(QDir(dir.filePath("a")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList{"b"});
    }

    void textoAnimado()
    {
        AnimacionTexto a{MovimientoTexto::Subir, MovimientoTexto::Aparecer, PiezaTexto::Letra, baseTiempo, baseTiempo};
        const qint64 dura = 5 * baseTiempo;
        const auto oculta = [](const EstadoPieza &e) {
            return e.opacidad <= 0 || e.parte.isEmpty() || std::abs(e.corre) >= 1 || e.borrado >= 1 || e.ancho <= 0 || e.alto <= 0;
        };
        for (int m = 1; m < cuantosMovimientosTexto; ++m) {
            a.entra = a.sale = MovimientoTexto(m);
            for (int i = 0; i < 10; ++i) {
                QVERIFY2(oculta(estadoDePieza(a, i / 9.0, 10, 0, dura)), qPrintable(QString::number(m)));
                QCOMPARE(estadoDePieza(a, i / 9.0, 10, baseTiempo, dura), EstadoPieza());
                QCOMPARE(estadoDePieza(a, i / 9.0, 10, 4 * baseTiempo, dura), EstadoPieza());
                QVERIFY2(oculta(estadoDePieza(a, i / 9.0, 10, dura, dura)), qPrintable(QString::number(m)));
            }
            // La primera letra va por delante de la última.
            if (MovimientoTexto(m) != MovimientoTexto::Neon) // sus tubos apagados se ven desde el principio
                QVERIFY(!oculta(estadoDePieza(a, 0, 10, baseTiempo / 5, dura)) && oculta(estadoDePieza(a, 1, 10, baseTiempo / 5, dura)));
        }
        // Lo que hace mientras se ve empieza y termina en calma, para no dar un brinco.
        a.entra = a.sale = MovimientoTexto::Aparecer;
        a.fuerza = 1;
        for (int q = 1; q <= int(Permanencia::Espaciar); ++q) {
            a.queda = Permanencia(q);
            bool cambia = false;
            for (int i = 0; i < 10; ++i) {
                const EstadoPieza llega = estadoDePieza(a, {i / 9.0, i, {i - 4.5, 0}}, 10, baseTiempo, dura);
                if (i == 9 && Permanencia(q) != Permanencia::Espaciar) // esta se abre desde el principio, sin parar
                    QVERIFY(std::abs(llega.dx) < 0.01 && std::abs(llega.dy) < 0.01 && std::abs(llega.giro) < 0.5);
                for (int t = 12; t < 38; ++t)
                    cambia |= !(estadoDePieza(a, {i / 9.0, i, {i - 4.5, 0}}, 10, t * baseTiempo / 10, dura) == EstadoPieza());
            }
            QVERIFY2(cambia, qPrintable(QString::number(q)));
        }
        // Los que cruzan la pantalla empiezan y terminan fuera de ella.
        const QSizeF lienzo(1600, 900), medida(800, 300);
        const QRectF hoja(-800, -450, 1600, 900), texto(-400, -150, 800, 300);
        for (Recorrido r : {Recorrido::Sube, Recorrido::Baja, Recorrido::Izquierda, Recorrido::Derecha}) {
            for (double k : {0.0, 1.0})
                QVERIFY(!recorridoDeTitulo(r, k, medida, lienzo).mapRect(texto).adjusted(1, 1, -1, -1).intersects(hoja));
            QVERIFY(hoja.contains(recorridoDeTitulo(r, 0.5, medida, lienzo).mapRect(texto)));
        }
    }

    void titulosGuardados()
    {
        // Todo lo que un título trae se guarda y se lee igual.
        for (const TipoTitulo &k : titulos()) {
            for (const QSize &lienzo : {QSize(1920, 1080), QSize(1080, 1920)}) {
                Proyecto p = Proyecto::nuevo();
                p.lienzo = lienzo;
                Titulo r = armarTitulo(QLatin1String(k.id), QStringLiteral("Uno"), QStringLiteral("Dos"), lienzo, baseTiempo, 7 * baseTiempo);
                QVERIFY(r.principal >= 0 && r.principal < r.capas.size());
                QVERIFY(r.capas[r.principal].texto.contenido.contains(QStringLiteral("Uno")));
                QVERIFY(!r.fondo.isEmpty() && r.segundos >= 5);
                Diapositiva d;
                d.id = nuevoId();
                d.duracion = 7 * baseTiempo;
                d.capas = r.fondo + r.velo + r.capas;
                for (const Capa &c : std::as_const(d.capas))
                    QVERIFY(c.desde >= 0 && c.termina(d.duracion) > c.desde && (c.hasta == 0 || c.hasta <= d.duracion));
                p.diapositivas = {d};
                QString error;
                const auto q = Proyecto::deJson(p.aJson(), {}, &error);
                QVERIFY2(q, qPrintable(error));
                const QList<Capa> &leidas = q->diapositivas[0].capas;
                QCOMPARE(leidas.size(), d.capas.size());
                for (qsizetype i = 0; i < leidas.size(); ++i) {
                    const Capa &a = leidas[i], &b = d.capas[i];
                    QCOMPARE(a.texto, b.texto);
                    QCOMPARE(a.animaTexto, b.animaTexto);
                    QCOMPARE(a.relleno, b.relleno);
                    QCOMPARE(a.franja, b.franja);
                    QVERIFY(a.desde == b.desde && a.hasta == b.hasta && a.x == b.x && a.y == b.y);
                }
            }
        }
    }

    void fotosHeic()
    {
        // Una foto de 160×96 con tres colores: rojo arriba a la izquierda, azul debajo y verde a la derecha.
        const QString ruta = QStringLiteral(DATOS "/colores.heic"), girada = QStringLiteral(DATOS "/colores-girados.heic");
        QString error;
        const auto m = analizarMedio(ruta, &error);
        QVERIFY2(m, qPrintable(error));
        QCOMPARE(m->tipo, TipoMedio::Imagen);
        QCOMPARE(m->tamano, QSize(160, 96));
        auto parecido = [](QColor a, QColor b) {
            return std::abs(a.red() - b.red()) < 8 && std::abs(a.green() - b.green()) < 8 && std::abs(a.blue() - b.blue()) < 8;
        };
        const QColor rojo(200, 30, 40), verde(30, 170, 60), azul(40, 60, 200);
        const QImage im = leerHeif(ruta);
        QVERIFY(parecido(im.pixelColor(30, 20), rojo));
        QVERIFY(parecido(im.pixelColor(30, 75), azul));
        QVERIFY(parecido(im.pixelColor(120, 50), verde));
        const QImage av1 = leerHeif(QStringLiteral(DATOS "/colores.avif"));
        QVERIFY(parecido(av1.pixelColor(30, 20), rojo) && parecido(av1.pixelColor(30, 75), azul) && parecido(av1.pixelColor(120, 50), verde));
        // Tomada con el teléfono de lado: un cuarto de vuelta a la derecha.
        const QImage g = leerHeif(girada);
        QCOMPARE(g.size(), QSize(96, 160));
        QVERIFY(parecido(g.pixelColor(75, 30), rojo));
        QVERIFY(parecido(g.pixelColor(20, 30), azul));
        QVERIFY(parecido(g.pixelColor(48, 120), verde));
        QCOMPARE(analizarMedio(girada, &error)->tamano, QSize(96, 160));
    }
};

QTEST_GUILESS_MAIN(PruebaNucleo)
#include "prueba_nucleo.moc"
