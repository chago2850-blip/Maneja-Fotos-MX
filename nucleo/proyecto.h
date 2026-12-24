// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QRectF>
#include <QSet>
#include <QSize>
#include <QString>
#include <QTransform>

#include <optional>

namespace mf {

// Todos los tiempos del proyecto son enteros sobre esta base (partes por segundo).
constexpr qint64 baseTiempo = 90000;
constexpr int versionFormato = 1;

inline double aSegundos(qint64 t) { return double(t) / baseTiempo; }
inline qint64 desdeSegundos(double s) { return qRound64(s * baseTiempo); }

// Cómo se pasa de una clave a la siguiente.
enum class Curva { Suave, Lineal, Entrada, Salida, Rebote, Elastica, Escalon };
constexpr int cuantasCurvas = 7;
double suavizar(Curva c, double p);

struct Clave {
    qint64 t = 0; // relativo al inicio de la diapositiva
    double v = 0;
    Curva curva = Curva::Suave;
    bool operator==(const Clave &) const = default;
};

// Valor que puede cambiar con el tiempo. Siempre tiene al menos una clave.
class Animable {
public:
    Animable(double v = 0) : m_claves{{0, v}} {}
    explicit Animable(QList<Clave> claves);

    // Con `curva`, pasa por las claves doblando con suavidad, sin esquinas.
    double en(qint64 t, bool curva = false) const;
    // Área bajo la curva desde cero, en unidades de tiempo; los valores negativos cuentan como cero.
    double integral(qint64 t) const;
    double maximo() const;
    bool animado() const { return m_claves.size() > 1; }
    const QList<Clave> &claves() const { return m_claves; }

    double inicial() const { return m_claves.first().v; }
    double final() const { return m_claves.last().v; }
    void fijar(double v) { m_claves = {{0, v}}; }
    void ponerEn(qint64 t, double v); // cambia la clave de ese instante o crea una
    void quitarEn(qint64 t);          // la última que queda no se quita
    void moverClave(qint64 de, qint64 a);
    void curvaEn(qint64 t, Curva c);
    const Clave *claveEn(qint64 t) const;
    void animar(double de, double a, qint64 duracion) { m_claves = {{0, de}, {duracion, a}}; }
    void reescalar(qint64 antes, qint64 despues);

