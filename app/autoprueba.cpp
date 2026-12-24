// SPDX-License-Identifier: GPL-3.0-or-later
#include "autoprueba.h"
#include "medios/ff.h"
#include "medios/mezclador.h"
#include "nucleo/archivo.h"
#include "nucleo/titulos.h"
#include "render/compositor.h"
#include "render/exportador.h"
#include "render/paseweb.h"

#include <QColorSpace>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QPainter>
#include <QSslSocket>

#include <cmath>
#include <numbers>

namespace mf {

namespace {

int fallas = 0;
QFile registro;

void decir(const QString &s)
{
    // En Android stderr no llega a ningún lado; el registro del sistema sí.
    qInfo("AUTOPRUEBA %s", qPrintable(s));
    // En Windows la app no tiene consola: queda además en registro.txt.
    registro.write(s.toUtf8() + '\n');
    registro.flush();
}

void comprobar(bool bien, const QString &que)
{
    decir((bien ? QStringLiteral("BIEN  ") : QStringLiteral("FALLA ")) + que);
    fallas += !bien;
}

QImage foto(QColor fondo, QColor marca, QSize t)
{
    QImage im(t, QImage::Format_RGB32);
    im.fill(fondo);
    QPainter p(&im);
    p.fillRect(0, 0, t.width() / 4, t.height() / 4, marca); // esquina superior izquierda
    return im;
}

void escribirTono(const QString &ruta, double segundos, double hz)
{
    QByteArray pcm;
    const int n = int(segundos * muestreo);
    pcm.reserve(n * 4);
    for (int i = 0; i < n; ++i) {
        const auto v = qint16(std::sin(2 * std::numbers::pi * hz * i / muestreo) * 12000);
        const char b[] = {char(v), char(v >> 8), char(v), char(v >> 8)};
        pcm.append(b, 4);
    }
    auto le = [](quint32 v, int bytes) {
        QByteArray r;
        for (int i = 0; i < bytes; ++i)
            r.append(char(v >> (8 * i)));
        return r;
    };
    QFile f(ruta);
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write("RIFF" + le(quint32(pcm.size() + 36), 4) + "WAVEfmt " + le(16, 4) + le(1, 2) + le(2, 2) + le(muestreo, 4)
            + le(muestreo * 4, 4) + le(4, 2) + le(16, 2) + "data" + le(quint32(pcm.size()), 4) + pcm);
}

bool parecido(QColor a, QColor b, int margen)
{
    return std::abs(a.red() - b.red()) <= margen && std::abs(a.green() - b.green()) <= margen
           && std::abs(a.blue() - b.blue()) <= margen;
}

QString ver(QColor c) { return c.name(); }

double diferencia(const QImage &a, const QImage &b)
{
    double s = 0;
    qint64 n = 0;
    for (int y = 0; y < a.height(); y += 3)
        for (int x = 0; x < a.width(); x += 3, ++n) {
            const QRgb p = a.pixel(x, y), q = b.pixel(x, y);
            s += std::abs(qRed(p) - qRed(q)) + std::abs(qGreen(p) - qGreen(q)) + std::abs(qBlue(p) - qBlue(q));
        }
    return s / double(n) / 3;
}

// Cada efecto por separado, sobre una diapositiva con la foto roja de esquina blanca.
void probarEfectos(Dibujante &dib, const Proyecto &base, const QDir &dir)
{
    auto pintar = [&](const char *nombre, auto cambiar) {
        Proyecto p = base;
        Diapositiva d;
        d.id = nuevoId();
        d.fondo = QColor(128, 128, 128);
        Capa foto;
        foto.id = QStringLiteral("foto");
        foto.medio = p.medios[0].id;
        d.capas = {foto};
        cambiar(d);
        p.diapositivas = {d};
        const QImage im = dib.imagen(p, 0);
        im.save(dir.filePath(QStringLiteral("efecto-%1.png").arg(QLatin1String(nombre))));
        return im;
    };
    auto comparar = [&](const QString &nombre, const QImage &im, std::initializer_list<std::pair<QPoint, QColor>> puntos) {
        bool bien = true;
        QString vistos;
        for (const auto &[donde, color] : puntos) {
            const QColor c = im.pixelColor(donde);
            bien &= parecido(c, color, 6);
            vistos += u' ' + ver(c);
        }
        comprobar(bien, QStringLiteral("efecto %1:%2").arg(nombre, vistos));
    };
    const QColor rojo(200, 40, 40), blanco(250, 250, 250), gris(128, 128, 128);
    const QPoint centro(320, 180), esquina(4, 4), lejos(600, 340);

    auto capaColor = [](QColor c) {
        Capa k;
        k.id = QStringLiteral("color");
        k.tipo = TipoCapa::Color;
        k.relleno.color1 = c;
        return k;
    };
    comparar(QStringLiteral("color"), pintar("color", [&](Diapositiva &d) { d.capas = {capaColor(QColor(30, 90, 200))}; }),
             {{centro, QColor(30, 90, 200)}});
    comparar(QStringLiteral("blanco y negro"), pintar("gris", [](Diapositiva &d) { d.capas[0].ajustes.saturacion = -1.0; }),
             {{centro, QColor(105, 105, 105)}, {esquina, blanco}});
    comparar(QStringLiteral("forma con borde"), pintar("forma", [](Diapositiva &d) {
                 d.capas[0].silueta.forma = Forma::Circulo;
                 d.capas[0].silueta.borde = 0.05;
                 d.capas[0].silueta.colorBorde = QColor(0, 0, 255);
             }),
             {{centro, rojo}, {esquina, gris}, {QPoint(320, 8), QColor(0, 0, 255)}});
    {
        const QImage im = pintar("desenfoque", [](Diapositiva &d) { d.capas[0].ajustes.desenfoque = 1.0; });
        // La orilla entre el blanco y el rojo se vuelve gradual; lejos de ella no cambia nada.
        const int cerca = im.pixelColor(160, 40).green();
        comprobar(cerca > 90 && cerca < 235 && parecido(im.pixelColor(lejos), rojo, 6),
                  QStringLiteral("efecto desenfoque: %1 %2").arg(cerca).arg(ver(im.pixelColor(lejos))));
    }
    {
        // Un título por letras: a media entrada se ve la primera y todavía no la última.
        auto titulo = [&](const char *nombre, qint64 t) {
            Proyecto p = base;
            Diapositiva d;
            d.id = nuevoId();
            d.fondo = Qt::black;
            Capa k;
            k.id = QStringLiteral("titulo");
            k.tipo = TipoCapa::Texto;
            k.texto.contenido = QStringLiteral("HOLA MÉXICO");
            k.texto.tamano = 0.2;
            k.texto.sombra = false;
            k.animaTexto.entra = MovimientoTexto::Subir;
            d.capas = {k};
            p.diapositivas = {d};
            const QImage im = dib.imagen(p, t);
            im.save(dir.filePath(QStringLiteral("efecto-%1.png").arg(QLatin1String(nombre))));
            int lados[2] = {};
            for (int y = 0; y < im.height(); ++y)
                for (int x = 0; x < im.width(); ++x)
                    lados[x >= im.width() / 2] += im.pixelColor(x, y).red() > 128;
            return std::pair(lados[0], lados[1]);
        };
        const auto nada = titulo("titulo-0", 0), medio = titulo("titulo-1", baseTiempo * 3 / 4), todo = titulo("titulo-2", baseTiempo * 2);
        comprobar(nada.first + nada.second == 0 && medio.first > medio.second * 2 && todo.second > 1500
                      && std::abs(medio.first - todo.first) < todo.first,
                  QStringLiteral("título por letras: %1+%2, %3+%4, %5+%6").arg(nada.first).arg(nada.second).arg(medio.first)
                      .arg(medio.second).arg(todo.first).arg(todo.second));
    }
    comparar(QStringLiteral("canal rojo apagado"), pintar("canal", [](Diapositiva &d) { d.capas[0].ajustes.rojo = -1.0; }),
             {{centro, QColor(0, 40, 40)}, {esquina, QColor(0, 250, 250)}});
    comparar(QStringLiteral("mapa de degradado"), pintar("mapa", [](Diapositiva &d) {
                 d.capas[0].ajustes.mapa = 1.0;
                 d.capas[0].ajustes.mapaOscuro = Qt::blue;
                 d.capas[0].ajustes.mapaClaro = Qt::yellow;
             }),
             {{esquina, QColor(250, 250, 5)}, {centro, QColor(105, 105, 150)}});
    comparar(QStringLiteral("canales separados"), pintar("separados", [](Diapositiva &d) { d.capas[0].ajustes.separacion = 1.0; }),
             {{centro, rojo}, {esquina, blanco}});
    {
        // Cortada en piezas, a media entrada falta el final; al terminar es idéntica a la capa entera.
        auto piezas = [&](const char *nombre, qint64 t) {
            Proyecto p = base;
            Diapositiva d;
            d.id = nuevoId();
            d.fondo = Qt::black;
            Capa k = capaColor(Qt::white);
            k.silueta.forma = Forma::Circulo;
            k.animaTexto.entra = MovimientoTexto::Crecer;
            d.capas = {k};
            p.diapositivas = {d};
            const QImage im = dib.imagen(p, t);
            im.save(dir.filePath(QStringLiteral("efecto-%1.png").arg(QLatin1String(nombre))));
            int lados[2] = {};
            for (int y = 0; y < im.height(); ++y)
                for (int x = 0; x < im.width(); ++x)
                    lados[y >= im.height() / 2] += im.pixelColor(x, y).red() > 128;
            return std::pair(lados[0], lados[1]);
        };
        const auto nada = piezas("piezas-0", 0), medio = piezas("piezas-1", baseTiempo * 3 / 4), casi = piezas("piezas-2", baseTiempo * 149 / 100),
                   todo = piezas("piezas-3", baseTiempo * 2);
        comprobar(nada.first + nada.second == 0 && medio.first > medio.second * 2 && todo.first > 5000
                      && std::abs(todo.first - todo.second) < todo.first / 20 && std::abs(casi.first + casi.second - todo.first - todo.second) < todo.first / 5,
                  QStringLiteral("imagen en piezas: %1, %2+%3, %4+%5, %6+%7").arg(nada.first + nada.second).arg(medio.first).arg(medio.second)
                      .arg(casi.first).arg(casi.second).arg(todo.first).arg(todo.second));
    }
    comparar(QStringLiteral("deformar con un gris medio no mueve nada"), pintar("deformar-0", [&](Diapositiva &d) {
                 d.capas.append(capaColor(QColor(128, 128, 128)));
                 d.capas[0].mascara = d.capas[1].id;
                 d.capas[0].mascaraDesplaza = true;
                 d.capas[0].desplaza = 1.0;
             }),
             {{centro, rojo}, {esquina, blanco}, {lejos, rojo}});
    {
        const QImage im = pintar("deformar-1", [&](Diapositiva &d) {
            d.capas.append(capaColor(QColor(0, 0, 0)));
            d.capas[0].mascara = d.capas[1].id;
            d.capas[0].mascaraDesplaza = true;
            d.capas[0].desplaza = 1.0;
        });
        // El negro mueve todo hacia abajo y a la derecha: el blanco de la esquina ocupa más.
        int blancos = 0;
        for (int x = 0; x < im.width(); ++x)
            blancos += parecido(im.pixelColor(x, 20), blanco, 20);
        const QImage normal = pintar("deformar-2", [](Diapositiva &) {});
        int antes = 0;
        for (int x = 0; x < normal.width(); ++x)
            antes += parecido(normal.pixelColor(x, 20), blanco, 20);
        comprobar(blancos > antes + 40, QStringLiteral("deformar con otra capa: %1 -> %2").arg(antes).arg(blancos));
    }
    for (int k = 0; k < cuantasCortinas; ++k) {
        Proyecto p = base;
        Diapositiva a, b;
        a.id = nuevoId();
        a.fondo = rojo;
        b.id = nuevoId();
        b.fondo = QColor(0, 60, 200);
        b.transicion.tipo = QStringLiteral("propia");
        b.transicion.propia = TransicionPropia();
        b.transicion.propia->cortina = Cortina(k);
        b.transicion.propia->entra.x = k == int(Cortina::Encima) ? 1 : 0;
        p.diapositivas = {a, b};
        p.marca = {};
        const qint64 de = p.inicio(1), dura = p.solape(1);
        const QImage antes = dib.imagen(p, de), medio = dib.imagen(p, de + dura / 2), despues = dib.imagen(p, de + dura);
        medio.save(dir.filePath(QStringLiteral("propia-%1.png").arg(k)));
        const double x = diferencia(antes, medio), y = diferencia(medio, despues);
        comprobar(parecido(antes.pixelColor(centro), rojo, 4) && parecido(despues.pixelColor(centro), b.fondo, 4) && x > 10 && y > 10,
                  QStringLiteral("transición propia %1: %2 / %3").arg(k).arg(x, 0, 'f', 1).arg(y, 0, 'f', 1));
    }
    // Todas las transiciones empiezan exactamente en una imagen y terminan en la otra.
    {
        Proyecto p = base;
        p.marca = {};
        for (int i : {0, 1})
            p.diapositivas[i].capas.resize(1);
        p.diapositivas.resize(2);
        for (const TipoTransicion &t : transiciones()) {
            if (t.numero == 0)
                continue;
            p.diapositivas[1].transicion.tipo = QLatin1String(t.id);
            const qint64 de = p.inicio(1), dura = p.solape(1);
            Proyecto a = p, b = p;
            a.diapositivas.resize(1);
            b.diapositivas.removeFirst();
            const double x = diferencia(dib.imagen(p, de), dib.imagen(a, de)), y = diferencia(dib.imagen(p, de + dura), dib.imagen(b, dura));
            const QImage medio = dib.imagen(p, de + dura * 45 / 100);
            const double m = std::min(diferencia(medio, dib.imagen(a, de)), diferencia(medio, dib.imagen(b, 0)));
            comprobar(x < 1 && y < 1 && m > 3, QStringLiteral("transición %1: empieza a %2, termina a %3, a la mitad %4")
                                                   .arg(QLatin1String(t.id)).arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(m, 0, 'f', 1));
        }
    }
    // Cada animación de texto empieza y termina sin nada en la pantalla, y en medio deja el texto tal cual.
    {
        Proyecto p = base;
        p.marca = {};
        Diapositiva d;
        d.id = nuevoId();
        d.duracion = 3 * baseTiempo;
        d.fondo = QColor(30, 20, 40);
        p.diapositivas = {d};
        const QImage vacio = dib.imagen(p, 0);
        Capa c;
        c.id = nuevoId();
        c.tipo = TipoCapa::Texto;
        c.texto.contenido = QStringLiteral("Ave");
        c.texto.tamano = 0.4;
        c.animaTexto.duraEntrada = c.animaTexto.duraSalida = baseTiempo;
        p.diapositivas[0].capas = {c};
        const QImage quieto = dib.imagen(p, d.duracion / 2);
        const auto con = [&](const AnimacionTexto &a, qint64 t) {
            p.diapositivas[0].capas[0].animaTexto = a;
            return dib.imagen(p, t);
        };
        for (int m = 1; m < cuantosMovimientosTexto; ++m) {
            AnimacionTexto a = c.animaTexto;
            a.entra = a.sale = MovimientoTexto(m);
            const double x = diferencia(con(a, 0), vacio), y = diferencia(con(a, d.duracion / 2), quieto), z = diferencia(con(a, d.duracion - 1), vacio);
            const double u = std::min(diferencia(con(a, baseTiempo / 2), vacio), diferencia(con(a, d.duracion - baseTiempo / 2), vacio));
            comprobar(x < 0.3 && y < 0.3 && z < 0.3 && u > 0.3, QStringLiteral("texto, animación %1: antes %2, en medio %3, después %4, a la mitad %5")
                                                         .arg(m).arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(z, 0, 'f', 2).arg(u, 0, 'f', 1));
        }
        for (int q = 1; q < cuantasPermanencias; ++q) {
            AnimacionTexto a = c.animaTexto;
            a.queda = Permanencia(q);
            a.fuerza = 1;
            double x = 0;
            for (int k = 6; k < 13; ++k)
                x = std::max(x, diferencia(con(a, d.duracion * k / 16), quieto));
            comprobar(x > 0.2, QStringLiteral("texto, mientras se ve %1: %2").arg(q).arg(x, 0, 'f', 1));
        }
        for (const TipoTitulo &k : titulos()) {
            Diapositiva t = d;
            t.duracion = 6 * baseTiempo;
            const Titulo r = armarTitulo(QLatin1String(k.id), QStringLiteral("Hola"), QStringLiteral("a todos"), p.lienzo, 0, t.duracion);
            t.capas = r.capas;
            p.diapositivas = {t};
            double x = 0;
            for (int n : {4, 7, 8, 10})
                x = std::max(x, diferencia(dib.imagen(p, t.duracion * n / 16), vacio));
            comprobar(x > 0.2, QStringLiteral("título %1: %2").arg(QLatin1String(k.id)).arg(x, 0, 'f', 1));
        }
    }
    comparar(QStringLiteral("quitar un color"), pintar("clave", [&](Diapositiva &d) {
                 d.capas[0].clave = {true, rojo, 0.35, 0.15};
             }),
             {{centro, gris}, {lejos, gris}, {esquina, blanco}});
    comparar(QStringLiteral("quitar otro color"), pintar("clave-otra", [&](Diapositiva &d) {
                 d.capas[0].clave = {true, QColor(0, 200, 60), 0.35, 0.15};
             }),
             {{centro, rojo}, {lejos, rojo}, {esquina, blanco}});
    comparar(QStringLiteral("enfoque"), pintar("enfoque", [](Diapositiva &d) { d.capas[0].ajustes.enfoque = 1.0; }),
             {{centro, rojo}, {esquina, blanco}});
    comparar(QStringLiteral("multiplicar"), pintar("multiplicar", [&](Diapositiva &d) {
                 d.capas.append(capaColor(QColor(128, 255, 0)));
                 d.capas[1].fusion = Fusion::Multiplicar;
             }),
             {{centro, QColor(100, 40, 0)}, {esquina, QColor(125, 250, 0)}});
    comparar(QStringLiteral("diferencia"), pintar("diferencia", [&](Diapositiva &d) {
                 d.capas.append(capaColor(Qt::white));
                 d.capas[1].fusion = Fusion::Diferencia;
             }),
             {{centro, QColor(55, 215, 215)}});
    comparar(QStringLiteral("máscara"), pintar("mascara", [&](Diapositiva &d) {
                 d.capas.append(capaColor(Qt::white));
                 d.capas[1].silueta.forma = Forma::Estrella;
                 d.capas[0].mascara = d.capas[1].id;
             }),
             {{centro, rojo}, {esquina, gris}, {lejos, gris}});
    if (base.medios.size() > 2 && base.medios[2].tipo == TipoMedio::Video)
        comparar(QStringLiteral("video como máscara"), pintar("mascara-video", [&](Diapositiva &d) {
                     Capa v;
                     v.id = QStringLiteral("video");
                     v.tipo = TipoCapa::Video;
                     v.medio = base.medios[2].id;
                     v.escala = 0.5;
                     d.capas.append(v);
                     d.capas[0].mascara = v.id;
                 }),
                 {{centro, rojo}, {esquina, gris}, {lejos, gris}});
    comparar(QStringLiteral("máscara invertida"), pintar("mascara-invertida", [&](Diapositiva &d) {
                 d.capas.append(capaColor(Qt::white));
                 d.capas[1].silueta.forma = Forma::Corazon;
                 d.capas[0].mascara = d.capas[1].id;
                 d.capas[0].mascaraInvertida = true;
             }),
             {{centro, gris}, {esquina, blanco}, {lejos, rojo}});
    comparar(QStringLiteral("capa de ajuste"), pintar("ajuste", [&](Diapositiva &d) {
                 Capa k;
                 k.id = QStringLiteral("ajuste");
                 k.tipo = TipoCapa::Ajuste;
                 k.ajustes.saturacion = -1.0;
                 k.silueta.forma = Forma::Circulo;
                 k.escala = 0.5;
                 k.x = 0.25;
                 d.capas.append(k);
             }),
             {{QPoint(480, 180), QColor(105, 105, 105)}, {centro, rojo}, {lejos, rojo}, {esquina, blanco}});
    {
        // El ajuste toma el mismo punto de la pantalla: la frontera entre el blanco y el rojo no se mueve ni se voltea.
        const QImage antes = pintar("ajuste-nada", [](Diapositiva &) {});
        const QImage im = pintar("ajuste-desenfoque", [](Diapositiva &d) {
            Capa k;
            k.id = QStringLiteral("ajuste");
            k.tipo = TipoCapa::Ajuste;
            k.ajustes.desenfoque = 0.5;
            d.capas.append(k);
        });
        int distintos = 0, suaves = 0;
        for (int y = 0; y < im.height(); y += 4)
            for (int x = 0; x < im.width(); x += 4) {
                const bool igual = parecido(im.pixelColor(x, y), antes.pixelColor(x, y), 12);
                distintos += !igual;
                const int g = im.pixelColor(x, y).green();
                suaves += g > 60 && g < 230;
            }
        comprobar(suaves > 60 && distintos < 160 * 90 / 5 && parecido(im.pixelColor(lejos), rojo, 6),
                  QStringLiteral("ajuste con desenfoque: %1 suaves, %2 distintos").arg(suaves).arg(distintos));
    }
    comparar(QStringLiteral("grupo"), pintar("grupo", [](Diapositiva &d) {
                 Capa g;
                 g.id = QStringLiteral("grupo");
                 g.tipo = TipoCapa::Grupo;
                 g.escala = 0.5;
                 g.x = 0.25;
                 d.capas[0].grupo = g.id;
                 d.capas.append(g);
             }),
             {{QPoint(300, 180), gris}, {QPoint(480, 180), rojo}, {QPoint(330, 96), blanco}, {QPoint(480, 60), gris}});
    {
        const QImage im = pintar("inclinacion", [](Diapositiva &d) {
            d.capas[0].escala = 0.6;
            d.capas[0].inclinaY = 60.0;
            d.capas[0].silueta.sombra = 0.8;
        });
        auto alto = [&](int x) {
            int n = 0;
            for (int y = 0; y < 360; ++y)
                n += !parecido(im.pixelColor(x, y), gris, 12) && im.pixelColor(x, y).red() > 130;
            return n;
        };
        const int izquierda = alto(250), derecha = alto(390);
        comprobar(std::abs(izquierda - derecha) > 15 && parecido(im.pixelColor(centro), rojo, 6),
                  QStringLiteral("efecto inclinación 3D: %1 / %2").arg(izquierda).arg(derecha));
    }
}

} // namespace

int autoprueba(const QString &carpeta)
{
    fallas = 0;
    QDir().mkpath(carpeta);
    const QDir dir(carpeta);
    registro.setFileName(dir.filePath("registro.txt"));
    if (!registro.open(QIODevice::WriteOnly))
        qWarning("No se pudo crear %s", qPrintable(registro.fileName()));
    const QSize lienzo(640, 360);
    const QColor rojo(200, 40, 40), verde(40, 160, 60), azul(40, 60, 200), blanco(250, 250, 250);

#ifndef Q_OS_ANDROID
    // Sin esto no se puede traer nada de internet; falta si el instalador olvida el complemento de Qt.
    comprobar(QSslSocket::supportsSsl(), QStringLiteral("conexiones cifradas: %1").arg(QSslSocket::activeBackend()));
#endif
    foto(rojo, blanco, {1600, 900}).save(dir.filePath("1.jpg"), "JPG", 95);
    foto(verde, blanco, {1200, 900}).save(dir.filePath("2.png"));
    escribirTono(dir.filePath("tono.wav"), 3, 440);
    const auto superficie = superficieOculta();

    // Primero se fabrica un video, que después se usa como medio.
    {
        Proyecto v = Proyecto::nuevo();
        v.lienzo = lienzo;
        Diapositiva d;
        d.id = nuevoId();
        d.fondo = azul;
        d.duracion = 3 * baseTiempo;
        v.diapositivas = {d};
        AjustesVideo a;
        a.tamano = lienzo;
        const auto r = exportar(v, dir.filePath("clip.mp4"), a, superficie.get(), [](double) { return true; });
        comprobar(r.bien, QStringLiteral("exportar con x264: %1").arg(r.bien ? r.motor : r.error));
        if (!r.bien)
            return fallas;
    }

    Proyecto p = Proyecto::nuevo();
    p.lienzo = lienzo;
    for (const char *n : {"1.jpg", "2.png", "clip.mp4", "tono.wav"}) {
        QString error;
        const auto m = analizarMedio(dir.filePath(QLatin1String(n)), &error);
        comprobar(m.has_value(), QStringLiteral("leer %1 %2").arg(QLatin1String(n), error));
        if (!m)
            return fallas;
        p.medios.append(*m);
    }
    comprobar(p.medios[2].tipo == TipoMedio::Video && std::abs(p.medios[2].duracion - 3 * baseTiempo) < baseTiempo / 10,
              QStringLiteral("duración del video: %1 s").arg(aSegundos(p.medios[2].duracion)));
    const auto &tipos = transiciones();
    for (int i = 0; i < 7; ++i) {
        Diapositiva d;
        d.id = nuevoId();
        d.duracion = 2 * baseTiempo;
        d.transicion.tipo = QLatin1String(tipos[size_t(i) % tipos.size()].id);
        d.transicion.duracion = baseTiempo * 8 / 10;
        Capa c;
        c.id = nuevoId();
        const int medio = i % 3;
        c.medio = p.medios[medio].id;
        c.tipo = medio == 2 ? TipoCapa::Video : TipoCapa::Imagen;
        d.capas.append(c);
        if (i == 0) {
            Capa t;
            t.id = nuevoId();
            t.tipo = TipoCapa::Texto;
            t.texto.contenido = QStringLiteral("Ñandú");
            t.texto.sombra = false;
            t.texto.tamano = 0.3;
            t.giro.animar(0, 10, d.duracion);
            d.capas.append(t);
        }
        p.diapositivas.append(d);
    }
    PistaAudio musica;
    musica.id = nuevoId();
    musica.medio = p.medios[3].id;
    musica.repetir = true;
    p.audio.append(musica);

    const QString archivo = dir.filePath("prueba.mfmx");
    QString error;
    comprobar(guardarProyecto(p, archivo, &error), QStringLiteral("guardar proyecto %1").arg(error));
    auto abierto = abrirProyecto(archivo, &error);
    comprobar(abierto && abierto->diapositivas.size() == 7 && abierto->duracion() == p.duracion(),
              QStringLiteral("abrir proyecto %1").arg(error));
    if (!abierto)
        return fallas;

    try {
        Almacen almacen;
        Dibujante dib(superficie.get(), &almacen, lienzo);
        decir(QStringLiteral("motor gráfico: %1").arg(dib.motor()));
        const QImage im = dib.imagen(p, 0);
        comprobar(parecido(im.pixelColor(600, 340), rojo, 4), QStringLiteral("color de la foto: %1").arg(ver(im.pixelColor(600, 340))));
        comprobar(parecido(im.pixelColor(10, 10), blanco, 4), QStringLiteral("orientación: %1").arg(ver(im.pixelColor(10, 10))));
        int claros = 0;
        for (int x = 0; x < 640; ++x)
            claros += parecido(im.pixelColor(x, 180), blanco, 20);
        comprobar(claros > 60, QStringLiteral("texto visible: %1 puntos").arg(claros));
        for (int i = 1; i < 7; ++i) {
            const qint64 a = p.inicio(i), s = p.solape(i);
            if (!s)
                continue;
            const QImage antes = dib.imagen(p, a), medio = dib.imagen(p, a + s / 2), despues = dib.imagen(p, a + s);
            const double x = diferencia(antes, medio), y = diferencia(medio, despues);
            comprobar(x > 3 && y > 3, QStringLiteral("transición %1: %2 / %3").arg(p.diapositivas[i].transicion.tipo).arg(x, 0, 'f', 1).arg(y, 0, 'f', 1));
            medio.save(dir.filePath(QStringLiteral("transicion-%1.png").arg(p.diapositivas[i].transicion.tipo)));
        }
        probarEfectos(dib, p, dir);
    } catch (const std::exception &e) {
        comprobar(false, QString::fromUtf8(e.what()));
    }

    for (const bool equipo : {false, true}) {
        AjustesVideo a;
        a.tamano = lienzo;
        a.preferirEquipo = equipo;
        QElapsedTimer reloj;
        reloj.start();
        const QString mp4 = dir.filePath(equipo ? "pase-equipo.mp4" : "pase.mp4");
        const auto r = exportar(*abierto, mp4, a, superficie.get(), [](double) { return true; });
        bool aplica = r.aviso.isEmpty();
#ifndef Q_OS_ANDROID
        // No toda computadora tiene una tarjeta que codifique; entonces debe funcionar el camino de siempre.
        aplica = true;
#endif
        comprobar(r.bien && aplica, QStringLiteral("exportar el pase con %1: %2 cuadros en %3 ms %4 %5")
                                                    .arg(r.codificador).arg(r.cuadros).arg(reloj.elapsed()).arg(r.error, r.aviso));
        if (!r.bien)
            continue;
        const auto m = analizarMedio(mp4, &error);
        comprobar(m && std::abs(m->duracion - p.duracion()) < baseTiempo / 10,
                  QStringLiteral("duración: %1 s, esperada %2 s").arg(m ? aSegundos(m->duracion) : -1).arg(aSegundos(p.duracion())));
        try {
            LectorVideo v(mp4);
            bool cambio;
            const QColor c1 = v.en(baseTiempo / 2, lienzo, &cambio).pixelColor(600, 340);
            const QColor c2 = v.en(p.inicio(1) + baseTiempo * 3 / 2, lienzo, &cambio).pixelColor(600, 340);
            const QColor c3 = v.en(p.inicio(2) + baseTiempo, lienzo, &cambio).pixelColor(600, 340);
            const QColor c4 = v.en(baseTiempo / 2, lienzo, &cambio).pixelColor(600, 340); // retroceder
            comprobar(parecido(c1, rojo, 14) && parecido(c2, verde, 14) && parecido(c3, azul, 14) && parecido(c4, rojo, 14),
                      QStringLiteral("colores y orden en el video: %1 %2 %3 %4").arg(ver(c1), ver(c2), ver(c3), ver(c4)));
            LectorAudio s(mp4);
            std::vector<float> b(muestreo * 2);
            s.leer(muestreo * 3 / 2, muestreo, b.data());
            double e = 0;
            int cruces = 0;
            for (int i = 1; i < muestreo; ++i) {
                e += b[size_t(i) * 2] * b[size_t(i) * 2];
                cruces += b[size_t(i) * 2 - 2] < 0 && b[size_t(i) * 2] >= 0;
            }
            comprobar(std::sqrt(e / muestreo) > 0.1 && std::abs(cruces - 440) < 25,
                      QStringLiteral("música: volumen %1, tono %2 Hz").arg(std::sqrt(e / muestreo), 0, 'f', 2).arg(cruces));
        } catch (const std::exception &e) {
            comprobar(false, QString::fromUtf8(e.what()));
        }
    }
    {
        Proyecto q = p;
        for (Diapositiva &d : q.diapositivas)
            d.espera = true;
        Capa k;
        k.id = nuevoId();
        k.tipo = TipoCapa::Texto;
        k.texto.icono = QStringLiteral("flecha");
        k.accion = {TipoAccion::IrA, q.diapositivas[3].id};
        q.diapositivas[0].capas.append(k);
        AjustesVideo a;
        a.tamano = lienzo;
        a.av1 = true;
        const QString html = dir.filePath("pase.html");
        const auto r = exportarPaseWeb(q, html, QStringLiteral("Prueba </script> & más"), a, superficie.get(), [](double) { return true; });
        QFile f(html);
        const QByteArray b = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        comprobar(r.bien && b.contains("\"va\":3") && b.contains("Prueba &lt;/script&gt;") && !b.contains("@VIDEO@") && b.size() > 20000,
                  QStringLiteral("pase para el navegador: %1 KB %2").arg(b.size() / 1024).arg(r.error));
    }
    {
        // Una foto en Display P3 con el rojo más vivo, que sRGB no alcanza.
        QImage foto(64, 36, QImage::Format_RGB32);
        foto.fill(QColor(255, 0, 0));
        foto.setColorSpace(QColorSpace(QColorSpace::DisplayP3));
        const QString ruta = dir.filePath("p3.png");
        foto.save(ruta);
        Proyecto q = Proyecto::nuevo();
        q.lienzo = lienzo;
        Medio m;
        m.id = nuevoId();
        m.ruta = ruta;
        m.tamano = foto.size();
        q.medios = {m};
        Capa k;
        k.id = nuevoId();
        k.tipo = TipoCapa::Imagen;
        k.medio = m.id;
        Diapositiva d;
        d.id = nuevoId();
        d.fondo = QColor(255, 0, 0);
        d.capas = {k};
        d.capas[0].escala = 0.5;
        q.diapositivas = {d};
        Almacen almacen;
        Dibujante dib(superficie.get(), &almacen, lienzo);
        auto puntos = [&] {
            const QImage im = dib.imagen(q, 0);
            const QColor c = im.pixelColor(im.width() / 2, im.height() / 2), f = im.pixelColor(4, 4);
            return QList<int>{c.red(), c.green(), c.blue(), f.red(), f.green(), f.blue()};
        };
        auto cerca = [](const QList<int> &a, const QList<int> &b) {
            return std::equal(a.begin(), a.end(), b.begin(), [](int x, int y) { return std::abs(x - y) <= 2; });
        };
        auto texto = [](const QList<int> &a) {
            QStringList r;
            for (int x : a)
                r.append(QString::number(x));
            return r.join(' ');
        };
        const QList<int> comun = puntos();
        q.gamaAmplia = true;
        const QList<int> amplia = puntos();
        // El rojo de sRGB, escrito en Display P3, es 234 51 35.
        comprobar(cerca(comun, {255, 0, 0, 255, 0, 0}) && cerca(amplia, {255, 0, 0, 234, 51, 35}),
                  QStringLiteral("gama amplia: %1 / %2").arg(texto(comun), texto(amplia)));
        // Lo mismo en la vista previa: en una pantalla sin perfil y en una de gama amplia.
        dib.mostrarEn({});
        const QList<int> sinPerfil = puntos();
        dib.mostrarEn(QColorSpace(QColorSpace::DisplayP3));
        const QList<int> enAmplia = puntos();
        q.gamaAmplia = false;
        const QList<int> comunEnAmplia = puntos();
        comprobar(cerca(sinPerfil, comun) && cerca(enAmplia, amplia) && cerca(comunEnAmplia, {234, 51, 35, 234, 51, 35}),
                  QStringLiteral("colores según la pantalla: %1 / %2 / %3").arg(texto(sinPerfil), texto(enAmplia), texto(comunEnAmplia)));
        q.gamaAmplia = true;
        const QString mp4 = dir.filePath("amplia.mp4");
        AjustesVideo a;
        a.tamano = lienzo;
        const auto r = exportar(q, mp4, a, superficie.get(), [](double) { return true; });
        QFile f(mp4);
        const QByteArray b = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        const qsizetype colr = b.indexOf("colrnclx");
        comprobar(r.bien && colr > 0 && b.mid(colr + 8, 2) == QByteArray("\0\x0c", 2),
                  QStringLiteral("video marcado como Display P3 %1").arg(r.error));
    }
    {
        bool terminoIso = false;
        const auto dvd = exportarDvd(p, dir.filePath("disco.iso"), QStringLiteral("Mañana de café"), false, superficie.get(),
                                     [&](double x) { terminoIso = x >= 1; return true; });
        comprobar(dvd.bien && terminoIso && !QFile::exists(dir.filePath("disco.iso.vob")),
                  QStringLiteral("DVD: %1 KB %2").arg(QFileInfo(dir.filePath("disco.iso")).size() / 1024).arg(dvd.error));
        // Un pase vertical en PAL lleva franjas a los lados.
        Proyecto parado = p;
        parado.lienzo = {360, 640};
        parado.diapositivas.resize(1); // el emulador de Android es lento
        const auto pal = exportarDvd(parado, dir.filePath("pal.iso"), QStringLiteral("Vertical"), true, superficie.get(), [](double) { return true; });
        comprobar(pal.bien && QFileInfo(dir.filePath("pal.iso")).size() > 100000, QStringLiteral("DVD PAL de un pase vertical %1").arg(pal.error));
        const auto bd = exportarBluRay(p, dir.filePath("bluray"), superficie.get(), [](double) { return true; });
        comprobar(bd.bien && QFileInfo(dir.filePath("bluray/BDMV/STREAM/00000.m2ts")).size() % 6144 == 0,
                  QStringLiteral("Blu-ray: %1").arg(bd.error));
    }
    // Una barra blanca que cruza rápido: con desenfoque de movimiento deja estela, y en el video sus cuadros se funden.
    try {
        Proyecto q = Proyecto::nuevo();
        q.lienzo = lienzo;
        Diapositiva d;
        d.id = nuevoId();
        d.duracion = baseTiempo;
        Capa k;
        k.id = nuevoId();
        k.tipo = TipoCapa::Color;
        k.relleno.color1 = Qt::white;
        k.escala = 0.1;
        k.x = Animable(QList<Clave>{{0, -0.5, Curva::Lineal}, {baseTiempo, 0.5}});
        d.capas = {k};
        q.diapositivas = {d};
        int grises[2] = {};
        for (const bool estela : {false, true}) {
            AjustesVideo a;
            a.tamano = lienzo;
            a.desenfoqueMovimiento = estela;
            const QString mp4 = dir.filePath(estela ? "estela.mp4" : "sin-estela.mp4");
            const auto r = exportar(q, mp4, a, superficie.get(), [](double) { return true; });
            comprobar(r.bien, QStringLiteral("exportar en movimiento %1").arg(r.error));
            LectorVideo v(mp4);
            bool cambio;
            auto contar = [](const QImage &im) {
                int n = 0;
                for (int x = 0; x < im.width(); ++x)
                    n += std::abs(im.pixelColor(x, im.height() / 2).green() - 128) < 90;
                return n;
            };
            grises[estela] = contar(v.en(baseTiempo / 2, lienzo, &cambio));
            if (!estela) {
                // A medio camino entre dos cuadros, las orillas son la mezcla de los dos.
                const qint64 entre = baseTiempo / 2 + baseTiempo / 60;
                const int solo = contar(v.en(entre, lienzo, &cambio)), fundido = contar(v.entre(entre, lienzo, &cambio));
                comprobar(fundido > solo + 20, QStringLiteral("cámara lenta suave: %1 -> %2").arg(solo).arg(fundido));
            }
        }
        comprobar(grises[1] > grises[0] + 8, QStringLiteral("desenfoque de movimiento: %1 -> %2").arg(grises[0]).arg(grises[1]));
    } catch (const std::exception &e) {
        comprobar(false, QString::fromUtf8(e.what()));
    }
    decir(fallas ? QStringLiteral("TERMINADA CON %1 FALLAS").arg(fallas) : QStringLiteral("TERMINADA SIN FALLAS"));
    registro.close();
    return fallas;
}

} // namespace mf
