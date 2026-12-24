// SPDX-License-Identifier: GPL-3.0-or-later
#include "proyecto.h"

#include <QUrl>
#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QtMath>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mf {

namespace {

constexpr qint64 duracionMinima = baseTiempo / 10;

double finito(const QJsonValue &j, double omision)
{
    const double v = j.toDouble(omision);
    return std::isfinite(v) ? v : omision;
}

qint64 tiempo(const QJsonValue &j, qint64 omision, qint64 minimo = 0)
{
    return std::max(minimo, j.toInteger(omision));
}

template<typename E, size_t N>
QString nombreDe(E valor, const char *const (&nombres)[N])
{
    return QString::fromLatin1(nombres[size_t(valor)]);
}

template<typename E, size_t N>
std::optional<E> valorDe(const QString &nombre, const char *const (&nombres)[N])
{
    for (size_t i = 0; i < N; ++i)
        if (nombre == QLatin1String(nombres[i]))
            return E(i);
    return {};
}

constexpr const char *tiposMedio[] = {"imagen", "video", "audio"};
constexpr const char *tiposCapa[] = {"imagen", "video", "texto", "color", "grupo", "ajuste"};
constexpr const char *encajes[] = {"cubrir", "contener"};
constexpr const char *curvas[] = {"suave", "lineal", "entrada", "salida", "rebote", "elastica", "escalon"};
static_assert(std::size(curvas) == cuantasCurvas);
constexpr const char *fusiones[] = {"normal", "oscurecer", "multiplicar", "quemar", "aclarar", "pantalla", "sobreexponer",
                                    "sumar", "superponer", "luz-suave", "luz-fuerte", "diferencia", "exclusion", "restar",
                                    "tono", "saturacion", "color", "luminosidad"};
static_assert(std::size(fusiones) == cuantasFusiones);
constexpr const char *formas[] = {"rectangulo", "circulo", "elipse", "rombo", "hexagono", "estrella", "corazon", "flor"};
static_assert(std::size(formas) == cuantasFormas);
constexpr const char *acciones[] = {"ninguna", "siguiente", "anterior", "ir-a", "web", "pausa"};
static_assert(std::size(acciones) == cuantasAcciones);
constexpr const char *nombresRegla[] = {"flotar", "vaiven", "mecer", "latir", "girar", "temblar", "parpadear"};
static_assert(std::size(nombresRegla) == cuantasReglas);

// Los campos que casi siempre valen lo mismo solo se guardan cuando cambian.
void ponerSi(QJsonObject &o, const QString &clave, const QJsonValue &v, bool guardar)
{
    if (guardar)
        o[clave] = v;
    else
        o.remove(clave);
}

void ponerAnimable(QJsonObject &o, const QString &clave, const Animable &a, double omision = 0)
{
    ponerSi(o, clave, a.aJson(), a != Animable(omision));
}

QColor colorDe(const QJsonValue &v, QColor omision)
{
    const QColor c = QColor::fromString(v.toString());
    return c.isValid() ? c : omision;
}

double fraccion(const QJsonValue &v, double omision = 0) { return std::clamp(finito(v, omision), 0.0, 1.0); }

} // namespace

QString nuevoId()
{
    return QUuid::createUuid().toString(QUuid::Id128).left(12);
}

// ---------------------------------------------------------------- Animable

double suavizar(Curva c, double p)
{
    switch (c) {
    case Curva::Suave: return p * p * (3 - 2 * p);
    case Curva::Lineal: return p;
    case Curva::Entrada: return p * p * p;
    case Curva::Salida: return 1 - std::pow(1 - p, 3);
    case Curva::Rebote: {
        // Tres rebotes, cada uno la mitad de largo que el anterior.
        constexpr double n = 7.5625, d = 2.75;
        if (p < 1 / d) return n * p * p;
        if (p < 2 / d) { p -= 1.5 / d; return n * p * p + 0.75; }
        if (p < 2.5 / d) { p -= 2.25 / d; return n * p * p + 0.9375; }
        p -= 2.625 / d;
        return n * p * p + 0.984375;
    }
    case Curva::Elastica:
        return p <= 0 ? 0 : p >= 1 ? 1 : std::pow(2.0, -10 * p) * std::sin((p * 10 - 0.75) * 2 * M_PI / 3) + 1;
    case Curva::Escalon: return p < 1 ? 0 : 1;
    }
    return p;
}

void Animable::ponerEn(qint64 t, double v)
{
    for (qsizetype i = 0; i < m_claves.size(); ++i) {
        if (m_claves[i].t == t) {
            m_claves[i].v = v;
            return;
        }
        if (m_claves[i].t > t) {
            m_claves.insert(i, {t, v, i ? m_claves[i - 1].curva : Curva::Suave});
            return;
        }
    }
    m_claves.append({t, v});
}

void Animable::quitarEn(qint64 t)
{
    if (m_claves.size() > 1)
        m_claves.removeIf([t](const Clave &c) { return c.t == t; });
}

void Animable::moverClave(qint64 de, qint64 a)
{
    const Clave *c = claveEn(de);
    if (!c || de == a)
        return;
    Clave nueva = *c;
    nueva.t = a;
    m_claves.removeIf([&](const Clave &x) { return x.t == de || x.t == a; });
    m_claves.append(nueva);
    std::sort(m_claves.begin(), m_claves.end(), [](auto &x, auto &y) { return x.t < y.t; });
}

void Animable::curvaEn(qint64 t, Curva c)
{
    for (Clave &x : m_claves)
        if (x.t == t)
            x.curva = c;
}

const Clave *Animable::claveEn(qint64 t) const
{
    for (const Clave &c : m_claves)
        if (c.t == t)
            return &c;
    return nullptr;
}

bool Capa::animada() const
{
    bool r = false;
    cadaAnimable([&](const Animable &a) { r |= a.animado(); });
    return r;
}

QList<qint64> Capa::instantes() const
{
    QList<qint64> r;
    cadaAnimable([&](const Animable &a) {
        if (a.animado())
            for (const Clave &c : a.claves())
                r.append(c.t);
    });
    std::sort(r.begin(), r.end());
    r.erase(std::unique(r.begin(), r.end()), r.end());
    return r;
}

Animable::Animable(QList<Clave> claves) : m_claves(std::move(claves))
{
    if (m_claves.isEmpty())
        m_claves = {{0, 0}};
    std::stable_sort(m_claves.begin(), m_claves.end(), [](auto &a, auto &b) { return a.t < b.t; });
}

double Animable::en(qint64 t, bool curva) const
{
    if (t <= m_claves.first().t)
        return m_claves.first().v;
    for (qsizetype i = 1; i < m_claves.size(); ++i) {
        const Clave &a = m_claves[i - 1], &b = m_claves[i];
        if (t < b.t) {
            const double p = suavizar(a.curva, double(t - a.t) / double(b.t - a.t));
            if (!curva)
                return a.v + (b.v - a.v) * p;
            // Catmull-Rom: en cada clave, la dirección es la de la recta entre sus vecinas.
            const double antes = i > 1 ? m_claves[i - 2].v : a.v, despues = i + 1 < m_claves.size() ? m_claves[i + 1].v : b.v;
            const double sale = (b.v - antes) / 2, llega = (despues - a.v) / 2;
            const double p2 = p * p, p3 = p2 * p;
            return (2 * p3 - 3 * p2 + 1) * a.v + (p3 - 2 * p2 + p) * sale + (3 * p2 - 2 * p3) * b.v + (p3 - p2) * llega;
        }
    }
    return m_claves.last().v;
}

double Animable::integral(qint64 t) const
{
    if (!animado())
        return std::max(0.0, inicial()) * double(t);
    double suma = std::max(0.0, inicial()) * double(std::min(t, m_claves.first().t));
    for (qsizetype i = 1; i < m_claves.size() && t > m_claves[i - 1].t; ++i) {
        const Clave &a = m_claves[i - 1], &b = m_claves[i];
        const qint64 hasta = std::min(t, b.t);
        if (a.v == b.v) {
            suma += std::max(0.0, a.v) * double(hasta - a.t);
            continue;
        }
        // Punto medio en una rejilla fija: así el resultado avanza parejo de un cuadro al siguiente.
        constexpr int pasos = 64;
        const double largo = double(b.t - a.t), paso = largo / pasos;
        for (int k = 0; k < pasos; ++k) {
            const double cabe = std::min(paso, double(hasta - a.t) - k * paso);
            if (cabe <= 0)
                break;
            suma += cabe * std::max(0.0, a.v + (b.v - a.v) * suavizar(a.curva, (k + 0.5) / pasos));
        }
    }
    return suma + std::max(0.0, final()) * double(std::max<qint64>(0, t - m_claves.last().t));
}