    QJsonArray aJson() const;
    static Animable deJson(const QJsonValue &j, double omision);
    bool operator==(const Animable &) const = default;

private:
    QList<Clave> m_claves;
};

enum class TipoMedio { Imagen, Video, Audio };

struct Medio {
    QString id;
    TipoMedio tipo = TipoMedio::Imagen;
    QString ruta; // absoluta en memoria; relativa en el archivo cuando es posible
    QString huella;
    qint64 bytes = 0;
    QSize tamano;
    qint64 duracion = 0;
    bool tieneAudio = false;
    QDateTime fecha; // cuándo se tomó, según la cámara o, si no lo dice, el archivo
    QJsonObject extra;
    bool operator==(const Medio &) const = default;
};

enum class TipoCapa { Imagen, Video, Texto, Color, Grupo, Ajuste }; // Ajuste cambia todo lo que tiene detrás
enum class Encaje { Cubrir, Contener };

struct EstiloTexto {
    QString contenido;
    QString icono; // si no está vacío, se dibuja este icono en vez del texto
    QString fuente = QStringLiteral("Bricolage Grotesque");
    double tamano = 0.1; // fracción de la altura del lienzo
    QColor color = Qt::white;
    int alineacion = 1; // 0 izquierda, 1 centro, 2 derecha
    bool negrita = true;
    bool cursiva = false;
    bool sombra = true;
    int acabado = 0; // 0 liso, 1 degradado, 2 metálico, 3 solo el contorno
    QColor color2{0xFF, 0xC9, 0x3C}; // del degradado y del metal
    // En fracciones del tamaño de la letra.
    double contorno = 0, espaciado = 0;
    QColor colorContorno = Qt::black;
    double resplandor = 0; // de 0 a 1
    QColor colorResplandor{0xFF, 0x3D, 0x9A};
    QColor caja{0, 0, 0, 0}; // recuadro detrás del título; transparente, no hay
    double esquinasCaja = 0; // de 0 a 1
    bool anclado = false; // su lugar es la orilla en que está alineado, y no el centro: crece hacia el otro lado
    bool corrido = false; // sin cortar los renglones largos, para las cintas que cruzan la pantalla
    bool operator==(const EstiloTexto &) const = default;
};

// Cómo entra y cómo sale un título, pieza por pieza.
enum class MovimientoTexto {
    Ninguno, Aparecer, Subir, Bajar, Lateral, Crecer, Girar, Escribir, Enfoque, Cine, Caer, Rebotar, Estampar, Resorte,
    Voltear, Puerta, Rodar, Ola, Remolino, Reunir, Descubrir, Asomar, Abrir, Destello, Incandescente, Neon, Falla,
    Rafaga, CaidaLibre, Lejos, Humo, Polvo, Tinta, Persiana, Acordeon
};
constexpr int cuantosMovimientosTexto = 35;
// Lo que hace mientras se ve. Hasta Espaciar mueve cada pieza; las demás, el título completo.
enum class Permanencia {
    Ninguna, Ola, Saltos, Mecer, Temblor, Flotar, Latido, Vueltas, Neon, Falla, Espaciar, Acercar, Brillo, Reflector, Arcoiris, Fuego
};
constexpr int cuantasPermanencias = 16;
// El título completo cruza la pantalla, como los créditos.
enum class Recorrido { Ninguno, Sube, Baja, Izquierda, Derecha, Infinito };
constexpr int cuantosRecorridos = 6;
enum class PiezaTexto { Letra, Palabra, Renglon };
enum class OrdenPiezas { Seguido, Reves, Azar, Centro, Diagonal };
constexpr int cuantosOrdenes = 5;
constexpr int maximoCortes = 20;

struct AnimacionTexto {
    MovimientoTexto entra = MovimientoTexto::Ninguno, sale = MovimientoTexto::Ninguno;
    PiezaTexto pieza = PiezaTexto::Letra;
    qint64 duraEntrada = baseTiempo * 3 / 2, duraSalida = baseTiempo;
    // Una imagen se corta en una cuadrícula; un título, en letras, palabras o renglones.
    int columnas = 6, filas = 4;
    OrdenPiezas orden = OrdenPiezas::Seguido;
    Permanencia queda = Permanencia::Ninguna;
    double fuerza = 0.5; // de 0 a 1
    double ritmo = 0.5;  // veces por segundo
    Recorrido recorrido = Recorrido::Ninguno;
    bool activa() const
    {
        return entra != MovimientoTexto::Ninguno || sale != MovimientoTexto::Ninguno || queda != Permanencia::Ninguna
               || recorrido != Recorrido::Ninguno;
    }
    bool operator==(const AnimacionTexto &) const = default;
};

// Dónde está una pieza a medio camino, respecto a su lugar final.
struct EstadoPieza {
    double opacidad = 1, dx = 0, dy = 0, escala = 1, giro = 0; // dx y dy, en alturas de renglón
    double ancho = 1, alto = 1;     // estiran o aplastan
    double giroX = 0, giroY = 0;    // en perspectiva
    double desenfoque = 0;          // en alturas de renglón
    double luz = 0;                 // resplandor, de 0 a 1
    double separacion = 0;          // del rojo y el azul, de 0 a 1
    QColor tinta;                   // color hacia el que se va, con su alfa como fuerza; inválido, ninguno
    int ruido = 0;                  // 0 nada, 1 polvo, 2 tinta
    double borrado = 0;             // cuánto se ha llevado el ruido
    QRectF parte{0, 0, 1, 1};       // lo que se ve de la pieza, en fracciones
    double corre = 0;               // hacia abajo, en alturas de la pieza
    bool operator==(const EstadoPieza &) const = default;
};
struct TurnoPieza {
    double turno; // cuándo se mueve, de 0, la primera, a 1, la última
    int indice;
    QPointF lugar; // desde el centro del título, en alturas de renglón
    TurnoPieza(double turno_ = 0, int indice_ = 0, QPointF lugar_ = {}) : turno(turno_), indice(indice_), lugar(lugar_) {}
};
EstadoPieza estadoDePieza(const AnimacionTexto &a, const TurnoPieza &p, int total, qint64 t, qint64 duracion);
// Lo que cambia en el título completo.
struct EstadoTitulo {
    double escala = 1;
    double entrada = 1; // cuánto ha entrado, de 0 a 1; baja otra vez al salir
    int luz = 0;        // 0 nada, 1 brillo que pasa, 2 reflector, 3 arcoíris, 4 fuego, 5 se pierde a lo lejos
    double lugar = 0, ancho = 0, fuerza = 0;
};
EstadoTitulo estadoDeTitulo(const AnimacionTexto &a, qint64 t, qint64 duracion);
// Lleva el título de un lado a otro del lienzo. `medida`, ya con su escala; todo en píxeles y desde el centro.
QTransform recorridoDeTitulo(Recorrido r, double avance, QSizeF medida, QSizeF lienzo);
// Giro sobre los ejes horizontal y vertical, en grados, visto desde una cámara a esa distancia.
QTransform enPerspectiva(double x, double y, double lejos);
// El turno de cada pieza. Las zonas van en fracciones de la capa.
QList<double> turnosDePiezas(OrdenPiezas orden, const QList<QRectF> &zonas);
QList<QRectF> cuadricula(int columnas, int filas);

// Movimiento por regla: se repite solo, sin marcas, y se suma al de la capa.
enum class Regla { Flotar, Vaiven, Mecer, Latir, Girar, Temblar, Parpadear };
constexpr int cuantasReglas = 7;
struct Modificador {
    Regla regla = Regla::Flotar;
    double fuerza = 0.3; // de 0 a 1
    double ritmo = 0.5;  // veces por segundo; en el giro, vueltas
    bool operator==(const Modificador &) const = default;
};
struct EstadoRegla {
    double x = 0, y = 0, giro = 0, escala = 1, opacidad = 1; // x e y, en fracciones de la altura del lienzo
};
EstadoRegla estadoDeReglas(const QList<Modificador> &m, qint64 t);


// El orden coincide con el del sombreador de fusión.
enum class Fusion {
    Normal, Oscurecer, Multiplicar, Quemar, Aclarar, Pantalla, Sobreexponer, Sumar, Superponer, LuzSuave,
    LuzFuerte, Diferencia, Exclusion, Restar, Tono, Saturacion, Color, Luminosidad
};
constexpr int cuantasFusiones = 18;

// Silueta de la capa; el orden coincide con el del sombreador.
enum class Forma { Rectangulo, Circulo, Elipse, Rombo, Hexagono, Estrella, Corazon, Flor };
constexpr int cuantasFormas = 8;

struct Ajustes {
    // De -1 a 1; cero no cambia nada.
    Animable brillo, contraste, saturacion, temperatura, tinte;
    // De 0 a 1.
    Animable desenfoque, vineta, enfoque;
    // Cada canal por separado, de -1 a 1, y cuánto se separan el rojo y el azul, de 0 a 1.
    Animable rojo, verde, azul, separacion;
    // Mapa de degradado: cambia la claridad por un color entre estos dos. La fuerza va de 0 a 1.
    Animable mapa;
    QColor mapaOscuro{32, 12, 48}, mapaClaro{255, 226, 170};
    template<typename F> void cadaAnimable(F f)
    {
        f(brillo); f(contraste); f(saturacion); f(temperatura); f(tinte); f(desenfoque); f(vineta); f(enfoque);
        f(rojo); f(verde); f(azul); f(separacion); f(mapa);
    }
    template<typename F> void cadaAnimable(F f) const
    {
        const_cast<Ajustes *>(this)->cadaAnimable([&](Animable &a) { f(std::as_const(a)); });
    }
    bool operator==(const Ajustes &) const = default;
};

struct Silueta {
    Forma forma = Forma::Rectangulo;
    double esquinas = 0;  // 0 a 1, solo en el rectángulo
    double suavizado = 0; // 0 a 1, orilla difusa
    double borde = 0;     // fracción de la altura del lienzo
    QColor colorBorde = Qt::white;
    double sombra = 0;         // opacidad
    double tamanoSombra = 0.3; // 0 a 1
    bool operator==(const Silueta &) const = default;
};

struct Relleno {
    int tipo = 0; // 0 liso, 1 degradado lineal, 2 degradado radial
    QColor color1{0xD8, 0x1E, 0x72};
    QColor color2{0xFF, 0xC9, 0x3C};
    double angulo = 90; // grados; 90 va de arriba hacia abajo
    bool operator==(const Relleno &) const = default;
};

constexpr double velocidadMinima = 0.1, velocidadMaxima = 10;

// Vuelve transparente un color, como el fondo verde de un video.
struct ClaveColor {
    bool activa = false;
    QColor color{0, 200, 60};
    double alcance = 0.35;  // cuánto se parece al color lo que desaparece, de 0 a 1
    double suavidad = 0.15; // transición entre lo visible y lo transparente, de 0 a 1
    bool operator==(const ClaveColor &) const = default;
};

// Lo que hace una capa al tocarla mientras se presenta el pase.
enum class TipoAccion { Ninguna, Siguiente, Anterior, IrA, Web, Pausa };
constexpr int cuantasAcciones = 6;
struct Accion {
    TipoAccion tipo = TipoAccion::Ninguna;
    QString destino; // la diapositiva o la dirección
    bool operator==(const Accion &) const = default;
};
// La dirección si es de una página o un correo; vacía si no se debe abrir.
QString direccionSegura(const QString &d);

struct Capa {
    QString id;
    QString nombre;
    TipoCapa tipo = TipoCapa::Imagen;
    QString medio;
    bool visible = true;
    // Cuándo se ve, desde el inicio de su diapositiva. En cero, `hasta` es el final.
    qint64 desde = 0, hasta = 0;
    qint64 termina(qint64 duracion) const { return hasta > desde ? std::min(hasta, duracion) : duracion; }
    Encaje encaje = Encaje::Cubrir;
    // Posición del centro respecto al centro del lienzo, en fracciones de su ancho y alto.
    Animable x, y;
    bool trayectoriaCurva = false; // entre claves de posición va en curva y no en línea recta
    QPointF posicion(qint64 t) const { return {x.en(t, trayectoriaCurva), y.en(t, trayectoriaCurva)}; }
    Animable escala = 1.0;
    Animable giro; // grados, en el sentido de las manecillas del reloj
    Animable opacidad = 1.0;
    // Inclinación en perspectiva y sesgado, en grados.
    Animable inclinaX, inclinaY, sesgoX, sesgoY;
    QRectF recorte{0, 0, 1, 1}; // zona visible del medio, en fracciones
    Fusion fusion = Fusion::Normal;
    Ajustes ajustes;
    Silueta silueta;
    ClaveColor clave; // solo imagen y video
    Relleno relleno; // solo capas de color
    QSizeF franja{1, 1}; // solo capas de color: qué tanto del lienzo mide
    QString grupo;   // capa que la mueve, la escala y la gira; vacío si va suelta
    QString mascara; // capa que decide qué parte se ve; esa capa ya no se dibuja sola
    bool mascaraLuz = false;       // usa la claridad de la máscara en vez de su transparencia
    bool mascaraInvertida = false;
    bool mascaraDesplaza = false; // en vez de recortar, sus colores empujan los puntos de esta capa
    Animable desplaza = 0.3;      // cuánto, de 0 a 1
    bool mezclarCuadros = false;  // en cámara lenta, funde cada cuadro de video con el siguiente
    EstiloTexto texto;
    AnimacionTexto animaTexto; // también corta en piezas las imágenes, los videos y los colores
    QList<Modificador> reglas;
    Accion accion;
    // Solo video
    qint64 entrada = 0;
    qint64 salida = 0; // 0: hasta el final
    double velocidad = 1.0; // 2: el doble de rápido
    Animable ritmo = 1.0;   // multiplica a la velocidad a lo largo de la diapositiva; 0 congela el cuadro
    double volumen = 1.0;
    bool silencio = false;
    QJsonObject extra;

