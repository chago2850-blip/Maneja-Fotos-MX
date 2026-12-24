// SPDX-License-Identifier: GPL-3.0-or-later
#include "plantillas.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace mf {

const std::vector<InfoPlantilla> &plantillas()
{
    static const std::vector<InfoPlantilla> lista = {
        {"recuerdos", QT_TRANSLATE_NOOP("Plantillas", "Recuerdos"), QT_TRANSLATE_NOOP("Plantillas", "Lenta y cálida, con fugas de luz")},
        {"boda", QT_TRANSLATE_NOOP("Plantillas", "Boda"), QT_TRANSLATE_NOOP("Plantillas", "Marfil, marcos y polvo de oro")},
        {"fiesta", QT_TRANSLATE_NOOP("Plantillas", "Fiesta"), QT_TRANSLATE_NOOP("Plantillas", "Papel picado, confeti y fuegos artificiales")},
        {"mexico", QT_TRANSLATE_NOOP("Plantillas", "México lindo"), QT_TRANSLATE_NOOP("Plantillas", "Talavera, sarape y colores vivos")},
        {"ofrenda", QT_TRANSLATE_NOOP("Plantillas", "Ofrenda"), QT_TRANSLATE_NOOP("Plantillas", "Noche morada y cempasúchil")},
        {"viaje", QT_TRANSLATE_NOOP("Plantillas", "Viaje"), QT_TRANSLATE_NOOP("Plantillas", "Instantáneas sobre la mesa y cambios de página")},
        {"cine", QT_TRANSLATE_NOOP("Plantillas", "Cine"), QT_TRANSLATE_NOOP("Plantillas", "Franjas, color de película y destellos")},
        {"galeria", QT_TRANSLATE_NOOP("Plantillas", "Galería"), QT_TRANSLATE_NOOP("Plantillas", "Fotos enmarcadas en una sala clara")},
        {"revista", QT_TRANSLATE_NOOP("Plantillas", "Revista"), QT_TRANSLATE_NOOP("Plantillas", "Bloques de color y papel rasgado")},
        {"neon", QT_TRANSLATE_NOOP("Plantillas", "Neón"), QT_TRANSLATE_NOOP("Plantillas", "Marcos encendidos y fallas digitales")},
        {"naturaleza", QT_TRANSLATE_NOOP("Plantillas", "Naturaleza"), QT_TRANSLATE_NOOP("Plantillas", "Verdes, hojas que caen y tinta")},
        {"infantil", QT_TRANSLATE_NOOP("Plantillas", "Infantil"), QT_TRANSLATE_NOOP("Plantillas", "Globos, estrellas y burbujas")},
        {"ritmo", QT_TRANSLATE_NOOP("Plantillas", "Ritmo rápido"), QT_TRANSLATE_NOOP("Plantillas", "Cortes veloces para deporte y redes")},
        {"cuaderno", QT_TRANSLATE_NOOP("Plantillas", "Cuaderno"), QT_TRANSLATE_NOOP("Plantillas", "Fotos pegadas con cinta y brochazos")},
        {"clasico", QT_TRANSLATE_NOOP("Plantillas", "Blanco y negro"), QT_TRANSLATE_NOOP("Plantillas", "Sobria, con telón y tinta")},
    };
    return lista;
}

namespace {

const QString lugarDeFoto = QStringLiteral("foto-de-plantilla");
const QColor transparente(0, 0, 0, 0);

// Va juntando las capas de una diapositiva, de atrás hacia adelante.
struct Hoja {
    Diapositiva d;
    double ancho; // del lienzo, en alturas
    bool parado() const { return ancho < 1; }