qint64 Capa::duracionVideo(qint64 largo) const
{
    const double falta = double((salida > 0 ? std::min(salida, largo) : largo) - entrada) / velocidad;
    if (falta <= 0)
        return 0;
    if (!ritmo.animado() && ritmo.inicial() > 0)
        return qint64(falta / ritmo.inicial());
    // Si se queda congelado, dura lo que su diapositiva; el tope solo evita un número sin sentido.
    qint64 desde = 0, hasta = 24 * 3600 * baseTiempo;
    if (ritmo.integral(hasta) < falta)
        return hasta;
    while (hasta - desde > 1) {
        const qint64 m = (desde + hasta) / 2;
        (ritmo.integral(m) < falta ? desde : hasta) = m;
    }
    return hasta;
}

double Animable::maximo() const
{
    return std::max_element(m_claves.begin(), m_claves.end(), [](auto &a, auto &b) { return a.v < b.v; })->v;
}

void Animable::reescalar(qint64 antes, qint64 despues)
{
    if (antes <= 0)
        return;
    for (Clave &c : m_claves)
        c.t = qRound64(double(c.t) * despues / antes);
}

QJsonArray Animable::aJson() const
{
    QJsonArray r;
    for (const Clave &c : m_claves) {
        QJsonObject o{{"t", c.t}, {"v", c.v}};
        if (c.curva != Curva::Suave)
            o["curva"] = nombreDe(c.curva, curvas);
        r.append(o);
    }
    return r;
}

Animable Animable::deJson(const QJsonValue &j, double omision)
{
    QList<Clave> claves;
    for (const QJsonValue &v : j.toArray())
        claves.append({v["t"].toInteger(), finito(v["v"], omision), valorDe<Curva>(v["curva"].toString(), curvas).value_or(Curva::Suave)});
    return claves.isEmpty() ? Animable(omision) : Animable(claves);
}

// ---------------------------------------------------------------- Diapositiva

void Diapositiva::cambiarDuracion(qint64 nueva)
{
    nueva = std::max(duracionMinima, nueva);
    for (Capa &c : capas) {
        c.cadaAnimable([&](Animable &a) { a.reescalar(duracion, nueva); });
        for (qint64 *q : {&c.desde, &c.hasta})
            *q = qint64(double(*q) * double(nueva) / double(duracion));
    }
    duracion = nueva;
}

const Capa *Diapositiva::capa(const QString &id) const
{
    if (!id.isEmpty())
        for (const Capa &c : capas)
            if (c.id == id)
                return &c;
    return nullptr;
}

QList<const Capa *> Diapositiva::grupos(const Capa &c) const
{
    QList<const Capa *> r;
    for (const Capa *g = capa(c.grupo); g && g != &c && !r.contains(g); g = capa(g->grupo))
        r.append(g);
    return r;
}

bool Diapositiva::cabeEn(const Capa &c, const QString &grupo) const
{
    const Capa *g = capa(grupo);
    if (!g)
        return grupo.isEmpty();
    if (g->id == c.id)
        return false;
    const auto lejanos = grupos(*g);
    return std::none_of(lejanos.begin(), lejanos.end(), [&](const Capa *x) { return x->id == c.id; });
}

double Diapositiva::opacidad(const Capa &c, qint64 t) const
{
    auto una = [&](const Capa &k) {
        if (t < k.desde || (k.hasta > k.desde && t >= k.hasta))
            return 0.0;
        return std::clamp(k.opacidad.en(t), 0.0, 1.0) * estadoDeReglas(k.reglas, t).opacidad;
    };
    double o = una(c);
    for (const Capa *g : grupos(c))
        o *= una(*g);
    return o;
}

double Diapositiva::escalaMaxima(const Capa &c) const
{
    double e = c.escala.maximo();
    for (const Capa *g : grupos(c))
        e *= g->escala.maximo();
    return e;
}

bool Diapositiva::visible(const Capa &c) const
{
    const auto g = grupos(c);
    return c.visible && std::all_of(g.begin(), g.end(), [](const Capa *x) { return x->visible; });
}

bool Diapositiva::esMascara(const Capa &c) const
{
    return std::any_of(capas.begin(), capas.end(), [&](const Capa &x) { return x.mascara == c.id && x.id != c.id; });
}

// ---------------------------------------------------------------- Proyecto

Proyecto Proyecto::nuevo()
{
    Proyecto p;
    p.id = nuevoId();
    return p;
}

const Medio *Proyecto::medio(const QString &id) const
{
    for (const Medio &m : medios)
        if (m.id == id)
            return &m;
    return nullptr;
}

Medio *Proyecto::medio(const QString &id)
{
    for (Medio &m : medios)
        if (m.id == id)
            return &m;
    return nullptr;
}

qint64 Proyecto::solape(int i) const
{
    if (i <= 0 || i >= diapositivas.size() || diapositivas[i].transicion.tipo == u"corte")
        return 0;
    return std::min({diapositivas[i].transicion.duracion, diapositivas[i].duracion / 2,
                     diapositivas[i - 1].duracion / 2});
}

QList<qint64> Proyecto::inicios() const
{
    QList<qint64> r;
    r.reserve(diapositivas.size());
    qint64 t = 0;
    for (int i = 0; i < diapositivas.size(); ++i) {
        t -= solape(i);
        r.append(t);
        t += diapositivas[i].duracion;
    }
    return r;
}

qint64 Proyecto::inicio(int i) const
{
    qint64 t = 0;
    for (int k = 0; k < i; ++k)
        t += diapositivas[k].duracion - solape(k + 1);
    return t;
}

qint64 Proyecto::duracion() const
{
    qint64 t = 0;
    for (int i = 0; i < diapositivas.size(); ++i)
        t += diapositivas[i].duracion - solape(i);
    return t;
}

qint64 Proyecto::duracion(const PistaAudio &a) const
{
    const Medio *m = medio(a.medio);
    const qint64 queda = std::max<qint64>(0, duracion() - a.inicio);
    if (!m)
        return 0;
    const qint64 largo = (a.salida > 0 ? std::min(a.salida, m->duracion) : m->duracion) - a.entrada;
    return largo <= 0 ? 0 : a.repetir ? queda : std::min(queda, largo);
}

Instante Proyecto::en(qint64 t) const
{
    Instante r;
    if (diapositivas.isEmpty())
        return r;
    t = std::clamp<qint64>(t, 0, duracion() - 1);
    qint64 ini = 0;
    for (int i = 0; i < diapositivas.size(); ++i) {
        const qint64 fin = ini + diapositivas[i].duracion;
        const qint64 cruce = solape(i + 1);
        if (t < fin - cruce) {
            r.a = i;
            r.ta = t - ini;
            return r;
        }
        if (t < fin) {
            r.a = i;
            r.ta = t - ini;
            r.b = i + 1;
            r.tb = t - (fin - cruce);
            r.avance = double(r.tb) / double(cruce);
            return r;
        }
        ini = fin - cruce;
    }
    return r;
}

qint64 Proyecto::totalCuadros() const
{
    // Redondeo hacia arriba: el último cuadro puede quedar incompleto.
    const qint64 paso = baseTiempo * cuadrosDen;
    return (duracion() * cuadrosNum + paso - 1) / paso;
}

qint64 Proyecto::tiempoDeCuadro(qint64 n) const
{
    return n * baseTiempo * cuadrosDen / cuadrosNum;
}

bool Proyecto::ajustarDuracion(qint64 objetivo)
{
    if (diapositivas.isEmpty() || objetivo < duracionMinima * diapositivas.size())
        return false;
    // Las transiciones se acortan al reducir las diapositivas, así que se corrige en varias pasadas.
    for (int intento = 0; intento < 60; ++intento) {
        const qint64 falta = objetivo - duracion();
        if (falta == 0)
            return true;
        qint64 suma = 0;
        for (const Diapositiva &d : diapositivas)
            suma += d.duracion;
        qint64 restante = falta;
        for (int i = 0; i < diapositivas.size(); ++i) {
            Diapositiva &d = diapositivas[i];
            const qint64 parte = i + 1 == diapositivas.size() ? restante : falta * d.duracion / suma;
            restante -= parte;
            d.cambiarDuracion(d.duracion + parte);
        }
    }
    return std::abs(objetivo - duracion()) <= baseTiempo / 100;
}