    // Qué momento del archivo se ve; no cuenta dónde termina.
    qint64 momentoDeVideo(qint64 t) const { return entrada + qint64(velocidad * ritmo.integral(t)); }
    // Cuánto se ve el tramo elegido, a su velocidad.
    qint64 duracionVideo(qint64 largo) const;
    template<typename F> void cadaAnimable(F f) 
    {
        f(x); f(y); f(escala); f(giro); f(opacidad); f(inclinaX); f(inclinaY); f(sesgoX); f(sesgoY); f(ritmo); f(desplaza);
        ajustes.cadaAnimable(f);
    }
    template<typename F> void cadaAnimable(F f) const
    {
        const_cast<Capa *>(this)->cadaAnimable([&](Animable &a) { f(std::as_const(a)); });
    }
    bool animada() const;
    QList<qint64> instantes() const; // todos los que tienen alguna clave
    bool operator==(const Capa &) const = default;
};

// Una transición hecha por la persona: una cortina que descubre lo que entra, más el movimiento de cada imagen.
enum class Cortina { Fundido, Encima, Linea, Circulo, Rombo, Reloj, Manchas };
constexpr int cuantasCortinas = 7;
struct TransicionPropia {
    // De dónde viene lo que entra o a dónde va lo que sale. X e Y, en pantallas; el giro, en grados.
    struct Viaje {
        double x = 0, y = 0, escala = 1, giro = 0;
        bool operator==(const Viaje &) const = default;
    };
    QString nombre;
    Cortina cortina = Cortina::Linea;
    double angulo = 0, suavidad = 0.15;
    int repetir = 1;
    Viaje entra, sale;
    QJsonObject aJson() const;
    static TransicionPropia deJson(const QJsonValue &j);
    bool operator==(const TransicionPropia &) const = default;
};

struct Transicion {
    QString tipo = QStringLiteral("fundido"); // «propia» usa los datos de abajo
    std::optional<TransicionPropia> propia;
    qint64 duracion = baseTiempo;
    QJsonObject extra;
    bool operator==(const Transicion &) const = default;
};

struct Diapositiva {
    QString id;
    QString nombre;
    qint64 duracion = 5 * baseTiempo;
    QColor fondo = Qt::black;
    Transicion transicion; // cómo entra, desde la diapositiva anterior
    QList<Capa> capas; // de atrás hacia adelante
    bool espera = false; // al presentar, se detiene al final hasta que alguien la toque
    QJsonObject extra;