    Hoja(double proporcion, double segundos, const char *transicion, double dura) : ancho(proporcion)
    {
        d.id = nuevoId();
        d.duracion = desdeSegundos(segundos);
        d.transicion.tipo = QLatin1String(transicion);
        d.transicion.duracion = desdeSegundos(dura);
    }
    Capa &poner(Capa c)
    {
        c.id = nuevoId();
        d.capas.append(c);
        return d.capas.last();
    }
    // Un panel del tamaño del lienzo; con escala, giro y lugar sirve de franja, de cinta o de marco.
    Capa &color(QColor a, QColor b = {}, int tipo = 0, double angulo = 90)
    {
        Capa c;
        c.tipo = TipoCapa::Color;
        c.relleno = {b.isValid() ? tipo : 0, a, b.isValid() ? b : a, angulo};
        return poner(c);
    }
    Hoja &fondo(QColor a, QColor b, int tipo = 1, double angulo = 90)
    {
        d.fondo = a;
        color(a, b, tipo, angulo);
        return *this;
    }
    Capa &marco(double escala, QColor c, double grueso)
    {
        Capa &m = color(transparente);
        m.escala = escala;
        m.silueta.borde = grueso;
        m.silueta.colorBorde = c;
        return m;
    }
    // La misma foto, borrosa, para llenar todo el lienzo.
    Capa &borrosa(double brillo, double saturacion = 0)
    {
        Capa c;
        c.medio = lugarDeFoto;
        c.extra[senaAdorno] = true;
        c.escala.animar(1.15, 1.32, d.duracion);
        c.ajustes.desenfoque = 0.75;
        c.ajustes.brillo = brillo;
        c.ajustes.saturacion = saturacion;
        return poner(c);
    }
    Capa &foto(double escala, double crece = 1.05)
    {
        Capa c;
        c.medio = lugarDeFoto;
        c.encaje = Encaje::Contener;
        c.escala.animar(escala, escala * crece, d.duracion);
        return poner(c);
    }
    // La foto llena el lienzo y la cámara la recorre.
    Capa &llena(double de, double a, double dx = 0, double dy = 0)
    {
        Capa c;
        c.medio = lugarDeFoto;
        c.escala.animar(de, a, d.duracion);
        if (dx != 0)
            c.x.animar(-dx, dx, d.duracion);
        if (dy != 0)
            c.y.animar(-dy, dy, d.duracion);
        return poner(c);
    }
    Capa &icono(const char *id, double x, double y, double tam, QColor c, double opacidad = 1)
    {
        Capa k;
        k.tipo = TipoCapa::Texto;
        k.texto.icono = QLatin1String(id);
        k.texto.tamano = tam;
        k.texto.color = c;
        k.texto.sombra = false;
        k.x = x;
        k.y = y;
        k.opacidad = opacidad;
        return poner(k);
    }
    Capa &letrero(const QString &t, const char *fuente, double tam, QColor c, MovimientoTexto m, PiezaTexto pieza = PiezaTexto::Palabra)
    {
        Capa k;
        k.tipo = TipoCapa::Texto;
        k.texto.contenido = t;
        k.texto.fuente = QLatin1String(fuente);
        k.texto.color = c;
        // En un lienzo angosto cabe menos texto por renglón.
        k.texto.tamano = tam * std::clamp(ancho / 1.5, 0.42, 1.0);
        k.texto.sombra = false;
        k.animaTexto.entra = m;
        k.animaTexto.pieza = pieza;
        return poner(k);
    }
    // Iconos iguales regados con un orden fijo; se mueven cada uno a su paso.
    void regar(const char *id, const QList<QColor> &colores, int cuantos, double tam, double opacidad, Regla regla, double fuerza, double ritmo, bool caen = false)
    {
        for (int i = 0; i < cuantos; ++i) {
            // La razón áurea reparte los lugares sin amontonarlos ni formar renglones.
            const double a = std::fmod(0.13 + i * 0.6180339887, 1.0), b = std::fmod(0.29 + i * 0.7548776662, 1.0), k = 0.6 + 0.8 * std::fmod(i * 0.569840, 1.0);
            const double y = b - 0.5, libre = std::abs(a - 0.5) < 0.38 && std::abs(y) < 0.17 && !caen ? (y < 0 ? -0.26 : 0.26) : 0;
            Capa &c = icono(id, a - 0.5, y + libre, tam * k, colores[i % colores.size()], opacidad);
            if (caen) {
                c.y = Animable(QList<Clave>{{0, b - 0.9, Curva::Lineal}, {d.duracion, b - 0.9 + 0.75 * k}});
                c.x = Animable(QList<Clave>{{0, a - 0.52}, {d.duracion, a - 0.46}});
            }
            c.giro = a * 60 - 30;
            c.reglas = {{regla, fuerza, ritmo * k}};
        }
    }
};

void enmarcar(Capa &c, double borde, QColor color, double sombra, double esquinas = 0)
{
    c.silueta.borde = borde;
    c.silueta.colorBorde = color;
    c.silueta.sombra = sombra;
    c.silueta.tamanoSombra = 0.35;
    c.silueta.esquinas = esquinas;
}

} // namespace