QString textoResuelto(const Proyecto &p, const Diapositiva &d, const QString &texto)
{
    if (!texto.contains(u'{'))
        return texto;
    const Medio *m = nullptr;
    for (const Capa &c : d.capas)
        if (!m && (c.tipo == TipoCapa::Imagen || c.tipo == TipoCapa::Video))
            m = p.medio(c.medio);
    const QLocale es(QLocale::Spanish, QLocale::Mexico);
    const auto suya = std::find_if(p.diapositivas.begin(), p.diapositivas.end(), [&](const Diapositiva &x) { return x.id == d.id; });
    const std::pair<QStringList, QString> campos[] = {
        {{"{archivo}"}, m ? QFileInfo(m->ruta).completeBaseName() : QString()},
        {{"{fecha}"}, m ? es.toString(m->fecha.date(), QStringLiteral("d 'de' MMMM 'de' yyyy")) : QString()},
        {{"{hora}"}, m ? es.toString(m->fecha.time(), QStringLiteral("H:mm")) : QString()},
        {{"{número}", "{numero}"}, QString::number(suya - p.diapositivas.begin() + 1)},
        {{"{total}"}, QString::number(p.diapositivas.size())},
    };
    // Se avanza sobre el original: así, un archivo que se llame «{total}» se queda como está.
    QString r;
    for (qsizetype i = 0; i < texto.size();) {
        bool hallado = false;
        for (const auto &[nombres, valor] : campos)
            for (const QString &n : nombres)
                if (!hallado && QStringView(texto).mid(i).startsWith(n, Qt::CaseInsensitive)) {
                    r += valor;
                    i += n.size();
                    hallado = true;
                }
        if (!hallado)
            r += texto[i++];
    }
    return r;
}

int Proyecto::alRitmo(const QList<qint64> &golpes, int cada)
{
    // El cambio se nota a la mitad de la transición.
    auto cambio = [&](const QList<qint64> &ini, int i) { return ini[i] + solape(i) / 2; };
    QList<qint64> metas;
    const QList<qint64> antes = inicios();
    qint64 previa = 0;
    qsizetype golpe = -1;
    int logrados = 0;
    for (int i = 1; i < diapositivas.size(); ++i) {
        const qint64 minima = previa + 2 * duracionMinima;
        qint64 meta = std::max(minima, cambio(antes, i));
        qsizetype g = 0;
        if (cada > 0) {
            g = golpe < 0 ? cada : golpe + cada;
            // La primera foto cuenta desde el principio del pase, no desde el primer golpe.
            if (golpe < 0 && golpes.size() > 1 && golpes[0] > (golpes[1] - golpes[0]) / 2)
                --g;
            while (g < golpes.size() && golpes[g] < minima)
                ++g;
        } else {
            g = std::lower_bound(golpes.begin(), golpes.end(), meta) - golpes.begin();
            if (g > 0 && golpes[g - 1] >= minima && (g == golpes.size() || meta - golpes[g - 1] < golpes[g] - meta))
                --g;
            // Después del último golpe ya no hay música que seguir.
            if (g < golpes.size() && golpes[g] - meta > 2 * baseTiempo)
                g = golpes.size();
        }
        if (g < golpes.size()) {
            meta = golpes[g];
            golpe = g;
            ++logrados;
        } else if (!metas.isEmpty()) {
            // Sin más golpes, cada foto conserva lo que duraba.
            meta = std::max(minima, metas.last() + cambio(antes, i) - cambio(antes, i - 1));
        }
        metas.append(meta);
        previa = meta;
    }
    // Las transiciones se acortan con sus vecinas, así que se corrige en varias pasadas.
    for (int intento = 0; intento < 30; ++intento) {
        qint64 error = 0;
        for (int i = 1; i < diapositivas.size(); ++i) {
            const qint64 falta = metas[i - 1] - cambio(inicios(), i);
            error = std::max(error, std::abs(falta));
            diapositivas[i - 1].cambiarDuracion(diapositivas[i - 1].duracion + falta);
        }
        if (error < baseTiempo / 1000)
            break;
    }
    return logrados;
}

// ---------------------------------------------------------------- JSON
//
// Cada estructura parte de los campos que se leyeron, para conservar los que esta versión no conoce.

static QJsonObject aJson(const Medio &m, const QString &carpeta)
{
    QJsonObject o = m.extra;
    o["id"] = m.id;
    o["tipo"] = nombreDe(m.tipo, tiposMedio);
    QString ruta = m.ruta;
    if (!carpeta.isEmpty() && !ruta.isEmpty()) {
        const QString relativa = QDir(carpeta).relativeFilePath(ruta);
        if (!QDir::isAbsolutePath(relativa) && !relativa.startsWith(u"../../../"))
            ruta = relativa;
    }
    o["ruta"] = ruta;
    o["huella"] = m.huella;
    o["bytes"] = m.bytes;
    o["ancho"] = m.tamano.width();
    o["alto"] = m.tamano.height();
    o["duracion"] = m.duracion;
    o["tieneAudio"] = m.tieneAudio;
    if (m.fecha.isValid())
        o["fecha"] = m.fecha.toString(Qt::ISODate);
    return o;
}

