// SPDX-License-Identifier: GPL-3.0-or-later
#include "titulos.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>

namespace mf {

using M = MovimientoTexto;
using Q = Permanencia;
using C = ClaseTitulo;

const std::vector<TipoTitulo> &titulos()
{
#define T(x) QT_TRANSLATE_NOOP("Titulos", x)
    static const std::vector<TipoTitulo> lista = {
        {"estreno", T("Gran estreno"), T("Letras de oro que se abren"), C::Apertura, T("Nuestra historia"), T("Una familia para siempre")},
        {"suspenso", T("Suspenso"), T("Letras separadas que se enfocan"), C::Apertura, T("LA CASA"), T("basada en hechos reales")},
        {"accion", T("Acción"), T("Golpes con chispa y metal"), C::Apertura, T("SIN FRENOS"), T("ESTE VERANO")},
        {"neon", T("Neón"), T("Tubos que prenden y parpadean"), C::Apertura, T("Noche"), T("DE FIESTA")},
        {"incandescente", T("Incandescente"), T("Letras de fuego"), C::Apertura, T("LEYENDA"), T("el comienzo")},
        {"retro", T("Retro ochentas"), T("Metal, horizonte y luz rosa"), C::Apertura, T("AVENTURA"), T("Vol. 1")},
        {"galaxia", T("Desde lejos"), T("Llega del fondo entre destellos"), C::Apertura, T("INFINITO"), T("más allá del cielo")},
        {"terror", T("Terror"), T("Tinta roja que tiembla"), C::Apertura, T("NO MIRES"), T("atrás")},
        {"documental", T("Documental"), T("Sobrio, con una línea que lo revela"), C::Apertura, T("Oaxaca"), T("Colores, sabores y raíces")},
        {"feria", T("Feria"), T("Letras de colores que brincan"), C::Apertura, T("¡Feliz cumpleaños!"), T("hoy celebramos")},
        {"rotulo-barra", T("Rótulo con barra"), T("Nombre y dato en dos franjas"), C::Rotulo, T("María López"), T("Abuela y cocinera")},
        {"rotulo-linea", T("Rótulo con línea"), T("El texto sale de una línea fina"), C::Rotulo, T("Valle de Bravo"), T("Estado de México")},
        {"rotulo-noticia", T("Noticiero"), T("Franja a todo lo ancho"), C::Rotulo, T("ÚLTIMA HORA"), T("Ya nació el nuevo integrante de la familia")},
        {"rotulo-lugar", T("Lugar y fecha"), T("Con un marcador, como en los viajes"), C::Rotulo, T("Guanajuato"), T("Diciembre de 2026")},
        {"rotulo-cinta", T("Cinta que corre"), T("Un mensaje que cruza la pantalla"), C::Rotulo, T("Gracias a todos los que nos acompañaron en este día tan especial"), ""},
        {"cita", T("Cita"), T("Una frase con sus comillas"), C::Frase, T("La vida es lo que pasa mientras tomamos fotos"), T("La abuela")},
        {"maquina", T("Máquina de escribir"), T("Letra por letra"), C::Frase, T("Todo empezó una tarde de abril"), ""},
        {"romance", T("Romance"), T("Escrita a mano, se vuelve humo"), C::Frase, T("Ana y Luis"), T("para toda la vida")},
        {"mensaje", T("Mensaje destacado"), T("Palabra por palabra, con recuadro"), C::Frase, T("Nunca dejes de viajar"), ""},
        {"creditos", T("Créditos que suben"), T("Como al final de una película"), C::Creditos,
         T("Dirección\nTu nombre\n\nFotografía\nTu nombre\n\nMúsica\nTu nombre\n\nGracias a\nToda la familia"), ""},
        {"infinito", T("Relato al infinito"), T("El texto se aleja hacia el horizonte"), C::Creditos,
         T("Hace muchos años, en un pueblo entre montañas, dos familias se encontraron en una fiesta.\n\nNadie imaginaba que esa noche empezaría la historia que hoy vamos a contar."), T("Capítulo uno")},
        {"reparto", T("Reparto"), T("Los nombres aparecen uno tras otro"), C::Creditos, T("Mamá\nPapá\nAna\nLuis"), T("Con la participación de")},
        {"fin", T("Fin"), T("Cierre clásico con un brillo"), C::Cierre, T("Fin"), ""},
        {"gracias", T("Gracias"), T("Escrita a mano, con luz de noche"), C::Cierre, T("Gracias"), T("por acompañarnos")},
        {"polvo", T("Se vuelve polvo"), T("El título se lo lleva el viento"), C::Cierre, T("Hasta siempre"), ""},
    };
#undef T
    return lista;
}

namespace {

struct Armador {
    Titulo r;
    double ancho; // del lienzo, en alturas
    double talla; // en un lienzo angosto cabe menos texto por renglón
    double centro = 0; // los rótulos van abajo; las alturas se miden desde aquí
    qint64 desde, hasta;