Proyecto plantilla(const QString &id, const QString &titulo, const QString &cierre, QSize lienzo)
{
    using M = MovimientoTexto;
    const double w = lienzo.isEmpty() ? 16.0 / 9 : double(lienzo.width()) / lienzo.height();
    const bool parado = w < 1;
    QList<Hoja> hojas;
    std::optional<Hoja> portada, final;
    const auto hoja = [&](double s, const char *t, double dura) -> Hoja & {
        hojas.append(Hoja(w, s, t, dura));
        return hojas.last();
    };
    // La portada y el cierre comparten fondo: `vestido` lo dibuja y luego va el letrero.
    const auto letreros = [&](double s, const char *t, double dura, const std::function<void(Hoja &)> &vestido, const char *fuente, double tam, QColor c, M m,
                              PiezaTexto pieza = PiezaTexto::Palabra, const std::function<void(Hoja &)> &encima = [](Hoja &) {}) {
        for (auto &[texto, destino] : {std::pair<QString, std::optional<Hoja> &>(titulo.trimmed(), portada), {cierre.trimmed(), final}}) {
            if (texto.isEmpty())
                continue;
            Hoja h(w, s, t, dura);
            h.d.nombre = texto;
            vestido(h);
            h.letrero(texto, fuente, tam, c, m, pieza);
            encima(h);
            destino.emplace(std::move(h));
        }
    };

    if (id == u"recuerdos") {
        const QColor crema("#FFF1DC");
        const auto calida = [](Capa &c) { c.ajustes.temperatura = 0.18; c.ajustes.vineta = 0.35; };
        letreros(5, "fuga-de-luz", 2, [&](Hoja &h) {
            h.fondo("#6B3A24", "#1E0F0C", 2);
            h.regar("destello", {"#FFD9A0"}, 9, 0.05, 0.5, Regla::Parpadear, 0.9, 0.3);
            h.marco(0.88, "#C99A62", 0.003);
        }, "Fraunces", 0.13, crema, M::Aparecer);
        calida(hoja(7, "fuga-de-luz", 2).llena(1.04, 1.2));
        {
            Hoja &h = hoja(7, "luces-de-fiesta", 1.8);
            h.borrosa(-0.25);
            Capa &c = h.foto(0.82);
            enmarcar(c, 0.014, crema, 0.55);
            calida(c);
        }
        calida(hoja(7, "fundido", 1.6).llena(1.22, 1.06, 0.03));
        {
            Hoja &h = hoja(7, "fuga-de-luz", 2);
            h.fondo("#5B3322", "#1E0F0C", 2);
            Capa &c = h.foto(0.78, 1.04);
            c.giro.animar(-2.5, -0.5, h.d.duracion);
            enmarcar(c, 0.03, crema, 0.6);
            calida(c);
        }
    } else if (id == u"boda") {
        const QColor oro("#B98A3E"), marfil("#FFFBF2");
        const auto papel = [&](Hoja &h) {
            h.fondo(marfil, "#EFE3CF", 2);
            h.marco(0.95, oro, 0.0025);
            h.marco(0.93, oro, 0.0012);
        };
        letreros(5.5, "polvo-de-oro", 2, papel, "Playfair Display", 0.125, "#5A4326", M::Subir, PiezaTexto::Letra, [&](Hoja &h) {
            h.icono("anillos", 0, parado ? -0.2 : -0.27, 0.12, oro).reglas = {{Regla::Flotar, 0.1, 0.25}};
        });
        {
            Hoja &h = hoja(6.5, "polvo-de-oro", 2);
            papel(h);
            enmarcar(h.foto(0.80, 1.03), 0.012, Qt::white, 0.35);
        }
        {
            Capa &c = hoja(6.5, "destello", 1.4).llena(1.05, 1.2);
            c.ajustes.brillo = 0.05;
            c.ajustes.saturacion = -0.12;
        }
        {
            Hoja &h = hoja(6.5, "polvo-de-oro", 2);
            papel(h);
            Capa &c = h.foto(0.80, 1.03);
            c.silueta.forma = Forma::Elipse;
            enmarcar(c, 0.008, oro, 0.3);
            h.icono("corazon", parado ? -0.36 : -0.41, 0.38, 0.06, oro, 0.8).reglas = {{Regla::Latir, 0.4, 0.5}};
            h.icono("corazon", parado ? 0.36 : 0.41, -0.38, 0.06, oro, 0.8).reglas = {{Regla::Latir, 0.4, 0.5}};
        }
        {
            Hoja &h = hoja(6.5, "luces-de-fiesta", 1.8);
            h.borrosa(0.18, -0.3);
            enmarcar(h.foto(0.84), 0.016, marfil, 0.45);
        }
    } else if (id == u"fiesta") {
        const QColor rosa("#D81E72"), sol("#FFC93C"), agua("#0AA79B"), crema("#FFF6E5"), uva("#6B2C91");
        // Un cordel de papel picado que se mece arriba.
        const auto cordel = [&](Hoja &h) {
            const QColor c[] = {sol, agua, crema, rosa, uva, sol, agua};
            const int n = parado ? 4 : 7;
            for (int i = 0; i < n; ++i) {
                const double x = (i + 0.5) / n - 0.5;
                Capa &k = h.icono("picado", x, -0.42 + 0.05 * (1 - 4 * x * x), parado ? 0.13 : 0.2, c[i]);
                k.reglas = {{Regla::Mecer, 0.16, 0.45 + 0.05 * (i % 3)}};
                k.texto.sombra = true;
            }
        };
        letreros(4.5, "fuegos-artificiales", 1.8, [&](Hoja &h) { h.fondo("#F0338A", "#8E0E4B", 2); h.regar("estrella", {sol, crema}, 14, 0.05, 0.7, Regla::Girar, 0.4, 0.4); },
                 "Pacifico", 0.17, crema, M::Crecer, PiezaTexto::Letra, cordel);
        {
            Hoja &h = hoja(4.5, "confeti", 1.4);
            h.fondo("#FFD75E", "#F39A1F", 2);
            Capa &c = h.foto(0.78);
            c.y = 0.05;
            c.giro.animar(-4, 2, h.d.duracion);
            enmarcar(c, 0.022, Qt::white, 0.45);
            cordel(h);
        }
        hoja(4.5, "papel-picado", 1.2).llena(1.02, 1.2, 0.03);
        {
            Hoja &h = hoja(4.5, "fuegos-artificiales", 1.8);
            h.fondo("#13B9AB", "#065A5C", 2);
            h.regar("globo", {rosa, sol, crema}, 9, 0.12, 0.9, Regla::Flotar, 0.5, 0.3);
            Capa &c = h.foto(0.82);
            c.silueta.forma = Forma::Circulo;
            enmarcar(c, 0.022, sol, 0.4);
        }
        {
            Hoja &h = hoja(4.5, "confeti", 1.4);
            h.fondo("#F0338A", "#8E0E4B", 2);
            Capa &c = h.foto(0.78);
            c.y = 0.05;
            c.giro.animar(4, -2, h.d.duracion);
            enmarcar(c, 0.022, Qt::white, 0.45);
            cordel(h);
        }
    } else if (id == u"mexico") {
        const QColor crema("#FFF6E5"), azul("#183E96"), rosa("#D81E72"), sol("#FFC21F");
        letreros(5, "sarape", 1.6, [&](Hoja &h) {
            h.fondo("#E5287F", "#A80F55", 2);
            h.regar("flor", {sol, crema, "#0AA79B"}, 12, 0.13, 0.35, Regla::Girar, 0.15, 0.2);
        }, "Bricolage Grotesque", 0.16, crema, M::Subir, PiezaTexto::Letra);
        {
            Hoja &h = hoja(5, "talavera", 1.8);
            h.fondo(crema, "#F3DFB8", 2);
            h.marco(0.965, azul, 0.014);
            h.marco(0.91, sol, 0.005);
            enmarcar(h.foto(0.78, 1.04), 0.012, azul, 0.35);
            for (double x : {-1.0, 1.0})
                for (double y : {-1.0, 1.0})
                    h.icono("flor", x * (parado ? 0.41 : 0.44), y * (parado ? 0.45 : 0.415), parado ? 0.07 : 0.11, x * y > 0 ? rosa : azul).reglas = {{Regla::Girar, 0.12, x}};
        }
        hoja(5, "sarape", 1.6).llena(1.04, 1.18, -0.03).ajustes.saturacion = 0.15;
        {
            Hoja &h = hoja(5, "papel-picado", 1.4);
            h.fondo("#12A69A", "#0A6C70", 1, 45);
            Capa &c = h.foto(0.80);
            c.giro = -2;
            enmarcar(c, 0.02, crema, 0.4);
            h.regar("picado", {sol, rosa}, 6, 0.1, 0.25, Regla::Mecer, 0.3, 0.4);
        }
        hoja(5, "talavera", 1.8).llena(1.18, 1.03, 0.02).ajustes.saturacion = 0.15;
    } else if (id == u"ofrenda") {
        const QList<QColor> petalos{"#F06A00", "#FFB02E", "#FF8A0A", "#D94F00"};
        const auto noche = [&](Hoja &h) {
            h.fondo("#4B1E6D", "#150726", 2);
            h.regar("destello", {"#FFD98A"}, 14, 0.03, 0.7, Regla::Parpadear, 1, 0.5);
        };
        const auto ramos = [&](Hoja &h) {
            int i = 0;
            for (double x : {-1.0, 1.0})
                for (const auto &[a, b, t] : {std::tuple(0.47, 0.45, 0.30), {0.36, 0.49, 0.20}, {0.49, 0.27, 0.18}, {0.42, 0.34, 0.12}})
                    h.icono("flor", x * a, b, t * (parado ? 0.6 : 1), petalos[i++ % 4]).reglas = {{Regla::Girar, 0.1, x * 0.3}};
        };
        letreros(5.5, "cempasuchil", 2.4, noche, "Fraunces", 0.14, "#FFC04A", M::Aparecer, PiezaTexto::Letra, ramos);
        {
            Hoja &h = hoja(6.5, "cempasuchil", 2.4);
            noche(h);
            enmarcar(h.foto(0.80, 1.04), 0.012, "#FF9100", 0.7);
            ramos(h);
        }
        {
            Hoja &h = hoja(6.5, "luces-de-fiesta", 2);
            Capa &c = h.llena(1.04, 1.18);
            c.ajustes.temperatura = 0.2;
            c.ajustes.vineta = 0.6;
        }
        {
            Hoja &h = hoja(6.5, "papel-picado", 1.8);
            noche(h);
            Capa &c = h.foto(0.82, 1.04);
            c.silueta.forma = Forma::Elipse;
            enmarcar(c, 0.012, "#FFC04A", 0.7);
            h.regar("flor", petalos, 10, 0.07, 0.9, Regla::Girar, 0.4, 0.3, true);
        }
    } else if (id == u"viaje") {
        const QColor papel("#FFFDF7");
        const auto mesa = [](Hoja &h) { h.fondo("#2F6F7E", "#123741", 2); };
        letreros(4.5, "pagina", 1.4, [&](Hoja &h) {
            mesa(h);
            h.regar("nube", {papel}, 7, 0.16, 0.18, Regla::Vaiven, 0.4, 0.12);
        }, "Caveat", 0.22, papel, M::Escribir, PiezaTexto::Letra, [&](Hoja &h) {
            Capa &k = h.icono("avion", 0, -0.28, 0.13, "#FFC93C");
            k.x.animar(-0.6, 0.6, h.d.duracion);
            k.y.animar(-0.22, -0.36, h.d.duracion);
            k.giro = 80;
        });
        for (int i = 0; i < 2; ++i) {
            Hoja &h = hoja(5, i ? "exhibicion" : "pagina", i ? 1.8 : 1.4);
            if (i)
                h.borrosa(-0.2);
            else
                mesa(h);
            // Dos tarjetas vacías debajo, como un montón de fotos.
            for (double g : {9.0, -8.0}) {
                Capa &t = h.color("#E9E2D3");
                t.escala = 0.70;
                t.giro = i ? -g : g;
                t.silueta.sombra = 0.5;
            }
            Capa &c = h.foto(0.74, 1.05);
            c.giro.animar(i ? 5 : -5, i ? 2 : -2, h.d.duracion);
            enmarcar(c, 0.035, papel, 0.6);
            h.icono(i ? "brujula" : "lugar", i ? 0.40 : -0.40, 0.36, parado ? 0.08 : 0.13, i ? "#FFC93C" : "#E8453C").giro = i ? 12 : -10;
            hoja(5, i ? "latigazo" : "acercamiento", 1).llena(i ? 1.2 : 1.04, i ? 1.04 : 1.18, i ? 0 : 0.03);
        }
    } else if (id == u"cine") {
        const auto pelicula = [](Hoja &h, Capa &c) {
            c.ajustes.contraste = 0.18;
            c.ajustes.saturacion = -0.15;
            c.ajustes.mapaOscuro = "#062A36";
            c.ajustes.mapaClaro = "#FFDDB0";
            c.ajustes.mapa = 0.28;
            c.ajustes.vineta = 0.45;
            for (double y : {-0.89, 0.89})
                h.color(Qt::black).y = y;
        };
        letreros(5, "destello", 1.4, [](Hoja &h) { h.fondo("#1A2A30", "#020405", 2); }, "Anton", 0.17, "#F4E9D4", M::Aparecer, PiezaTexto::Letra, [](Hoja &h) {
            h.d.capas.last().escala.animar(1, 1.1, h.d.duracion);
            for (double y : {-0.89, 0.89})
                h.color(Qt::black).y = y;
        });
        const char *t[] = {"destello", "prisma", "brasas", "acercamiento"};
        const double de[] = {1.05, 1.22, 1.1, 1.2}, a[] = {1.2, 1.05, 1.1, 1.04}, x[] = {0, 0.02, -0.045, 0};
        for (int i = 0; i < 4; ++i) {
            Hoja &h = hoja(5.5, t[i], i == 2 ? 2 : 1.3);
            pelicula(h, h.llena(de[i], a[i], x[i]));
        }
    } else if (id == u"galeria") {
        const auto muro = [](Hoja &h) { h.fondo("#FBFAF7", "#D9D5CD", 2); };
        letreros(4.5, "puertas", 1.6, muro, "Figtree", 0.12, "#221C1F", M::Lateral, PiezaTexto::Renglon);
        const char *t[] = {"exhibicion", "puertas", "exhibicion", "cubo"};
        for (int i = 0; i < 4; ++i) {
            Hoja &h = hoja(6, t[i], i % 2 ? 1.5 : 2);
            muro(h);
            // El marco oscuro va detrás de una foto con paspartú blanco.
            Capa &c = h.foto(0.76, 1.03);
            enmarcar(c, i % 2 ? 0.045 : 0.03, i == 2 ? QColor("#221C1F") : QColor(Qt::white), 0.55);
        }
    } else if (id == u"revista") {
        const QColor fondos[] = {"#D81E72", "#FFC93C", "#14B8A6", "#F4EDE2"}, bloques[] = {"#FFC93C", "#3A1029", "#FFF6E5", "#E8453C"};
        const char *t[] = {"rasgado", "voltear", "rasgado", "barrido"};
        letreros(4.5, "rasgado", 1.3, [&](Hoja &h) {
            h.fondo("#F4EDE2", "#F4EDE2");
            Capa &b = h.color("#D81E72");
            (h.ancho < 1.2 ? b.y : b.x) = -0.72; // en cuadrado, de lado taparía el título
            Capa &r = h.color("#FFC93C");
            r.silueta.forma = Forma::Circulo;
            r.escala = 0.62;
            r.x = 0.34;
            r.y = 0.24;
            r.reglas = {{Regla::Flotar, 0.15, 0.2}};
        }, "Bricolage Grotesque", 0.18, "#2A0B1D", M::Subir);
        for (int i = 0; i < 4; ++i) {
            Hoja &h = hoja(4.5, t[i], i == 1 ? 1.2 : 1.3);
            h.fondo(fondos[i], fondos[i]);
            const double lado = i % 2 ? 1 : -1;
            // Un bloque llena la mitad y entra deslizándose.
            Capa &b = h.color(bloques[i]);
            Animable &eje = parado ? b.y : b.x;
            eje = Animable(QList<Clave>{{0, lado * 1.1, Curva::Salida}, {desdeSegundos(1.6), lado * 0.62}});
            Capa &c = h.foto(parado ? 0.82 : 0.80, 1.03);
            (parado ? c.y : c.x) = lado * (parado ? 0.04 : 0.06);
            enmarcar(c, 0, Qt::white, 0.45);
            Capa &r = h.color(transparente);
            r.silueta.forma = Forma::Circulo;
            r.silueta.borde = 0.014;
            r.silueta.colorBorde = bloques[i];
            r.escala = 0.26;
            r.x = -lado * 0.42;
            r.y = -0.36;
        }
    } else if (id == u"neon") {
        const QColor rosa("#FF2E93"), cian("#22E3FF"), lima("#C8FF3D");
        const auto noche = [](Hoja &h) { h.fondo("#2A0F4A", "#07030F", 2); };
        letreros(4, "falla-digital", 1, [&](Hoja &h) {
            noche(h);
            for (const auto &[e, c] : {std::pair(0.86, rosa), {0.82, cian}})
                h.marco(e, c, 0.004).reglas = {{Regla::Parpadear, 0.5, e * 1.3}};
        }, "Anton", 0.18, "#F6EFFF", M::Escribir, PiezaTexto::Letra, [&](Hoja &h) {
            Capa &k = h.d.capas.last();
            k.ajustes.separacion = 0.4;
            k.reglas = {{Regla::Temblar, 0.3, 0.6}};
        });
        const char *t[] = {"falla-digital", "panal", "falla-digital", "prisma"};
        const QColor uno[] = {rosa, cian, lima, rosa}, dos[] = {cian, lima, rosa, lima};
        for (int i = 0; i < 4; ++i) {
            Hoja &h = hoja(4, t[i], i % 2 ? 1.5 : 1);
            if (i == 2) {
                h.llena(1.05, 1.2).ajustes.separacion.animar(0.35, 0, desdeSegundos(1.5));
                h.marco(0.93, lima, 0.005).reglas = {{Regla::Parpadear, 0.7, 1}};
                continue;
            }
            noche(h);
            Capa &c = h.foto(0.78);
            enmarcar(c, 0.007, uno[i], 0);
            for (int k = 0; k < 2; ++k) {
                Capa &m = h.marco(k ? 0.95 : 0.9, k ? uno[i] : dos[i], 0.003);
                m.giro.animar(k ? 2 : -2, k ? -1 : 1, h.d.duracion);
                m.reglas = {{Regla::Parpadear, 0.6, 0.8 + 0.5 * k}};
            }
        }
    } else if (id == u"naturaleza") {
        const QList<QColor> verdes{"#7FB069", "#B7D36B", "#E6AA3F"};
        letreros(5, "tinta", 2, [&](Hoja &h) {
            h.fondo("#2F5D3A", "#0E2417", 2);
            h.regar("hoja", verdes, 12, 0.11, 0.6, Regla::Mecer, 0.6, 0.35, true);
        }, "Playfair Display", 0.14, "#F5F3DC", M::Aparecer);
        hoja(6.5, "tinta", 2.2).llena(1.04, 1.2, 0.02);
        {
            Hoja &h = hoja(6.5, "burbujas", 2);
            h.borrosa(-0.2, 0.1);
            enmarcar(h.foto(0.82), 0, Qt::white, 0.6, 0.12);
            h.regar("hoja", verdes, 7, 0.08, 0.85, Regla::Mecer, 0.7, 0.4, true);
        }
        hoja(6.5, "oleaje", 1.8).llena(1.2, 1.04, -0.02);
        {
            Hoja &h = hoja(6.5, "tinta", 2.2);
            h.fondo("#E9EFD8", "#B5CC96", 2);
            enmarcar(h.foto(0.80), 0.014, "#FDFCF3", 0.4, 0.08);
            h.icono("hoja", parado ? -0.40 : -0.43, 0.38, 0.2, "#4F8A4C").reglas = {{Regla::Mecer, 0.25, 0.3}};
            h.icono("hoja", parado ? -0.30 : -0.36, 0.44, 0.14, "#7FB069").reglas = {{Regla::Mecer, 0.35, 0.36}};
        }
    } else if (id == u"infantil") {
        const QList<QColor> dulces{"#FF6F91", "#FFC75F", "#4D96FF", "#6BCB77"};
        const auto cielo = [](Hoja &h) {
            h.fondo("#BFE9FF", "#7CC6F2", 1);
            h.regar("nube", {QColor(Qt::white)}, 6, 0.2, 0.85, Regla::Vaiven, 0.35, 0.12);
        };
        letreros(4.5, "burbujas", 1.8, cielo, "Pacifico", 0.17, "#E9417A", M::Bajar, PiezaTexto::Letra, [&](Hoja &h) {
            for (int i = 0; i < 4; ++i)
                h.icono("globo", (i - 1.5) * 0.26, 0.33, parado ? 0.12 : 0.2, dulces[i]).reglas = {{Regla::Flotar, 0.4, 0.3 + 0.07 * i}, {Regla::Mecer, 0.2, 0.4}};
        });
        {
            Hoja &h = hoja(4.5, "burbujas", 1.8);
            cielo(h);
            Capa &c = h.foto(0.76);
            c.giro.animar(-3, 3, h.d.duracion);
            enmarcar(c, 0.03, Qt::white, 0.3, 0.2);
            for (double x : {-1.0, 1.0})
                h.icono("globo", x * 0.42, 0.2, parado ? 0.12 : 0.22, dulces[x > 0 ? 0 : 1]).reglas = {{Regla::Flotar, 0.4, 0.35 + 0.05 * x}, {Regla::Mecer, 0.2, 0.4}};
        }
        {
            Hoja &h = hoja(4.5, "confeti", 1.4);
            h.fondo("#FFE08A", "#FFB84D", 2);
            h.regar("estrella", {QColor(Qt::white), dulces[0], dulces[2]}, 14, 0.09, 0.9, Regla::Girar, 0.4, 0.3);
            Capa &c = h.foto(0.86);
            c.silueta.forma = Forma::Flor;
            enmarcar(c, 0.02, Qt::white, 0.3);
        }
        {
            Hoja &h = hoja(4.5, "remolino", 1.6);
            h.fondo("#FFC2D4", "#FF8FB1", 2);
            h.regar("corazon", {QColor(Qt::white), "#E9417A"}, 12, 0.07, 0.8, Regla::Latir, 0.7, 0.6);
            Capa &c = h.foto(0.78);
            c.giro.animar(3, -3, h.d.duracion);
            enmarcar(c, 0.03, Qt::white, 0.3, 0.2);
        }
        hoja(4.5, "burbujas", 1.8).llena(1.04, 1.18);
    } else if (id == u"ritmo") {
        letreros(2.5, "torbellino", 0.7, [](Hoja &h) { h.fondo("#FFD400", "#FFB000", 2); }, "Anton", 0.24, "#141014", M::Crecer, PiezaTexto::Palabra, [](Hoja &h) {
            h.d.capas.last().reglas = {{Regla::Latir, 0.35, 2}};
        });
        const char *t[] = {"latigazo", "corte", "torbellino", "cubo", "corte", "falla-digital"};
        const double de[] = {1.05, 1.35, 1.1, 1.05, 1.3, 1.1}, a[] = {1.22, 1.12, 1.3, 1.2, 1.1, 1.28}, x[] = {0.02, 0, -0.02, 0, 0.03, 0};
        for (int i = 0; i < 6; ++i) {
            Hoja &h = hoja(2.2, t[i], 0.7);
            Capa &c = h.llena(de[i], a[i], x[i]);
            c.ajustes.contraste = 0.15;
            c.ajustes.saturacion = 0.12;
            if (i % 3 == 1) {
                Capa &m = h.marco(0.9, "#FFD400", 0.012);
                m.escala = Animable(QList<Clave>{{0, 1.2, Curva::Salida}, {desdeSegundos(0.5), 0.9}});
            }
        }
    } else if (id == u"cuaderno") {
        const QColor tinta("#2B2A4C");
        const auto papel = [](Hoja &h) {
            h.fondo("#FBF6E9", "#EFE5CC", 2);
        };
        const auto cinta = [&](Hoja &h, double x, double y, double giro, QColor c) {
            c.setAlphaF(0.78f);
            Capa &k = h.color(c);
            k.escala = parado ? 0.13 : 0.1;
            k.x = x;
            k.y = y;
            k.giro = giro;
        };
        letreros(4.5, "brochazos", 1.6, papel, "Caveat", 0.24, tinta, M::Escribir, PiezaTexto::Letra, [&](Hoja &h) {
            h.icono("destello", -0.36, -0.3, 0.1, "#E8453C").reglas = {{Regla::Mecer, 0.4, 0.5}};
            h.icono("corazon", 0.37, 0.3, 0.11, "#D81E72").reglas = {{Regla::Mecer, 0.4, 0.4}};
        });
        const char *t[] = {"brochazos", "pagina", "brochazos", "rasgado"}, *adornos[] = {"flor", "sol", "estrella", "hoja"};
        const QColor cintas[] = {"#F7B2C4", "#A7D7C5", "#FFD66B", "#B9C7F0"}, colores[] = {"#D81E72", "#F39A1F", "#4D96FF", "#4F8A4C"};
        for (int i = 0; i < 4; ++i) {
            Hoja &h = hoja(5.5, t[i], 1.6);
            papel(h);
            const double g = i % 2 ? 2.5 : -2.5;
            Capa &c = h.foto(0.78, 1.0);
            c.giro = g;
            enmarcar(c, 0.02, Qt::white, 0.35);
            cinta(h, 0, parado ? -0.24 : -0.40, g * 1.5, cintas[i]);
            h.icono(adornos[i], (i % 2 ? -1 : 1) * 0.42, i < 2 ? 0.36 : -0.34, parado ? 0.09 : 0.14, colores[i]).reglas = {{Regla::Mecer, 0.35, 0.4}};
        }
    } else if (id == u"clasico") {
        const auto gris = [](Capa &c) { c.ajustes.saturacion = -1; c.ajustes.contraste = 0.15; };
        letreros(5, "telon", 1.8, [](Hoja &h) { h.fondo("#2A2A2C", "#050506", 2); h.marco(0.9, "#D8D4CC", 0.002); }, "Playfair Display", 0.14, "#F2EFE8", M::Aparecer);
        gris(hoja(6.5, "telon", 1.8).llena(1.04, 1.16));
        {
            Hoja &h = hoja(6.5, "tinta", 2.2);
            h.fondo("#F6F4EF", "#D5D2CA", 2);
            Capa &c = h.foto(0.80, 1.03);
            enmarcar(c, 0.004, "#1A1A1C", 0.45);
            gris(c);
        }
        gris(hoja(6.5, "fundido", 1.8).llena(1.18, 1.04, 0.02));
        {
            Hoja &h = hoja(6.5, "telon", 1.8);
            h.fondo("#1C1C1E", "#050506", 2);
            Capa &c = h.foto(0.82, 1.03);
            enmarcar(c, 0.018, "#F2EFE8", 0.5);
            gris(c);
        }
    }

    Proyecto r = Proyecto::nuevo();
    if (!lienzo.isEmpty())
        r.lienzo = lienzo;
    if (portada)
        r.diapositivas.append(portada->d);
    for (const Hoja &h : std::as_const(hojas))
        r.diapositivas.append(h.d);
    if (final)
        r.diapositivas.append(final->d);
    return r;
}