static QJsonObject aJson(const Capa &c)
{
    QJsonObject o = c.extra;
    o["id"] = c.id;
    o["nombre"] = c.nombre;
    o["tipo"] = nombreDe(c.tipo, tiposCapa);
    o["visible"] = c.visible;
    o["encaje"] = nombreDe(c.encaje, encajes);
    QJsonObject an = o["animacion"].toObject();
    an["x"] = c.x.aJson();
    an["y"] = c.y.aJson();
    an["escala"] = c.escala.aJson();
    an["giro"] = c.giro.aJson();
    an["opacidad"] = c.opacidad.aJson();
    ponerAnimable(an, "inclinaX", c.inclinaX);
    ponerAnimable(an, "inclinaY", c.inclinaY);
    ponerAnimable(an, "sesgoX", c.sesgoX);
    ponerAnimable(an, "sesgoY", c.sesgoY);
    ponerAnimable(an, "brillo", c.ajustes.brillo);
    ponerAnimable(an, "contraste", c.ajustes.contraste);
    ponerAnimable(an, "saturacion", c.ajustes.saturacion);
    ponerAnimable(an, "temperatura", c.ajustes.temperatura);
    ponerAnimable(an, "tinte", c.ajustes.tinte);
    ponerAnimable(an, "desenfoque", c.ajustes.desenfoque);
    ponerAnimable(an, "vineta", c.ajustes.vineta);
    ponerAnimable(an, "enfoque", c.ajustes.enfoque);
    ponerAnimable(an, "rojo", c.ajustes.rojo);
    ponerAnimable(an, "verde", c.ajustes.verde);
    ponerAnimable(an, "azul", c.ajustes.azul);
    ponerAnimable(an, "separacion", c.ajustes.separacion);
    ponerAnimable(an, "mapa", c.ajustes.mapa);
    ponerAnimable(an, "ritmo", c.ritmo, 1);
    ponerAnimable(an, "desplaza", c.desplaza, 0.3);
    o["animacion"] = an;
    ponerSi(o, "mapaOscuro", c.ajustes.mapaOscuro.name(), c.ajustes.mapaOscuro != Ajustes().mapaOscuro);
    ponerSi(o, "mapaClaro", c.ajustes.mapaClaro.name(), c.ajustes.mapaClaro != Ajustes().mapaClaro);
    QJsonArray reglas;
    for (const Modificador &m : c.reglas)
        reglas.append(QJsonObject{{"regla", nombreDe(m.regla, nombresRegla)}, {"fuerza", m.fuerza}, {"ritmo", m.ritmo}});
    ponerSi(o, "reglas", reglas, !reglas.isEmpty());
    ponerSi(o, "accion", QJsonObject{{"tipo", nombreDe(c.accion.tipo, acciones)}, {"destino", c.accion.destino}}, c.accion.tipo != TipoAccion::Ninguna);
    ponerSi(o, "trayectoriaCurva", true, c.trayectoriaCurva);
    ponerSi(o, "fusion", nombreDe(c.fusion, fusiones), c.fusion != Fusion::Normal);
    ponerSi(o, "grupo", c.grupo, !c.grupo.isEmpty());
    ponerSi(o, "mascara", c.mascara, !c.mascara.isEmpty());
    ponerSi(o, "mascaraLuz", true, c.mascaraLuz);
    ponerSi(o, "mascaraInvertida", true, c.mascaraInvertida);
    ponerSi(o, "mascaraDesplaza", true, c.mascaraDesplaza);
    ponerSi(o, "mezclarCuadros", true, c.mezclarCuadros);
    QJsonObject s = o["silueta"].toObject();
    s["forma"] = nombreDe(c.silueta.forma, formas);
    s["esquinas"] = c.silueta.esquinas;
    s["suavizado"] = c.silueta.suavizado;
    s["borde"] = c.silueta.borde;
    s["colorBorde"] = c.silueta.colorBorde.name(QColor::HexArgb);
    s["sombra"] = c.silueta.sombra;
    s["tamanoSombra"] = c.silueta.tamanoSombra;
    ponerSi(o, "silueta", s, c.silueta != Silueta());
    if (c.tipo == TipoCapa::Color) {
        QJsonObject r = o["relleno"].toObject();
        r["tipo"] = c.relleno.tipo;
        r["color1"] = c.relleno.color1.name(QColor::HexArgb);
        r["color2"] = c.relleno.color2.name(QColor::HexArgb);
        r["angulo"] = c.relleno.angulo;
        o["relleno"] = r;
        ponerSi(o, "franja", QJsonArray{c.franja.width(), c.franja.height()}, c.franja != QSizeF(1, 1));
    }
    o["recorte"] = QJsonArray{c.recorte.x(), c.recorte.y(), c.recorte.width(), c.recorte.height()};
    if (c.tipo == TipoCapa::Texto) {
        QJsonObject t = o["texto"].toObject();
        t["contenido"] = c.texto.contenido;
        ponerSi(t, "icono", c.texto.icono, !c.texto.icono.isEmpty());
        t["fuente"] = c.texto.fuente;
        t["tamano"] = c.texto.tamano;
        t["color"] = c.texto.color.name(QColor::HexArgb);
        t["alineacion"] = c.texto.alineacion;
        t["negrita"] = c.texto.negrita;
        t["cursiva"] = c.texto.cursiva;
        t["sombra"] = c.texto.sombra;
        const EstiloTexto &e = c.texto, base;
        ponerSi(t, "acabado", e.acabado, e.acabado != 0);
        ponerSi(t, "color2", e.color2.name(QColor::HexArgb), e.color2 != base.color2);
        ponerSi(t, "contorno", e.contorno, e.contorno != 0);
        ponerSi(t, "colorContorno", e.colorContorno.name(QColor::HexArgb), e.colorContorno != base.colorContorno);
        ponerSi(t, "espaciado", e.espaciado, e.espaciado != 0);
        ponerSi(t, "resplandor", e.resplandor, e.resplandor != 0);
        ponerSi(t, "colorResplandor", e.colorResplandor.name(QColor::HexArgb), e.colorResplandor != base.colorResplandor);
        ponerSi(t, "caja", e.caja.name(QColor::HexArgb), e.caja.alpha() > 0);
        ponerSi(t, "esquinasCaja", e.esquinasCaja, e.esquinasCaja != 0);
        ponerSi(t, "anclado", true, e.anclado);
        ponerSi(t, "corrido", true, e.corrido);
        o["texto"] = t;
    } else if (c.tipo == TipoCapa::Imagen || c.tipo == TipoCapa::Video) {
        o["medio"] = c.medio;
    }
    if (c.tipo == TipoCapa::Video) {
        o["entrada"] = c.entrada;
        o["salida"] = c.salida;
        o["volumen"] = c.volumen;
        o["silencio"] = c.silencio;
    }
    ponerSi(o, "desde", c.desde, c.desde > 0);
    ponerSi(o, "hasta", c.hasta, c.hasta > 0);
    ponerSi(o, "velocidad", c.velocidad, c.velocidad != 1);
    if (c.animaTexto.activa())
        o["animaTexto"] = QJsonObject{{"entra", int(c.animaTexto.entra)}, {"sale", int(c.animaTexto.sale)},
                                      {"pieza", int(c.animaTexto.pieza)}, {"columnas", c.animaTexto.columnas}, {"filas", c.animaTexto.filas},
                                      {"orden", int(c.animaTexto.orden)}, {"duraEntrada", c.animaTexto.duraEntrada},
                                      {"duraSalida", c.animaTexto.duraSalida},
                                      {"queda", int(c.animaTexto.queda)}, {"fuerza", c.animaTexto.fuerza}, {"ritmo", c.animaTexto.ritmo},
                                      {"recorrido", int(c.animaTexto.recorrido)}};
    else
        o.remove("animaTexto");
    if (c.clave.activa)
        o["claveColor"] = QJsonObject{{"color", c.clave.color.name()}, {"alcance", c.clave.alcance}, {"suavidad", c.clave.suavidad}};
    else
        o.remove("claveColor");
    return o;
}

QSet<QString> Proyecto::mediosEnUso() const
{
    QSet<QString> r{marca.medio};
    for (const Diapositiva &d : diapositivas)
        for (const Capa &c : d.capas)
            r.insert(c.medio);
    for (const PistaAudio &a : audio)
        r.insert(a.medio);
    return r;
}

Diapositiva Proyecto::capaDeMarca() const
{
    Diapositiva d;
    const Medio *m = medio(marca.medio);
    if (!m || m->tamano.isEmpty())
        return d;
    Capa c;
    c.tipo = m->tipo == TipoMedio::Video ? TipoCapa::Video : TipoCapa::Imagen;
    c.medio = m->id;
    c.encaje = Encaje::Contener;
    const QSizeF cabe = QSizeF(m->tamano).scaled(lienzo, Qt::KeepAspectRatio);
    // Una marca muy alta tampoco pasa de la mitad del alto.
    const double e = std::min(marca.tamano * lienzo.width() / cabe.width(), 0.5 * lienzo.height() / cabe.height());
    const double margenPx = marca.margen * std::min(lienzo.width(), lienzo.height());
    c.escala.fijar(e);
    c.x.fijar((marca.lugar % 3 - 1) * (0.5 - (cabe.width() * e / 2 + margenPx) / lienzo.width()));
    c.y.fijar((marca.lugar / 3 - 1) * (0.5 - (cabe.height() * e / 2 + margenPx) / lienzo.height()));
    c.opacidad.fijar(marca.opacidad);
    d.capas.append(c);
    return d;
}

qint64 Proyecto::momentoDe(int i) const
{
    const qint64 a = inicio(i) + solape(i);
    const qint64 b = inicio(i) + diapositivas[i].duracion - (i + 1 < diapositivas.size() ? solape(i + 1) : 0);
    return (a + b) / 2;
}

QJsonObject Proyecto::aJson(const QString &carpeta) const
{
    QJsonObject o = extra;
    o["formato"] = formato;
    o["id"] = id;
    o["baseTiempo"] = baseTiempo;
    QJsonObject l = o["lienzo"].toObject();
    l["ancho"] = lienzo.width();
    l["alto"] = lienzo.height();
    l["cuadros"] = QJsonArray{cuadrosNum, cuadrosDen};
    ponerSi(l, "gamaAmplia", true, gamaAmplia);
    o["lienzo"] = l;

    QJsonArray jm;
    for (const Medio &m : medios)
        jm.append(mf::aJson(m, carpeta));
    o["medios"] = jm;

    QJsonArray jd;
    for (const Diapositiva &d : diapositivas) {
        QJsonObject x = d.extra;
        x["id"] = d.id;
        x["nombre"] = d.nombre;
        x["duracion"] = d.duracion;
        x["fondo"] = d.fondo.name();
        QJsonObject t = d.transicion.extra;
        t["tipo"] = d.transicion.tipo;
        t["duracion"] = d.transicion.duracion;
        ponerSi(t, "propia", d.transicion.propia ? d.transicion.propia->aJson() : QJsonObject(), d.transicion.propia.has_value());
        x["transicion"] = t;
        ponerSi(x, "espera", true, d.espera);
        QJsonArray jc;
        for (const Capa &c : d.capas)
            jc.append(mf::aJson(c));
        x["capas"] = jc;
        jd.append(x);
    }
    o["diapositivas"] = jd;

    QJsonArray ja;
    for (const PistaAudio &a : audio) {
        QJsonObject x = a.extra;
        x["id"] = a.id;
        x["medio"] = a.medio;
        x["inicio"] = a.inicio;
        x["entrada"] = a.entrada;
        x["volumen"] = a.volumen;
        ponerSi(x, "salida", a.salida, a.salida > 0);
        ponerAnimable(x, "curva", a.curva, 1);
        ponerSi(x, "atenuar", a.atenuar, a.atenuar > 0);
        ponerSi(x, "voz", true, a.voz);
        ponerSi(x, "silencio", true, a.silencio);
        x["subida"] = a.subida;
        x["bajada"] = a.bajada;
        x["repetir"] = a.repetir;
        ja.append(x);
    }
    o["audio"] = ja;
    if (marca.medio.isEmpty()) {
        o.remove("marca");
    } else {
        QJsonObject x = marca.extra;
        x["medio"] = marca.medio;
        x["lugar"] = marca.lugar;
        x["tamano"] = marca.tamano;
        x["margen"] = marca.margen;
        x["opacidad"] = marca.opacidad;
        o["marca"] = x;
    }
    return o;
}