    Capa &poner(Capa c, double tarda, double antes = 0)
    {
        c.id = nuevoId();
        c.desde = std::min(desde + desdeSegundos(tarda), std::max(desde, hasta - baseTiempo));
        if (antes > 0 && hasta - desdeSegundos(antes) > c.desde + baseTiempo)
            c.hasta = hasta - desdeSegundos(antes);
        r.capas.append(c);
        return r.capas.last();
    }
    Capa &letras(const QString &t, const char *fuente, double tam, QColor color, double x, double y, double tarda = 0)
    {
        Capa c;
        c.tipo = TipoCapa::Texto;
        c.texto.contenido = t;
        c.texto.fuente = QLatin1String(fuente);
        c.texto.tamano = tam * talla;
        c.texto.color = color;
        c.x = x;
        c.y = centro + y * talla;
        return poner(c, tarda);
    }
    // Achica un texto largo para que quepa en un renglón, y si aun así no cabe, aparta `otra` para que no se encimen.
    // Aquí no hay fuentes cargadas: el ancho es un cálculo a partir del promedio de cada una.
    void acomodar(Capa &c, Capa *otra, double minimo = 0.62) const
    {
        const auto &e = c.texto;
        const double letra = e.fuente == u"Anton" ? 0.45 : e.fuente == u"Caveat" ? 0.41 : e.fuente == u"Pacifico" ? 0.51 : 0.58;
        const double cabe = 0.9 * ancho - (e.anclado ? std::abs(-0.5 - c.x.inicial()) * ancho : 0);
        const auto largo = [&] {
            double r = 0;
            for (const QString &p : e.contenido.split(u'\n'))
                r = std::max(r, double(p.size()) * (letra + e.espaciado) * e.tamano);
            return r;
        };
        if (const double l = largo(); l > cabe)
            c.texto.tamano *= std::max(minimo, cabe / l);
        double renglones = 0;
        for (const QString &p : e.contenido.split(u'\n'))
            renglones += std::max(1.0, std::ceil(double(p.size()) * (letra + e.espaciado) * e.tamano / (0.9 * ancho) - 0.02));
        const double crece = (renglones - 1) * 0.62 * e.tamano;
        if (!otra)
            c.y = c.y.inicial() + crece; // la segunda línea crece hacia abajo
        else if (e.anclado)
            c.y = c.y.inicial() - crece;
        else if (otra != &c)
            otra->y = otra->y.inicial() + (otra->y.inicial() < c.y.inicial() ? -crece : crece);
    }
    static void entra(Capa &c, M m, PiezaTexto p, double dura, OrdenPiezas o = OrdenPiezas::Seguido)
    {
        c.animaTexto.entra = m;
        c.animaTexto.pieza = p;
        c.animaTexto.duraEntrada = desdeSegundos(dura);
        c.animaTexto.orden = o;
    }
    static void sale(Capa &c, M m, double dura)
    {
        c.animaTexto.sale = m;
        c.animaTexto.duraSalida = desdeSegundos(dura);
    }
    static void queda(Capa &c, Q q, double fuerza, double ritmo)
    {
        c.animaTexto.queda = q;
        c.animaTexto.fuerza = fuerza;
        c.animaTexto.ritmo = ritmo;
    }
    static void brilla(Capa &c, QColor color, double fuerza)
    {
        c.texto.resplandor = fuerza;
        c.texto.colorResplandor = color;
    }
    // Una franja; el lugar es su centro, en fracciones del lienzo, y el tamaño también.
    Capa &franja(QColor a, QColor b, double x, double y, double w, double h, M m, double tarda, double dura = 0.7)
    {
        Capa c;
        c.tipo = TipoCapa::Color;
        c.relleno = {a == b ? 0 : 1, a, b, 0};
        c.x = x;
        c.y = centro + y * talla;
        c.franja = QSizeF(w, h * talla);
        c.animaTexto.entra = m;
        c.animaTexto.sale = m;
        c.animaTexto.columnas = c.animaTexto.filas = 1;
        c.animaTexto.duraEntrada = c.animaTexto.duraSalida = desdeSegundos(dura);
        return poner(c, tarda);
    }
    void fondo(QColor a, QColor b, int tipo = 2)
    {
        Capa c;
        c.id = nuevoId();
        c.tipo = TipoCapa::Color;
        c.relleno = {tipo, a, b, 90};
        r.fondo.append(c);
    }
};

} // namespace

Titulo armarTitulo(const QString &id, const QString &linea1, const QString &linea2, QSize lienzo, qint64 desde, qint64 duracion)
{
    Armador h;
    h.ancho = double(lienzo.width()) / std::max(1, lienzo.height());
    h.talla = std::clamp(h.ancho / 1.55, 0.42, 1.0);
    h.desde = desde;
    h.hasta = duracion;
    const auto L = PiezaTexto::Letra;
    const auto P = PiezaTexto::Palabra;
    const auto R = PiezaTexto::Renglon;
    const bool dos = !linea2.trimmed().isEmpty();
    if (id.startsWith(u"rotulo"))
        h.centro = id == u"rotulo-cinta" ? 0.42 : h.ancho < 1 ? 0.3 : 0.33;
    const QColor negro("#050507"), blanco("#FFFFFF"), rosa("#D81E72"), amarillo("#FFC93C");
    const auto principal = [&] { h.r.principal = int(h.r.capas.size()) - 1; };

    if (id == u"estreno") {
        Capa &a = h.letras(linea1, "Playfair Display", 0.17, "#F6DFA0", 0, dos ? -0.04 : 0);
        a.texto.acabado = 2;
        a.texto.color2 = "#8A5A16";
        a.texto.espaciado = 0.04;
        h.entra(a, M::Cine, L, 2.4, OrdenPiezas::Centro);
        h.queda(a, Q::Brillo, 0.7, 0.28);
        h.sale(a, M::Aparecer, 0.8);
        h.brilla(a, "#C8862A", 0.12);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Figtree", 0.042, "#EBD9B0", 0, 0.12, 1.4);
            b.texto.espaciado = 0.28;
            b.texto.negrita = false;
            h.entra(b, M::Enfoque, L, 1.6, OrdenPiezas::Centro);
            h.queda(b, Q::Espaciar, 0.25, 0.5);
            h.sale(b, M::Aparecer, 0.6);
        }
        h.fondo("#2B1A0C", "#070402");
        h.r.segundos = 7;
    } else if (id == u"suspenso") {
        Capa &a = h.letras(linea1, "Figtree", 0.13, blanco, 0, dos ? -0.03 : 0);
        a.texto.espaciado = 0.45;
        a.texto.negrita = false;
        h.entra(a, M::Enfoque, L, 2.8, OrdenPiezas::Azar);
        h.queda(a, Q::Espaciar, 0.4, 0.5);
        h.sale(a, M::Humo, 1.4);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Figtree", 0.036, "#B9C4CC", 0, 0.12, 2);
            b.texto.espaciado = 0.2;
            b.texto.negrita = false;
            h.entra(b, M::Aparecer, R, 1.2);
            h.sale(b, M::Aparecer, 0.8);
        }
        h.fondo("#1A2A33", "#030608");
        h.r.segundos = 7;
    } else if (id == u"accion") {
        Capa &a = h.letras(linea1, "Anton", 0.24, "#F2F2F2", 0, dos ? -0.04 : 0);
        a.texto.negrita = false;
        a.texto.cursiva = true;
        a.texto.acabado = 2;
        a.texto.color2 = "#4B5563";
        a.texto.contorno = 0.018;
        a.texto.colorContorno = "#0B0B0E";
        h.entra(a, M::Estampar, P, 1.1);
        h.queda(a, Q::Brillo, 0.8, 0.45);
        h.sale(a, M::Rafaga, 0.5);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Anton", 0.07, blanco, 0, 0.17, 1);
            b.texto.negrita = false;
            b.texto.cursiva = true;
            b.texto.espaciado = 0.06;
            b.texto.sombra = false;
            b.texto.caja = "#E11D2E";
            h.entra(b, M::Rafaga, P, 0.6);
            h.sale(b, M::Rafaga, 0.4);
        }
        h.fondo("#3A1216", "#070708");
        h.r.segundos = 5;
    } else if (id == u"neon") {
        Capa &a = h.letras(linea1, "Pacifico", 0.24, "#FFE3F1", 0, dos ? -0.06 : 0);
        a.texto.negrita = false;
        a.texto.sombra = false;
        h.brilla(a, "#FF2E93", 0.75);
        h.entra(a, M::Neon, L, 1.8, OrdenPiezas::Azar);
        h.queda(a, Q::Neon, 0.35, 0.5);
        h.sale(a, M::Neon, 0.7);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Figtree", 0.075, "#DDFBFF", 0, 0.17, 1.3);
            b.texto.espaciado = 0.3;
            b.texto.sombra = false;
            h.brilla(b, "#22D3FF", 0.7);
            h.entra(b, M::Neon, P, 0.9);
            h.sale(b, M::Neon, 0.6);
        }
        h.fondo("#251043", "#07030F");
    } else if (id == u"incandescente") {
        Capa &a = h.letras(linea1, "Fraunces", 0.21, "#FFB347", 0, dos ? -0.03 : 0);
        a.texto.espaciado = 0.05;
        h.brilla(a, "#FF5A0A", 0.55);
        h.entra(a, M::Incandescente, L, 2);
        h.queda(a, Q::Fuego, 1, 0.5);
        h.sale(a, M::Polvo, 1.4);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Fraunces", 0.055, "#FFD9A0", 0, 0.14, 1.6);
            b.texto.espaciado = 0.14;
            b.texto.negrita = false;
            h.entra(b, M::Incandescente, L, 1.2);
            h.sale(b, M::Aparecer, 0.8);
        }
        h.fondo("#2A0D04", "#050202");
    } else if (id == u"retro") {
        h.franja("#00FF2E93", "#FF2E93", -0.25, dos ? 0.1 : 0.14, 0.5, 0.006, M::Acordeon, 0.6);
        h.franja("#FF2E93", "#00FF2E93", 0.25, dos ? 0.1 : 0.14, 0.5, 0.006, M::Acordeon, 0.6);
        Capa &a = h.letras(linea1, "Anton", 0.22, "#8BE9FF", 0, -0.05);
        a.texto.negrita = false;
        a.texto.acabado = 2;
        a.texto.color2 = "#5B21B6";
        a.texto.contorno = 0.012;
        a.texto.colorContorno = "#FFFFFF";
        a.texto.espaciado = 0.03;
        h.brilla(a, "#FF2E93", 0.4);
        h.entra(a, M::Lejos, R, 1.1);
        h.queda(a, Q::Brillo, 0.9, 0.4);
        h.sale(a, M::Lejos, 0.7);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Pacifico", 0.11, "#FF7AC0", 0, 0.17, 1);
            b.texto.negrita = false;
            b.giro = -5;
            h.brilla(b, "#FF2E93", 0.4);
            h.entra(b, M::Descubrir, R, 1);
            h.sale(b, M::Descubrir, 0.5);
        }
        h.fondo("#120638", "#3B0A4A", 1);
    } else if (id == u"galaxia") {
        Capa &a = h.letras(linea1, "Bricolage Grotesque", 0.17, blanco, 0, dos ? -0.03 : 0);
        a.texto.espaciado = 0.2;
        h.brilla(a, "#6AA8FF", 0.45);
        h.entra(a, M::Lejos, L, 2.2, OrdenPiezas::Centro);
        h.queda(a, Q::Acercar, 0.45, 0.5);
        h.sale(a, M::Destello, 0.9);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Bricolage Grotesque", 0.048, "#BFD8FF", 0, 0.13, 1.8);
            b.texto.negrita = false;
            b.texto.espaciado = 0.16;
            h.entra(b, M::Destello, L, 1.3);
            h.sale(b, M::Aparecer, 0.8);
        }
        h.fondo("#142250", "#02040D");
    } else if (id == u"terror") {
        Capa &a = h.letras(linea1, "Anton", 0.24, "#C4121A", 0, dos ? -0.04 : 0);
        a.texto.negrita = false;
        a.texto.espaciado = 0.05;
        h.entra(a, M::Tinta, L, 2.4, OrdenPiezas::Azar);
        h.queda(a, Q::Temblor, 0.35, 0.6);
        h.sale(a, M::Tinta, 1.2);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Caveat", 0.13, "#E9E2DA", 0, 0.18, 2);
            b.giro = -3;
            h.entra(b, M::Falla, L, 0.9);
            h.queda(b, Q::Falla, 0.5, 0.6);
            h.sale(b, M::Falla, 0.6);
        }
        h.fondo("#1C0A0B", "#020101");
        h.r.segundos = 7;
    } else if (id == u"documental") {
        const double x = h.ancho < 1 ? -0.4 : -0.36;
        h.franja(amarillo, amarillo, x, 0, 0.006 / std::min(1.0, h.ancho), 0.3, M::Persiana, 0, 0.7);
        Capa &a = h.letras(linea1, "Fraunces", 0.16, blanco, x + 0.02, dos ? -0.05 : 0, 0.45);
        a.texto.alineacion = 0;
        a.texto.anclado = true;
        h.entra(a, M::Asomar, L, 1.2);
        h.sale(a, M::Asomar, 0.8);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Figtree", 0.05, "#F1E7D6", x + 0.024, 0.09, 1);
            b.texto.alineacion = 0;
            b.texto.anclado = true;
            b.texto.negrita = false;
            h.entra(b, M::Descubrir, R, 1);
            h.sale(b, M::Aparecer, 0.6);
        }
        h.fondo("#23413C", "#0B1816");
    } else if (id == u"feria") {
        Capa &a = h.letras(linea1, "Pacifico", 0.19, amarillo, 0, dos ? 0.03 : 0);
        a.texto.negrita = false;
        a.texto.contorno = 0.05;
        a.texto.colorContorno = "#7A0F45";
        h.entra(a, M::Rebotar, L, 1.6);
        h.queda(a, Q::Saltos, 0.35, 0.4);
        h.sale(a, M::Caer, 0.9);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Bricolage Grotesque", 0.055, "#FFF6E5", 0, -0.18, 1);
            b.texto.espaciado = 0.06;
            b.texto.sombra = false;
            b.texto.caja = "#14B8A6";
            b.texto.esquinasCaja = 1;
            h.entra(b, M::Resorte, P, 0.9);
            h.sale(b, M::Aparecer, 0.6);
        }
        h.fondo("#E4337F", "#8E1253");
    } else if (id == u"rotulo-barra") {
        const double x = -0.44;
        Capa &a = h.letras(linea1, "Bricolage Grotesque", 0.075, blanco, x, -0.05);
        a.texto.alineacion = 0;
        a.texto.anclado = true;
        a.texto.sombra = false;
        a.texto.caja = rosa;
        h.entra(a, M::Asomar, P, 0.9);
        h.sale(a, M::Asomar, 0.7);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Figtree", 0.04, "#2A0B1D", x, 0.052, 0.35);
            b.texto.alineacion = 0;
            b.texto.anclado = true;
            b.texto.negrita = false;
            b.texto.sombra = false;
            b.texto.caja = "#FFF6E5";
            h.entra(b, M::Asomar, P, 0.9);
            h.sale(b, M::Asomar, 0.6);
        }
        h.fondo("#4A2A3C", "#1B0F17");
    } else if (id == u"rotulo-linea") {
        const double x = -0.43, w = h.ancho < 1 ? 0.6 : 0.34;
        Capa &l = h.franja(blanco, blanco, x + w / 2, 0.01, w, 0.006, M::Descubrir, 0, 0.6);
        l.silueta.sombra = 0;
        Capa &a = h.letras(linea1, "Playfair Display", 0.075, blanco, x - 0.01, -0.055, 0.4);
        a.texto.alineacion = 0;
        a.texto.anclado = true;
        h.entra(a, M::Asomar, R, 0.8);
        h.sale(a, M::Aparecer, 0.6);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Figtree", 0.036, "#F3EBDD", x - 0.005, 0.052, 0.7);
            b.texto.alineacion = 0;
            b.texto.anclado = true;
            b.texto.negrita = false;
            b.texto.espaciado = 0.08;
            h.entra(b, M::Aparecer, L, 0.9);
            h.sale(b, M::Aparecer, 0.6);
        }
        h.fondo("#2B4A5A", "#101D24");
    } else if (id == u"rotulo-noticia") {
        h.franja("#0F2A5F", "#1E4FA8", 0, 0.05, 1, 0.1, M::Descubrir, 0, 0.6);
        Capa &a = h.letras(linea1, "Anton", 0.06, blanco, -0.46, -0.045, 0.35);
        a.texto.negrita = false;
        a.texto.alineacion = 0;
        a.texto.anclado = true;
        a.texto.sombra = false;
        a.texto.caja = "#D31124";
        h.entra(a, M::Rafaga, R, 0.6);
        h.sale(a, M::Aparecer, 0.5);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Figtree", 0.045, blanco, -0.46, 0.05, 0.7);
            b.texto.alineacion = 0;
            b.texto.anclado = true;
            b.texto.sombra = false;
            h.entra(b, M::Descubrir, R, 1);
            h.sale(b, M::Aparecer, 0.5);
        }
        h.fondo("#33415A", "#0C1320");
    } else if (id == u"rotulo-lugar") {
        Capa k;
        k.tipo = TipoCapa::Texto;
        k.texto.icono = QStringLiteral("lugar");
        k.texto.tamano = 0.1 * h.talla;
        k.texto.color = amarillo;
        k.x = -0.42;
        k.y = h.centro;
        k.reglas = {{Regla::Flotar, 0.1, 0.4}};
        h.entra(k, M::Caer, R, 1);
        h.sale(k, M::Crecer, 0.5);
        h.poner(k, 0);
        const double x = -0.42 + 0.06 * h.talla / h.ancho;
        Capa &a = h.letras(linea1, "Caveat", 0.12, blanco, x, dos ? -0.03 : 0, 0.5);
        a.texto.alineacion = 0;
        a.texto.anclado = true;
        h.entra(a, M::Descubrir, R, 0.9);
        h.sale(a, M::Aparecer, 0.6);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Figtree", 0.036, "#FFF1CF", x + 0.008, 0.055, 1);
            b.texto.alineacion = 0;
            b.texto.anclado = true;
            h.entra(b, M::Subir, L, 0.8);
            h.sale(b, M::Aparecer, 0.6);
        }
        h.fondo("#1F6F78", "#0C2B33");
    } else if (id == u"rotulo-cinta") {
        h.franja("#E0141018", "#E0141018", 0, 0, 1, 0.1, M::Asomar, 0, 0.6);
        Capa &a = h.letras(QString(linea1).replace(u'\n', u' '), "Figtree", 0.05, amarillo, 0, 0);
        a.texto.corrido = true;
        a.texto.sombra = false;
        a.animaTexto.recorrido = Recorrido::Izquierda;
        principal();
        h.fondo("#3B3346", "#15121C");
        h.r.segundos = 10;
    } else if (id == u"cita") {
        Capa &m = h.letras(QStringLiteral("“"), "Playfair Display", 0.5, rosa, h.ancho < 1 ? -0.33 : -0.36, h.ancho < 1 ? -0.2 : -0.17);
        m.texto.sombra = false;
        h.entra(m, M::Crecer, R, 0.7);
        h.sale(m, M::Aparecer, 0.6);
        Capa &a = h.letras(linea1, "Playfair Display", 0.09, blanco, 0, dos ? -0.04 : 0, 0.4);
        a.texto.cursiva = true;
        h.entra(a, M::Enfoque, P, 2.2);
        h.sale(a, M::Aparecer, 0.8);
        principal();
        if (dos) {
            Capa &b = h.letras(QStringLiteral("— ") + linea2, "Figtree", 0.042, amarillo, 0, 0.17, 2);
            h.entra(b, M::Lateral, P, 0.8);
            h.sale(b, M::Aparecer, 0.6);
        }
        h.fondo("#43203A", "#170A14");
        h.r.segundos = 7;
    } else if (id == u"maquina") {
        Capa &a = h.letras(linea1, "Caveat", 0.13, "#FFF6E5", 0, 0);
        h.entra(a, M::Escribir, L, 2.6);
        h.sale(a, M::Aparecer, 0.8);
        principal();
        h.fondo("#3B2F2A", "#120E0C");
    } else if (id == u"romance") {
        Capa &a = h.letras(linea1, "Pacifico", 0.2, "#FFF1E6", 0, dos ? -0.04 : 0);
        a.texto.negrita = false;
        a.texto.acabado = 1;
        a.texto.color2 = "#FFB3C7";
        h.brilla(a, "#FF7A9C", 0.25);
        h.entra(a, M::Descubrir, R, 2);
        h.queda(a, Q::Brillo, 0.5, 0.25);
        h.sale(a, M::Humo, 1.5);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Playfair Display", 0.055, "#FFE1E8", 0, 0.16, 1.6);
            b.texto.cursiva = true;
            b.texto.negrita = false;
            h.entra(b, M::Aparecer, P, 1.4);
            h.sale(b, M::Humo, 1.2);
        }
        h.fondo("#7A2F4B", "#2A0E1A");
        h.r.segundos = 7;
    } else if (id == u"mensaje") {
        Capa &a = h.letras(linea1, "Bricolage Grotesque", 0.13, "#1B0B14", 0, 0);
        a.texto.sombra = false;
        a.texto.caja = amarillo;
        a.texto.esquinasCaja = 0.25;
        a.giro = -2;
        h.entra(a, M::Rebotar, P, 1.6);
        h.sale(a, M::Crecer, 0.6);
        principal();
        h.fondo("#D81E72", "#6B0E3A");
        h.r.segundos = 5;
    } else if (id == u"creditos") {
        Capa &a = h.letras(linea1, "Figtree", 0.06, blanco, 0, 0);
        a.texto.negrita = false;
        a.animaTexto.recorrido = Recorrido::Sube;
        principal();
        if (dos) {
            // El encabezado sube junto con lo demás, como parte del mismo texto.
            a.texto.contenido = linea2.toUpper() + QStringLiteral("\n\n") + linea1;
        }
        h.fondo("#0B0B0E", "#000000");
        h.r.segundos = std::clamp(7 + 0.8 * double(linea1.count(u'\n')), 8.0, 90.0);
    } else if (id == u"infinito") {
        Capa &a = h.letras(dos ? linea2 + QStringLiteral("\n\n") + linea1 : linea1, "Bricolage Grotesque", 0.1, amarillo, 0, 0);
        a.texto.sombra = false;
        a.animaTexto.recorrido = Recorrido::Infinito;
        principal();
        h.fondo("#0A0F24", "#010105");
        h.r.segundos = std::clamp(10 + double(linea1.size()) / 14, 12.0, 90.0);
    } else if (id == u"reparto") {
        const int renglones = int(linea1.count(u'\n')) + 1;
        const double tam = std::min(0.1, 0.62 / renglones);
        Capa &a = h.letras(linea1, "Playfair Display", tam, blanco, 0, dos ? 0.06 : 0, 0.8);
        h.entra(a, M::Enfoque, R, 0.8 * renglones + 0.6);
        h.sale(a, M::Aparecer, 0.8);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Figtree", 0.04, amarillo, 0, 0.06 - tam * renglones * 0.7 - 0.07);
            b.texto.espaciado = 0.12;
            b.texto.negrita = false;
            h.entra(b, M::Aparecer, L, 1);
            h.sale(b, M::Aparecer, 0.6);
        }
        h.fondo("#1C2230", "#05070B");
        h.r.segundos = std::clamp(4 + 0.9 * renglones, 6.0, 60.0);
    } else if (id == u"fin") {
        Capa &a = h.letras(linea1, "Playfair Display", 0.28, "#FFF3D6", 0, -0.02);
        a.texto.cursiva = true;
        h.entra(a, M::Cine, L, 2);
        h.queda(a, Q::Brillo, 0.7, 0.3);
        h.sale(a, M::Aparecer, 1.2);
        principal();
        h.franja("#00FFE2A0", "#FFE2A0", -0.11, 0.18, 0.22, 0.006, M::Acordeon, 1.2);
        h.franja("#FFE2A0", "#00FFE2A0", 0.11, 0.18, 0.22, 0.006, M::Acordeon, 1.2);
        h.fondo("#2A2420", "#050403");
    } else if (id == u"gracias") {
        Capa &a = h.letras(linea1, "Pacifico", 0.25, "#FFF6E5", 0, dos ? -0.05 : 0);
        a.texto.negrita = false;
        h.brilla(a, amarillo, 0.45);
        h.entra(a, M::Descubrir, R, 1.6);
        h.queda(a, Q::Reflector, 0.45, 0.35);
        h.sale(a, M::Destello, 0.9);
        principal();
        if (dos) {
            Capa &b = h.letras(linea2, "Bricolage Grotesque", 0.06, "#FFE3A8", 0, 0.17, 1.3);
            b.texto.negrita = false;
            h.entra(b, M::Ola, L, 1.2);
            h.sale(b, M::Aparecer, 0.7);
        }
        h.fondo("#3C1B52", "#0E0618");
    } else { // «polvo»
        Capa &a = h.letras(linea1, "Fraunces", 0.17, "#F7EFE6", 0, 0);
        h.entra(a, M::Enfoque, L, 1.6);
        h.sale(a, M::Polvo, 2.4);
        principal();
        h.fondo("#4B3A33", "#120D0B");
    }
    if (!id.startsWith(u"rotulo")) {
        Capa v;
        v.id = nuevoId();
        v.nombre = QCoreApplication::translate("Titulos", "Velo oscuro");
        v.tipo = TipoCapa::Color;
        v.relleno = {2, QColor(0, 0, 0, 150), QColor(0, 0, 0, 70), 0};
        v.desde = desde;
        v.animaTexto.columnas = v.animaTexto.filas = 1;
        v.animaTexto.entra = v.animaTexto.sale = M::Aparecer;
        v.animaTexto.duraEntrada = v.animaTexto.duraSalida = desdeSegundos(0.8);
        h.r.velo = {v};
    }
    Capa &a = h.r.capas[h.r.principal];
    if (a.animaTexto.recorrido == Recorrido::Ninguno && id != u"reparto") {
        Capa *otra = &a;
        for (Capa &c : h.r.capas)
            if (dos && &c != &a && c.tipo == TipoCapa::Texto && c.texto.contenido.contains(linea2))
                otra = &c;
        h.acomodar(a, otra, id == u"cita" ? 1.0 : id == u"maquina" || id == u"mensaje" ? 0.8 : 0.62);
        if (otra != &a)
            h.acomodar(*otra, nullptr);
    }
    return h.r;
}

} // namespace mf