    void cambiarDuracion(qint64 nueva);
    const Capa *capa(const QString &id) const;
    // Los grupos que contienen a la capa, del más cercano al más lejano.
    QList<const Capa *> grupos(const Capa &c) const;
    // Falso si meter una capa en ese grupo formaría un círculo.
    bool cabeEn(const Capa &c, const QString &grupo) const;
    double opacidad(const Capa &c, qint64 t) const;
    double escalaMaxima(const Capa &c) const;
    bool visible(const Capa &c) const;
    bool esMascara(const Capa &c) const;
    bool operator==(const Diapositiva &) const = default;
};

struct PistaAudio {
    QString id;
    QString medio;
    qint64 inicio = 0;  // en el pase
    qint64 entrada = 0; // en el archivo
    qint64 salida = 0;  // en el archivo; 0: hasta el final
    double volumen = 1.0;
    Animable curva = 1.0; // multiplica al volumen; el tiempo cuenta desde el inicio de la pista
    double atenuar = 0;   // cuánto baja mientras suena un video o una voz, de 0 a 1
    bool voz = false;     // es una grabación de voz: la música baja mientras suena
    bool silencio = false;
    qint64 subida = baseTiempo;
    qint64 bajada = 3 * baseTiempo;
    bool repetir = false;
    QJsonObject extra;
    bool operator==(const PistaAudio &) const = default;
};

// Logotipo o firma opcional de la persona, encima de todo el pase.
struct Marca {
    QString medio;          // vacío: sin marca
    int lugar = 8;          // casilla de una cuadrícula de 3 por 3, por renglones
    double tamano = 0.15;   // ancho, en fracción del ancho del lienzo
    double margen = 0.03;   // en fracción del lado corto
    double opacidad = 0.7;
    QJsonObject extra;
    bool operator==(const Marca &) const = default;
};

// Qué se ve en un instante: una diapositiva o dos mezcladas por una transición.
struct Instante {
    int a = -1;
    qint64 ta = 0;
    int b = -1; // -1 si no hay transición en curso
    qint64 tb = 0;
    double avance = 0;
};

struct Proyecto {
    QString id;
    QSize lienzo{1920, 1080};
    bool gamaAmplia = false; // trabaja y exporta en Display P3 en lugar de sRGB
    int cuadrosNum = 30;
    int cuadrosDen = 1;
    QList<Medio> medios;
    QList<Diapositiva> diapositivas;
    QList<PistaAudio> audio;
    Marca marca;
    int formato = versionFormato;
    QJsonObject extra;