std::optional<Proyecto> Proyecto::deJson(const QJsonObject &j, const QString &carpeta, QString *error)
{
    auto falla = [&](const QString &m) -> std::optional<Proyecto> {
        if (error)
            *error = m;
        return {};
    };
    if (!j["formato"].isDouble() || !j["diapositivas"].isArray())
        return falla(QCoreApplication::translate("Proyecto", "El archivo no es un proyecto de Maneja-Fotos-MX."));
    if (j["baseTiempo"].toInteger() != baseTiempo)
        return falla(QCoreApplication::translate("Proyecto", "El proyecto usa una base de tiempo desconocida."));

    Proyecto p;
    p.extra = j;
    p.formato = j["formato"].toInt();
    p.id = j["id"].toString(nuevoId());
    const QJsonObject l = j["lienzo"].toObject();
    p.lienzo = {l["ancho"].toInt(1920), l["alto"].toInt(1080)};
    p.gamaAmplia = l["gamaAmplia"].toBool();
    p.cuadrosNum = l["cuadros"][0].toInt(30);
    p.cuadrosDen = l["cuadros"][1].toInt(1);
    if (p.lienzo.width() < 2 || p.lienzo.height() < 2 || p.cuadrosNum < 1 || p.cuadrosDen < 1)
        return falla(QCoreApplication::translate("Proyecto", "El tamaño del lienzo no es válido."));

    for (const QJsonValue &v : j["medios"].toArray()) {
        Medio m;
        m.extra = v.toObject();
        m.id = v["id"].toString();
        m.tipo = valorDe<TipoMedio>(v["tipo"].toString(), tiposMedio).value_or(TipoMedio::Imagen);
        m.ruta = v["ruta"].toString();
        if (!m.ruta.isEmpty() && QDir::isRelativePath(m.ruta) && !carpeta.isEmpty())
            m.ruta = QDir::cleanPath(QDir(carpeta).absoluteFilePath(m.ruta));
        m.huella = v["huella"].toString();
        m.bytes = v["bytes"].toInteger();
        m.fecha = QDateTime::fromString(v["fecha"].toString(), Qt::ISODate);
        m.tamano = {v["ancho"].toInt(), v["alto"].toInt()};
        m.duracion = tiempo(v["duracion"], 0);
        m.tieneAudio = v["tieneAudio"].toBool();
        p.medios.append(m);
    }

    for (const QJsonValue &v : j["diapositivas"].toArray()) {
        Diapositiva d;
        d.extra = v.toObject();
        d.id = v["id"].toString(nuevoId());
        d.nombre = v["nombre"].toString();
        d.duracion = tiempo(v["duracion"], 5 * baseTiempo, duracionMinima);
        d.fondo = QColor::fromString(v["fondo"].toString(QStringLiteral("#000000")));
        if (!d.fondo.isValid())
            d.fondo = Qt::black;
        d.espera = v["espera"].toBool();
        d.transicion.extra = v["transicion"].toObject();
        d.transicion.tipo = v["transicion"]["tipo"].toString(QStringLiteral("fundido"));
        if (v["transicion"]["propia"].isObject())
            d.transicion.propia = TransicionPropia::deJson(v["transicion"]["propia"]);
        d.transicion.duracion = tiempo(v["transicion"]["duracion"], baseTiempo);
        for (const QJsonValue &w : v["capas"].toArray()) {
            // Una capa de un tipo futuro no se puede dibujar, pero tampoco debe romper el resto.
            const auto tipo = valorDe<TipoCapa>(w["tipo"].toString(), tiposCapa);
            if (!tipo)
                continue;
            Capa c;
            c.extra = w.toObject();
            c.tipo = *tipo;
            c.id = w["id"].toString(nuevoId());
            c.nombre = w["nombre"].toString();
            c.medio = w["medio"].toString();
            c.visible = w["visible"].toBool(true);
            c.encaje = valorDe<Encaje>(w["encaje"].toString(), encajes).value_or(Encaje::Cubrir);
            const QJsonValue an = w["animacion"];
            c.x = Animable::deJson(an["x"], 0);
            c.y = Animable::deJson(an["y"], 0);
            c.escala = Animable::deJson(an["escala"], 1);
            c.giro = Animable::deJson(an["giro"], 0);
            c.opacidad = Animable::deJson(an["opacidad"], 1);
            c.inclinaX = Animable::deJson(an["inclinaX"], 0);
            c.inclinaY = Animable::deJson(an["inclinaY"], 0);
            c.sesgoX = Animable::deJson(an["sesgoX"], 0);
            c.sesgoY = Animable::deJson(an["sesgoY"], 0);
            c.ajustes.brillo = Animable::deJson(an["brillo"], 0);
            c.ajustes.contraste = Animable::deJson(an["contraste"], 0);
            c.ajustes.saturacion = Animable::deJson(an["saturacion"], 0);
            c.ajustes.temperatura = Animable::deJson(an["temperatura"], 0);
            c.ajustes.tinte = Animable::deJson(an["tinte"], 0);
            c.ajustes.desenfoque = Animable::deJson(an["desenfoque"], 0);
            c.ajustes.vineta = Animable::deJson(an["vineta"], 0);
            c.ajustes.enfoque = Animable::deJson(an["enfoque"], 0);
            c.ajustes.rojo = Animable::deJson(an["rojo"], 0);
            c.ajustes.verde = Animable::deJson(an["verde"], 0);
            c.ajustes.azul = Animable::deJson(an["azul"], 0);
            c.ajustes.separacion = Animable::deJson(an["separacion"], 0);
            c.ajustes.mapa = Animable::deJson(an["mapa"], 0);
            c.ajustes.mapaOscuro = colorDe(w["mapaOscuro"], c.ajustes.mapaOscuro);
            c.ajustes.mapaClaro = colorDe(w["mapaClaro"], c.ajustes.mapaClaro);
            c.ritmo = Animable::deJson(an["ritmo"], 1);
            c.desplaza = Animable::deJson(an["desplaza"], 0.3);
            for (const QJsonValue g : w["reglas"].toArray())
                if (const auto regla = valorDe<Regla>(g["regla"].toString(), nombresRegla); regla && c.reglas.size() < 8)
                    c.reglas.append({*regla, fraccion(g["fuerza"], 0.3), std::clamp(finito(g["ritmo"], 0.5), 0.01, 10.0)});
            c.fusion = valorDe<Fusion>(w["fusion"].toString(), fusiones).value_or(Fusion::Normal);
            c.accion.tipo = valorDe<TipoAccion>(w["accion"]["tipo"].toString(), acciones).value_or(TipoAccion::Ninguna);
            c.accion.destino = w["accion"]["destino"].toString();
            c.trayectoriaCurva = w["trayectoriaCurva"].toBool();
            c.grupo = w["grupo"].toString();
            c.mascara = w["mascara"].toString();
            c.mascaraLuz = w["mascaraLuz"].toBool();
            c.mascaraInvertida = w["mascaraInvertida"].toBool();
            c.mascaraDesplaza = w["mascaraDesplaza"].toBool();
            c.mezclarCuadros = w["mezclarCuadros"].toBool();
            const QJsonValue s = w["silueta"];
            c.silueta.forma = valorDe<Forma>(s["forma"].toString(), formas).value_or(Forma::Rectangulo);
            c.silueta.esquinas = fraccion(s["esquinas"]);
            c.silueta.suavizado = fraccion(s["suavizado"]);
            c.silueta.borde = fraccion(s["borde"]);
            c.silueta.colorBorde = colorDe(s["colorBorde"], c.silueta.colorBorde);
            c.silueta.sombra = fraccion(s["sombra"]);
            c.silueta.tamanoSombra = fraccion(s["tamanoSombra"], c.silueta.tamanoSombra);
            if (const QJsonValue k = w["claveColor"]; k.isObject()) {
                c.clave.activa = true;
                c.clave.color = colorDe(k["color"], c.clave.color);
                c.clave.alcance = fraccion(k["alcance"], c.clave.alcance);
                c.clave.suavidad = fraccion(k["suavidad"], c.clave.suavidad);
            }
            const QJsonValue re = w["relleno"];
            c.relleno.tipo = std::clamp(re["tipo"].toInt(), 0, 2);
            c.relleno.color1 = colorDe(re["color1"], c.relleno.color1);
            c.relleno.color2 = colorDe(re["color2"], c.relleno.color2);
            c.relleno.angulo = finito(re["angulo"], c.relleno.angulo);
            if (const QJsonArray f = w["franja"].toArray(); f.size() == 2)
                c.franja = {std::clamp(finito(f[0], 1), 0.001, 1.0), std::clamp(finito(f[1], 1), 0.001, 1.0)};
            const QJsonArray r = w["recorte"].toArray();
            if (r.size() == 4) {
                const QRectF q = QRectF(finito(r[0], 0), finito(r[1], 0), finito(r[2], 1), finito(r[3], 1))
                                     .intersected(QRectF(0, 0, 1, 1));
                if (q.width() > 0.001 && q.height() > 0.001)
                    c.recorte = q;
            }
            const QJsonValue t = w["texto"];
            c.texto.contenido = t["contenido"].toString();
            c.texto.icono = t["icono"].toString();
            c.texto.fuente = t["fuente"].toString(c.texto.fuente);
            c.texto.tamano = std::clamp(finito(t["tamano"], 0.1), 0.005, 2.0);
            if (const QColor color = QColor::fromString(t["color"].toString()); color.isValid())
                c.texto.color = color;
            c.texto.alineacion = std::clamp(t["alineacion"].toInt(1), 0, 2);
            c.texto.negrita = t["negrita"].toBool(true);
            c.texto.cursiva = t["cursiva"].toBool();
            c.texto.sombra = t["sombra"].toBool(true);
            c.texto.acabado = std::clamp(t["acabado"].toInt(), 0, 3);
            c.texto.color2 = colorDe(t["color2"], c.texto.color2);
            c.texto.contorno = std::clamp(finito(t["contorno"], 0), 0.0, 0.2);
            c.texto.colorContorno = colorDe(t["colorContorno"], c.texto.colorContorno);
            c.texto.espaciado = std::clamp(finito(t["espaciado"], 0), -0.1, 1.0);
            c.texto.resplandor = std::clamp(finito(t["resplandor"], 0), 0.0, 1.0);
            c.texto.colorResplandor = colorDe(t["colorResplandor"], c.texto.colorResplandor);
            c.texto.caja = colorDe(t["caja"], c.texto.caja);
            c.texto.esquinasCaja = std::clamp(finito(t["esquinasCaja"], 0), 0.0, 1.0);
            c.texto.anclado = t["anclado"].toBool();
            c.texto.corrido = t["corrido"].toBool();
            c.desde = std::max<qint64>(0, tiempo(w["desde"], 0));
            c.hasta = std::max<qint64>(0, tiempo(w["hasta"], 0));
            const QJsonValue at = w["animaTexto"];
            c.animaTexto.entra = MovimientoTexto(std::clamp(at["entra"].toInt(), 0, cuantosMovimientosTexto - 1));
            c.animaTexto.sale = MovimientoTexto(std::clamp(at["sale"].toInt(), 0, cuantosMovimientosTexto - 1));
            c.animaTexto.pieza = PiezaTexto(std::clamp(at["pieza"].toInt(), 0, 2));
            c.animaTexto.columnas = std::clamp(at["columnas"].toInt(c.animaTexto.columnas), 1, maximoCortes);
            c.animaTexto.filas = std::clamp(at["filas"].toInt(c.animaTexto.filas), 1, maximoCortes);
            c.animaTexto.orden = OrdenPiezas(std::clamp(at["orden"].toInt(), 0, cuantosOrdenes - 1));
            c.animaTexto.duraEntrada = tiempo(at["duraEntrada"], c.animaTexto.duraEntrada);
            c.animaTexto.duraSalida = tiempo(at["duraSalida"], c.animaTexto.duraSalida);
            c.animaTexto.queda = Permanencia(std::clamp(at["queda"].toInt(), 0, cuantasPermanencias - 1));
            c.animaTexto.fuerza = std::clamp(finito(at["fuerza"], c.animaTexto.fuerza), 0.0, 1.0);
            c.animaTexto.ritmo = std::clamp(finito(at["ritmo"], c.animaTexto.ritmo), 0.02, 4.0);
            c.animaTexto.recorrido = Recorrido(std::clamp(at["recorrido"].toInt(), 0, cuantosRecorridos - 1));
            c.entrada = tiempo(w["entrada"], 0);
            c.salida = tiempo(w["salida"], 0);
            c.volumen = std::clamp(finito(w["volumen"], 1), 0.0, 4.0);
            c.velocidad = std::clamp(finito(w["velocidad"], 1), velocidadMinima, velocidadMaxima);
            c.silencio = w["silencio"].toBool();
            d.capas.append(c);
        }
        p.diapositivas.append(d);
    }

    for (const QJsonValue &v : j["audio"].toArray()) {
        PistaAudio a;
        a.extra = v.toObject();
        a.id = v["id"].toString(nuevoId());
        a.medio = v["medio"].toString();
        a.inicio = tiempo(v["inicio"], 0);
        a.entrada = tiempo(v["entrada"], 0);
        a.volumen = std::clamp(finito(v["volumen"], 1), 0.0, 4.0);
        a.salida = tiempo(v["salida"], 0);
        a.curva = Animable::deJson(v["curva"], 1);
        a.atenuar = fraccion(v["atenuar"]);
        a.voz = v["voz"].toBool();
        a.silencio = v["silencio"].toBool();
        a.subida = tiempo(v["subida"], baseTiempo);
        a.bajada = tiempo(v["bajada"], 3 * baseTiempo);
        a.repetir = v["repetir"].toBool();
        p.audio.append(a);
    }
    if (const QJsonValue v = j["marca"]; v.isObject()) {
        p.marca.extra = v.toObject();
        p.marca.medio = v["medio"].toString();
        p.marca.lugar = std::clamp(v["lugar"].toInt(8), 0, 8);
        p.marca.tamano = std::clamp(finito(v["tamano"], 0.15), 0.01, 1.0);
        p.marca.margen = std::clamp(finito(v["margen"], 0.03), 0.0, 0.5);
        p.marca.opacidad = std::clamp(finito(v["opacidad"], 0.7), 0.0, 1.0);
    }
    return p;
}