Proyecto conPlantilla(const Proyecto &p, const QString &id, const QString &titulo, const QString &cierre, bool conservar)
{
    Proyecto r = vestir(p, plantilla(id, titulo, cierre, p.lienzo));
    const double lienzo = double(r.lienzo.width()) / r.lienzo.height();
    for (Diapositiva &d : r.diapositivas) {
        const auto antes = std::find_if(p.diapositivas.cbegin(), p.diapositivas.cend(), [&](const Diapositiva &x) { return x.id == d.id; });
        if (conservar && antes != p.diapositivas.cend())
            d.cambiarDuracion(antes->duracion);
        const Capa *foto = principalDe(d);
        const Medio *m = foto && !d.extra.contains(senaTema) ? r.medio(foto->medio) : nullptr;
        if (!m || m->tamano.isEmpty() || foto->encaje != Encaje::Cubrir)
            continue;
        const double suya = m->tamano.width() * foto->recorte.width() / (m->tamano.height() * foto->recorte.height());
        if (std::min(suya / lienzo, lienzo / suya) > 0.6)
            continue;
        const auto lugar = foto - d.capas.constData();
        Capa fondo = *foto;
        fondo.id = nuevoId();
        fondo.nombre = QStringLiteral("Fondo");
        fondo.extra[senaTema] = true;
        fondo.silencio = true;
        fondo.ajustes.desenfoque = 0.75;
        fondo.ajustes.brillo = fondo.ajustes.brillo.inicial() - 0.2;
        Capa &c = d.capas[lugar];
        c.encaje = Encaje::Contener;
        c.x = c.y = 0.0;
        c.escala.animar(0.92, 1.0, d.duracion);
        c.silueta.sombra = 0.5;
        d.capas.insert(lugar, fondo);
    }
    return r;
}

} // namespace mf