    static Proyecto nuevo();

    const Medio *medio(const QString &id) const;
    Medio *medio(const QString &id);
    QSet<QString> mediosEnUso() const;
    // La marca como una diapositiva transparente de una sola capa; sin capas si no hay marca.
    Diapositiva capaDeMarca() const;

    // Duración real de la transición de entrada: nunca pasa de la mitad de sus vecinas,
    // así que jamás se superponen más de dos diapositivas.
    qint64 solape(int i) const;
    qint64 inicio(int i) const;
    QList<qint64> inicios() const;
    qint64 duracion() const;
    // Cuánto dura una pista dentro del pase, a partir de su inicio.
    qint64 duracion(const PistaAudio &a) const;
    Instante en(qint64 t) const;
    qint64 totalCuadros() const;
    qint64 tiempoDeCuadro(qint64 n) const;
    // El momento en que una diapositiva se ve sola, entre su transición de entrada y la siguiente.
    qint64 momentoDe(int i) const;

    // Reparte la duración entre las diapositivas para que el pase dure lo pedido.
    // Devuelve falso si no hay forma de lograrlo.
    bool ajustarDuracion(qint64 objetivo);
    // Mueve cada cambio de diapositiva a un golpe de la música; los golpes van en orden y en tiempo
    // del pase. Con `cada` 0 usa el golpe más cercano; si no, cambia de foto cada tantos golpes.
    // Devuelve cuántos cambios cayeron en un golpe.
    int alRitmo(const QList<qint64> &golpes, int cada);