// ---------------------------------------------------------------- Texto animado

QList<QRectF> cuadricula(int columnas, int filas)
{
    QList<QRectF> r;
    for (int f = 0; f < filas; ++f)
        for (int c = 0; c < columnas; ++c)
            r.append(QRectF(double(c) / columnas, double(f) / filas, 1.0 / columnas, 1.0 / filas));
    return r;
}

QList<double> turnosDePiezas(OrdenPiezas orden, const QList<QRectF> &zonas)
{
    const qsizetype n = zonas.size();
    QList<double> r(n, 0);
    if (n < 2)
        return r;
    double mayor = 0;
    for (qsizetype i = 0; i < n; ++i) {
        const QPointF c = zonas[i].center();
        switch (orden) {
        case OrdenPiezas::Seguido: r[i] = double(i); break;
        case OrdenPiezas::Reves: r[i] = double(n - 1 - i); break;
        case OrdenPiezas::Azar: r[i] = double(i); break;
        case OrdenPiezas::Centro: r[i] = std::hypot(c.x() - 0.5, c.y() - 0.5); break;
        case OrdenPiezas::Diagonal: r[i] = c.x() + c.y(); break;
        }
    }
    if (orden == OrdenPiezas::Azar) {
        // Un azar fijo: la exportación debe verse igual que la vista previa.
        quint32 s = 2463534242u;
        for (qsizetype i = n - 1; i > 0; --i) {
            s ^= s << 13; s ^= s >> 17; s ^= s << 5;
            std::swap(r[i], r[s % quint32(i + 1)]);
        }
    }
    const double menor = *std::min_element(r.begin(), r.end());
    mayor = *std::max_element(r.begin(), r.end()) - menor;
    for (double &v : r)
        v = mayor > 1e-9 ? (v - menor) / mayor : 0;
    return r;
}

EstadoRegla estadoDeReglas(const QList<Modificador> &reglas, qint64 t)
{
    EstadoRegla r;
    const double s = aSegundos(t);
    for (const Modificador &m : reglas) {
        const double fase = s * m.ritmo * 2 * std::numbers::pi, onda = std::sin(fase), f = m.fuerza;
        switch (m.regla) {
        case Regla::Flotar: r.y -= 0.12 * f * onda; break;
        case Regla::Vaiven: r.x += 0.2 * f * onda; break;
        case Regla::Mecer: r.giro += 25 * f * onda; break;
        case Regla::Latir: r.escala *= 1 + 0.4 * f * std::pow(0.5 + 0.5 * onda, 3); break;
        case Regla::Girar: r.giro += 360 * s * m.ritmo * f; break;
        case Regla::Temblar:
            // Ondas que nunca coinciden: parece azar, pero cada instante siempre da lo mismo.
            r.x += 0.02 * f * (std::sin(fase * 7.3) + std::sin(fase * 11.9 + 1.7)) / 2;
            r.y += 0.02 * f * (std::sin(fase * 8.7 + 0.6) + std::sin(fase * 13.1 + 2.9)) / 2;
            r.giro += 1.5 * f * std::sin(fase * 9.7 + 4.1);
            break;
        case Regla::Parpadear: r.opacidad *= 1 - f * (0.5 - 0.5 * std::cos(fase)); break;
        }
    }
    return r;
}

// ---------------------------------------------------------------- Geometría


Capa *fotoDe(Diapositiva &d)
{
    for (Capa &c : d.capas)
        if (c.tipo == TipoCapa::Imagen && !c.extra.contains(senaAdorno))
            return &c;
    return nullptr;
}

QString direccionSegura(const QString &d)
{
    const QString t = d.trimmed();
    if (t.isEmpty())
        return {};
    const QUrl u(t.contains(u':') ? t : QStringLiteral("https://") + t, QUrl::TolerantMode);
    const QString e = u.scheme().toLower();
    if (!u.isValid() || !(((e == u"https" || e == u"http") && !u.host().isEmpty()) || e == u"mailto"))
        return {};
    return u.toString(QUrl::FullyEncoded);
}

// ---------------------------------------------------------------- Transiciones propias

QJsonObject TransicionPropia::aJson() const
{
    auto viaje = [](const Viaje &v) { return QJsonObject{{"x", v.x}, {"y", v.y}, {"escala", v.escala}, {"giro", v.giro}}; };
    return {{"nombre", nombre}, {"cortina", int(cortina)}, {"angulo", angulo}, {"suavidad", suavidad}, {"repetir", repetir},
            {"entra", viaje(entra)}, {"sale", viaje(sale)}};
}

TransicionPropia TransicionPropia::deJson(const QJsonValue &j)
{
    auto viaje = [](const QJsonValue &v) {
        return Viaje{std::clamp(finito(v["x"], 0), -2.0, 2.0), std::clamp(finito(v["y"], 0), -2.0, 2.0),
                     std::clamp(finito(v["escala"], 1), 0.0, 8.0), std::clamp(finito(v["giro"], 0), -720.0, 720.0)};
    };
    TransicionPropia t;
    t.nombre = j["nombre"].toString();
    t.cortina = Cortina(std::clamp(j["cortina"].toInt(int(t.cortina)), 0, cuantasCortinas - 1));
    t.angulo = std::clamp(finito(j["angulo"], 0), -360.0, 360.0);
    t.suavidad = fraccion(j["suavidad"], t.suavidad);
    t.repetir = std::clamp(j["repetir"].toInt(1), 1, 20);
    t.entra = viaje(j["entra"]);
    t.sale = viaje(j["sale"]);
    return t;
}

// ---------------------------------------------------------------- Temas

const Capa *principalDe(const Diapositiva &d)
{
    for (const Capa &c : d.capas)
        if ((c.tipo == TipoCapa::Imagen || c.tipo == TipoCapa::Video) && !c.extra.contains(senaAdorno) && !c.extra.contains(senaTema))
            return &c;
    return nullptr;
}

Proyecto comoTema(const Proyecto &p)
{
    static const QString sena = QStringLiteral("foto-del-pase");
    Proyecto r = p;
    for (Diapositiva &d : r.diapositivas) {
        const Capa *foto = principalDe(d);
        if (!foto)
            continue;
        d.nombre.clear();
        // Los adornos que repiten la foto, como un fondo desenfocado, también esperan la nueva.
        const QString medio = foto->medio, id = foto->id;
        for (Capa &c : d.capas) {
            if (c.medio != medio)
                continue;
            c.medio = sena;
            if (c.id == id)
                c.nombre.clear();
        }
    }
    const QSet<QString> usados = r.mediosEnUso();
    r.medios.removeIf([&](const Medio &m) { return !usados.contains(m.id); });
    return r;
}

// Una copia de la diapositiva del tema, con identificadores nuevos y señas de que viene de ahí.
static Diapositiva copiaDeTema(const Diapositiva &d, const QHash<QString, QString> &medios)
{
    Diapositiva r = d;
    r.id = nuevoId();
    QHash<QString, QString> ids;
    for (const Capa &c : d.capas)
        ids[c.id] = nuevoId();
    for (Capa &c : r.capas) {
        c.id = ids[c.id];
        c.grupo = ids.value(c.grupo);
        c.mascara = ids.value(c.mascara);
        c.medio = medios.value(c.medio, c.medio);
        c.extra[senaTema] = true;
    }
    return r;
}

// Agrega al pase los medios que el tema usa como adorno, marca o música, y dice cómo se llaman ahí.
static QHash<QString, QString> traerMedios(Proyecto &r, const Proyecto &tema)
{
    const Proyecto limpio = comoTema(tema);
    QHash<QString, QString> medios;
    for (const Medio &m : limpio.medios) {
        const auto igual = std::find_if(r.medios.cbegin(), r.medios.cend(), [&](const Medio &o) { return o.ruta == m.ruta && o.huella == m.huella; });
        if (igual != r.medios.cend()) {
            medios[m.id] = igual->id;
            continue;
        }
        Medio copia = m;
        copia.id = nuevoId();
        medios[m.id] = copia.id;
        r.medios.append(copia);
    }
    return medios;
}

static void quitarSobrantes(Proyecto &r, const Proyecto &antes)
{
    const QSet<QString> usados = r.mediosEnUso();
    r.medios.removeIf([&](const Medio &m) { return !usados.contains(m.id) && !antes.medio(m.id); });
}

// La diapositiva de la persona, con el diseño de `modelo`. Ambas deben tener una foto o un video.
static Diapositiva vestida(Diapositiva d, const Diapositiva &modelo, const QHash<QString, QString> &medios, qint64 dura)
{
    const Capa *suya = principalDe(d);
    const Capa foto = *suya;
    const auto lugar = principalDe(modelo) - modelo.capas.constData();
    const QString medioModelo = modelo.capas[lugar].medio;
    Diapositiva nueva = copiaDeTema(modelo, medios);
    nueva.cambiarDuracion(dura);
    d.cambiarDuracion(dura);
    nueva.id = d.id;
    nueva.nombre = d.nombre;
    nueva.extra = d.extra;
    const QString idCopia = nueva.capas[lugar].id;
    for (qsizetype i = 0; i < nueva.capas.size(); ++i) {
        Capa &c = nueva.capas[i];
        if (c.mascara == idCopia)
            c.mascara = foto.id;
        if (modelo.capas[i].medio != medioModelo || (c.tipo != TipoCapa::Imagen && c.tipo != TipoCapa::Video))
            continue;
        c.medio = foto.medio;
        c.tipo = foto.tipo;
        c.entrada = foto.entrada;
        c.salida = foto.salida;
        c.velocidad = foto.velocidad;
        c.ritmo = foto.ritmo;
        c.mezclarCuadros = foto.mezclarCuadros;
        c.volumen = foto.volumen;
        c.silencio = i != lugar || foto.silencio;
    }
    Capa &principal = nueva.capas[lugar];
    principal.id = foto.id;
    principal.nombre = foto.nombre;
    principal.recorte = foto.recorte;
    principal.extra = foto.extra;
    // Las capas que puso la persona quedan al frente.
    for (const Capa &c : std::as_const(d.capas))
        if (c.id != foto.id && !c.extra.contains(senaTema) && !c.extra.contains(senaAdorno))
            nueva.capas.append(c);
    return nueva;
}