    QJsonObject aJson(const QString &carpeta = {}) const;
    static std::optional<Proyecto> deJson(const QJsonObject &j, const QString &carpeta, QString *error);
    bool operator==(const Proyecto &) const = default;
};

QString nuevoId();

// Cambia {archivo}, {fecha}, {hora}, {número} y {total} por los datos de la diapositiva.
QString textoResuelto(const Proyecto &p, const Diapositiva &d, const QString &texto);

// Aspecto de una diapositiva con foto. Las capas que pone un estilo llevan una seña en `extra`,
// para que cambiar de estilo quite solo lo que puso el anterior.
enum class EstiloFoto { Sencilla, FondoSuave, Marco, Instantanea, Circulo, Cine };
constexpr int cuantosEstilosFoto = 6;
inline const QString senaAdorno = QStringLiteral("adornoDeEstilo");
// La foto principal, sin contar los adornos de un estilo; nulo si no tiene.
Capa *fotoDe(Diapositiva &d);
// Falso si la diapositiva no tiene foto.
bool darEstilo(Diapositiva &d, EstiloFoto e);

inline const QString senaTema = QStringLiteral("deTema"); // en `extra` de lo que puso un tema
// La foto o el video que la diapositiva muestra; lo demás es adorno.
const Capa *principalDe(const Diapositiva &d);

// El diseño de un pase, sin las fotos y los videos de la persona: queda una seña donde va cada uno.
Proyecto comoTema(const Proyecto &p);
// Viste el pase con el diseño de otro. Conserva sus fotos, sus videos y las capas que agregó la persona;
// repite las diapositivas con foto del tema y agrega sus portadas y cierres.
Proyecto vestir(const Proyecto &p, const Proyecto &tema);
// Pone a una diapositiva, o a todas con -1, el diseño de la primera del tema que tenga foto.
// No cambia su duración ni su transición.
Proyecto ponerEstilo(const Proyecto &p, const Proyecto &tema, int cual);

// Geometría compartida por la vista previa, la exportación, las miniaturas y los controles en pantalla.
// Lleva el cuadrado unitario (0..1, origen arriba a la izquierda) a píxeles del lienzo.
QTransform transformar(const Diapositiva &d, const Capa &capa, qint64 t, QSizeF natural, QSizeF lienzo);
// Tamaño de la capa en píxeles del lienzo con escala 1.
QSizeF tamanoBase(const Capa &capa, QSizeF natural, QSizeF lienzo);

} // namespace mf