Proyecto vestir(const Proyecto &p, const Proyecto &tema)
{
    Proyecto r = p;
    r.diapositivas.removeIf([](const Diapositiva &d) { return d.extra.contains(senaTema); });
    QList<const Diapositiva *> antes, con, despues;
    for (const Diapositiva &d : tema.diapositivas) {
        if (principalDe(d)) {
            con.append(&d);
            despues.clear();
        } else {
            (con.isEmpty() ? antes : despues).append(&d);
        }
    }
    const QHash<QString, QString> medios = traerMedios(r, tema);
    int n = 0;
    for (Diapositiva &d : r.diapositivas) {
        const Capa *suya = principalDe(d);
        if (!suya || con.isEmpty())
            continue;
        const Diapositiva &modelo = *con[n++ % con.size()];
        // Un video conserva su duración para que no se corte.
        d = vestida(d, modelo, medios, suya->tipo == TipoCapa::Video ? d.duracion : modelo.duracion);
    }
    auto suelta = [&](const Diapositiva &d) {
        Diapositiva x = copiaDeTema(d, medios);
        x.extra[senaTema] = true;
        return x;
    };
    for (qsizetype i = antes.size(); i-- > 0;)
        r.diapositivas.prepend(suelta(*antes[i]));
    for (const Diapositiva *d : std::as_const(despues))
        r.diapositivas.append(suelta(*d));
    if (!tema.marca.medio.isEmpty()) {
        r.marca = tema.marca;
        r.marca.medio = medios.value(tema.marca.medio);
    }
    if (r.audio.isEmpty()) {
        for (PistaAudio a : tema.audio) {
            a.id = nuevoId();
            a.medio = medios.value(a.medio, a.medio);
            r.audio.append(a);
        }
    }
    quitarSobrantes(r, p);
    return r;
}

Proyecto ponerEstilo(const Proyecto &p, const Proyecto &tema, int cual)
{
    const auto modelo = std::find_if(tema.diapositivas.cbegin(), tema.diapositivas.cend(), [](const Diapositiva &d) { return principalDe(d); });
    if (modelo == tema.diapositivas.cend())
        return p;
    Proyecto r = p;
    const QHash<QString, QString> medios = traerMedios(r, tema);
    for (int i = 0; i < r.diapositivas.size(); ++i) {
        Diapositiva &d = r.diapositivas[i];
        if ((cual >= 0 && i != cual) || !principalDe(d))
            continue;
        const Transicion t = d.transicion;
        d = vestida(d, *modelo, medios, d.duracion);
        d.transicion = t;
    }
    quitarSobrantes(r, p);
    return r;
}

bool darEstilo(Diapositiva &d, EstiloFoto e)
{
    if (!fotoDe(d))
        return false;
    d.capas.removeIf([](const Capa &c) { return c.extra.contains(senaAdorno); });
    Capa &foto = *fotoDe(d);
    const auto lugar = &foto - d.capas.constData();
    const bool llena = e == EstiloFoto::Sencilla || e == EstiloFoto::Cine;
    foto.encaje = llena ? Encaje::Cubrir : Encaje::Contener;
    foto.silueta = {};
    for (Animable *a : {&foto.x, &foto.y, &foto.giro})
        *a = 0.0;

    auto adorno = [](Capa c, const QString &nombre) {
        c.id = nuevoId();
        c.nombre = nombre;
        c.extra[senaAdorno] = true;
        return c;
    };
    // La misma foto, borrosa y oscura, llena el espacio que deja la de adelante.
    auto detras = [&] {
        Capa f;
        f.medio = foto.medio;
        f.recorte = foto.recorte;
        f.escala.animar(1.1, 1.25, d.duracion);
        f.ajustes.desenfoque = 0.7;
        f.ajustes.brillo = -0.2;
        return adorno(f, QStringLiteral("Fondo"));
    };
    QList<Capa> atras, adelante;
    double escala = 1;
    switch (e) {
    case EstiloFoto::Sencilla:
        break;
    case EstiloFoto::FondoSuave:
        atras = {detras()};
        escala = 0.88;
        foto.silueta.sombra = 0.5;
        break;
    case EstiloFoto::Marco:
        escala = 0.8;
        foto.silueta.borde = 0.018;
        foto.silueta.sombra = 0.4;
        break;
    case EstiloFoto::Instantanea:
        atras = {detras()};
        escala = 0.72;
        foto.silueta.borde = 0.035;
        foto.silueta.colorBorde = QColor(0xFF, 0xFD, 0xF8);
        foto.silueta.sombra = 0.6;
        foto.giro.animar(-5, -2, d.duracion);
        break;
    case EstiloFoto::Circulo:
        atras = {detras()};
        escala = 0.8;
        foto.silueta.forma = Forma::Circulo;
        foto.silueta.borde = 0.012;
        foto.silueta.sombra = 0.4;
        break;
    case EstiloFoto::Cine:
        for (double y : {-0.89, 0.89}) {
            Capa franja;
            franja.tipo = TipoCapa::Color;
            franja.relleno.color1 = Qt::black;
            franja.y = y;
            adelante.append(adorno(franja, QStringLiteral("Franja")));
        }
        break;
    }
    foto.escala.animar(escala, escala * 1.06, d.duracion);
    for (qsizetype i = 0; i < adelante.size(); ++i)
        d.capas.insert(lugar + 1 + i, adelante[i]);
    for (const Capa &c : atras)
        d.capas.prepend(c);
    return true;
}

QSizeF tamanoBase(const Capa &capa, QSizeF natural, QSizeF lienzo)
{
    if (capa.tipo == TipoCapa::Texto)
        return natural; // el texto ya se mide en píxeles del lienzo
    if (capa.tipo == TipoCapa::Color)
        return {lienzo.width() * capa.franja.width(), lienzo.height() * capa.franja.height()};
    if (capa.tipo == TipoCapa::Grupo || capa.tipo == TipoCapa::Ajuste)
        return lienzo;
    const QSizeF visible(natural.width() * capa.recorte.width(), natural.height() * capa.recorte.height());
    if (visible.isEmpty())
        return lienzo;
    return visible.scaled(lienzo, capa.encaje == Encaje::Cubrir ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
}

// Lleva píxeles medidos desde el centro de la capa a píxeles medidos desde el centro del lienzo.
static QTransform movimiento(const Capa &c, qint64 t, QSizeF lienzo)
{
    QTransform m;
    const QPointF lugar = c.posicion(t);
    const EstadoRegla regla = estadoDeReglas(c.reglas, t);
    m.translate(lienzo.width() * lugar.x() + lienzo.height() * regla.x, lienzo.height() * (lugar.y() + regla.y));
    m.rotate(c.giro.en(t) + regla.giro);
    const double e = c.escala.en(t) * regla.escala;
    m.scale(e, e);
    const double ix = std::clamp(c.inclinaX.en(t), -85.0, 85.0), iy = std::clamp(c.inclinaY.en(t), -85.0, 85.0);
    if (ix != 0 || iy != 0)
        m = enPerspectiva(ix, iy, 1.6 * std::max(lienzo.width(), lienzo.height())) * m;
    const double sx = std::clamp(c.sesgoX.en(t), -80.0, 80.0), sy = std::clamp(c.sesgoY.en(t), -80.0, 80.0);
    if (sx != 0 || sy != 0)
        m.shear(std::tan(qDegreesToRadians(sx)), std::tan(qDegreesToRadians(sy)));
    return m;
}

QTransform transformar(const Diapositiva &d, const Capa &capa, qint64 t, QSizeF natural, QSizeF lienzo)
{
    const QSizeF base = tamanoBase(capa, natural, lienzo);
    QTransform m = QTransform::fromTranslate(-0.5, -0.5) * QTransform::fromScale(base.width(), base.height());
    if (capa.tipo == TipoCapa::Texto && capa.texto.anclado)
        m = m * QTransform::fromTranslate((1 - capa.texto.alineacion) * base.width() / 2, 0);
    if (capa.animaTexto.recorrido != Recorrido::Ninguno) {
        const double largo = double(std::max<qint64>(1, capa.termina(d.duracion) - capa.desde)), e = capa.escala.en(t);
        // La escala va antes, para que un título más grande recorra más. El lugar sigue siendo el que eligió la persona.
        m = m * QTransform::fromScale(e, e) * recorridoDeTitulo(capa.animaTexto.recorrido, std::clamp(double(t - capa.desde) / largo, 0.0, 1.0), base * e, lienzo)
            * QTransform::fromScale(1 / e, 1 / e);
    }
    m = m * movimiento(capa, t, lienzo);
    for (const Capa *g : d.grupos(capa))
        m = m * movimiento(*g, t, lienzo);
    return m * QTransform::fromTranslate(lienzo.width() / 2, lienzo.height() / 2);
}

} // namespace mf
