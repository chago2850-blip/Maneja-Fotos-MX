// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QJsonArray>
#include "miniaturas.h"
#include "modelo.h"
#include "nucleo/proyecto.h"
#include "render/exportador.h"
#include "grabador.h"
#include "reproductor.h"

#include <QElapsedTimer>
#include <QQmlEngine>
#include <QTimer>
#include <QSet>
#include <QUrl>

#include <functional>

namespace mf {

// Estado de la app y todas las acciones de la interfaz.
class Editor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString titulo READ titulo NOTIFY archivoCambio)
    Q_PROPERTY(bool modificado READ modificado NOTIFY archivoCambio)
    Q_PROPERTY(bool tieneArchivo READ tieneArchivo NOTIFY archivoCambio)
    Q_PROPERTY(bool soloLectura READ soloLectura NOTIFY archivoCambio)
    Q_PROPERTY(bool puedeDeshacer READ puedeDeshacer NOTIFY proyectoCambio)
    Q_PROPERTY(bool puedeRehacer READ puedeRehacer NOTIFY proyectoCambio)
    Q_PROPERTY(QAbstractItemModel *diapositivas READ diapositivas CONSTANT)
    Q_PROPERTY(QAbstractItemModel *capas READ capas CONSTANT)
    Q_PROPERTY(int cuenta READ cuenta NOTIFY proyectoCambio)
    Q_PROPERTY(int actual READ actual WRITE elegirDiapositiva NOTIFY seleccionCambio)
    Q_PROPERTY(int capaActual READ capaActual WRITE elegirCapa NOTIFY seleccionCambio)
    Q_PROPERTY(QVariantMap diapositiva READ diapositiva NOTIFY fichaCambio)
    Q_PROPERTY(QVariantMap capa READ capa NOTIFY fichaCambio)
    Q_PROPERTY(QVariantMap musica READ musica NOTIFY fichaCambio)
    Q_PROPERTY(QVariantList sonidos READ listaSonidos CONSTANT)
    Q_PROPERTY(QStringList reglas READ listaReglas CONSTANT)
    Q_PROPERTY(QStringList ordenesPiezas READ listaOrdenes CONSTANT)
    Q_PROPERTY(QVariantList iconos READ listaIconos CONSTANT)
    Q_PROPERTY(QVariantList temas READ temas NOTIFY temasCambio)
    Q_PROPERTY(QVariantList estilosPropios READ estilosPropios NOTIFY temasCambio)
    Q_PROPERTY(QStringList transicionesPropias READ transicionesPropias NOTIFY transicionesPropiasCambio)
    Q_PROPERTY(QStringList acciones READ listaAcciones CONSTANT)
    Q_PROPERTY(QStringList nombresDiapositivas READ nombresDeDiapositivas NOTIFY proyectoCambio)
    Q_PROPERTY(bool presentando READ presentando NOTIFY presentandoCambio)
    Q_PROPERTY(QStringList cortinas READ listaCortinas CONSTANT)
    Q_PROPERTY(bool grabando READ grabando NOTIFY cambioGrabacion)
    Q_PROPERTY(double nivelVoz READ nivelVoz NOTIFY posicionCambio)
    Q_PROPERTY(bool buscandoRitmo READ buscandoRitmo NOTIFY cambioRitmo)
    Q_PROPERTY(QVariantList pistas READ pistas NOTIFY fichaCambio)
    Q_PROPERTY(int pista READ pistaActual WRITE elegirPista NOTIFY fichaCambio)
    Q_PROPERTY(QSize lienzo READ lienzo NOTIFY proyectoCambio)
    Q_PROPERTY(bool gamaAmplia READ gamaAmplia WRITE cambiarGama NOTIFY proyectoCambio)
    Q_PROPERTY(double cuadros READ cuadros NOTIFY proyectoCambio)
    Q_PROPERTY(double duracion READ duracion NOTIFY proyectoCambio)
    Q_PROPERTY(double posicion READ posicion NOTIFY posicionCambio)
    Q_PROPERTY(bool reproduciendo READ reproduciendo NOTIFY reproduccionCambio)
    // En edición se ve la diapositiva elegida sola, en el instante elegido (segundos desde su inicio).
    Q_PROPERTY(bool editando READ editando NOTIFY muestraCambio)
    Q_PROPERTY(double instante READ instante WRITE fijarInstante NOTIFY fichaCambio)
    Q_PROPERTY(bool hayAspecto READ hayAspecto NOTIFY fichaCambio)
    Q_PROPERTY(QVariantMap marca READ marca NOTIFY fichaCambio)
    Q_PROPERTY(QStringList movimientosTexto READ listaMovimientosTexto CONSTANT)
    Q_PROPERTY(QStringList permanencias READ listaPermanencias CONSTANT)
    Q_PROPERTY(QStringList recorridos READ listaRecorridos CONSTANT)
    Q_PROPERTY(QVariantList titulos READ listaTitulos CONSTANT)
    Q_PROPERTY(QVariantList plantillas READ listaPlantillas CONSTANT)
    Q_PROPERTY(int muestras READ muestras NOTIFY muestrasCambio) // cambia cuando hay que volver a dibujar las muestras
    Q_PROPERTY(QVariantList curvas READ listaCurvas CONSTANT)
    Q_PROPERTY(int perdidos READ perdidos NOTIFY proyectoCambio)
    Q_PROPERTY(int importando READ importando NOTIFY importacionCambio)
    Q_PROPERTY(bool exportando READ exportando NOTIFY exportacionCambio)
    Q_PROPERTY(double avance READ avance NOTIFY exportacionCambio)
    Q_PROPERTY(double restante READ restante NOTIFY exportacionCambio)
    Q_PROPERTY(bool exportacionEnPausa READ exportacionEnPausa NOTIFY exportacionCambio)
    Q_PROPERTY(QVariantList exportaciones READ listaExportaciones NOTIFY exportacionesCambio)
    Q_PROPERTY(bool hayRecuperacion READ hayRecuperacion NOTIFY archivoCambio)
    Q_PROPERTY(QVariantList transiciones READ listaTransiciones CONSTANT)
    Q_PROPERTY(QVariantList movimientos READ listaMovimientos CONSTANT)
    Q_PROPERTY(QVariantList fusiones READ listaFusiones CONSTANT)
    Q_PROPERTY(QVariantList formas READ listaFormas CONSTANT)
    Q_PROPERTY(QVariantList gruposPosibles READ gruposPosibles NOTIFY fichaCambio)
    Q_PROPERTY(QVariantList mascarasPosibles READ mascarasPosibles NOTIFY fichaCambio)
    Q_PROPERTY(QStringList fuentes READ fuentes CONSTANT)
    Q_PROPERTY(bool movil READ movil CONSTANT)

public:
    // Sin constructor por omisión: si lo tuviera, QML crearía otro Editor en vez de llamar a create().
    explicit Editor(QObject *padre);
    ~Editor() override;
    static Editor *create(QQmlEngine *, QJSEngine *);
    static Editor *instancia();

    QString titulo() const;
    bool modificado() const { return m_modificado; }
    bool tieneArchivo() const { return !m_ruta.isEmpty(); }
    bool soloLectura() const { return m_p.formato > versionFormato; }
    bool puedeDeshacer() const { return !m_atras.isEmpty(); }
    bool puedeRehacer() const { return !m_adelante.isEmpty(); }
    QAbstractItemModel *diapositivas() { return &m_diapositivas; }
    QAbstractItemModel *capas() { return &m_capas; }
    int cuenta() const { return int(m_p.diapositivas.size()); }
    int actual() const { return m_actual; }
    int capaActual() const { return m_capa; }
    QVariantMap diapositiva() const;
    QVariantMap capa() const;
    QVariantMap marca() const;
    QStringList listaMovimientosTexto() const;
    QStringList listaPermanencias() const;
    QStringList listaRecorridos() const;
    QVariantList listaTitulos() const;
    QVariantList listaPlantillas() const;
    int muestras() const { return m_muestras; }
    QVariantMap musica() const; // la pista elegida
    QVariantList listaSonidos() const;
    QVariantList listaIconos() const;
    QStringList listaReglas() const;
    QStringList listaOrdenes() const;
    QVariantList temas() const { return m_temas; }
    QVariantList estilosPropios() const { return m_estilos; }
    QStringList transicionesPropias() const;
    QStringList listaCortinas() const;
    QStringList listaAcciones() const;
    QStringList nombresDeDiapositivas() const;
    bool presentando() const { return m_presentando; }
    bool grabando() const { return m_grabador.activo(); }
    double nivelVoz() const { return m_grabador.nivel(); }
    bool buscandoRitmo() const { return m_buscandoRitmo; }
    QVariantList pistas() const;
    int pistaActual() const;
    void elegirPista(int i);
    QSize lienzo() const { return m_p.lienzo; }
    double cuadros() const { return double(m_p.cuadrosNum) / m_p.cuadrosDen; }
    double duracion() const { return aSegundos(m_p.duracion()); }
    double posicion() const { return aSegundos(m_posicion); }
    bool reproduciendo() const { return m_reproductor.activo(); }
    bool editando() const { return m_editando; }
    double instante() const { return aSegundos(m_instante); }
    void fijarInstante(double segundos);
    bool hayAspecto() const { return m_aspecto.has_value(); }
    static QVariantList listaCurvas();
    int perdidos() const { return m_perdidos; }
    int importando() const { return m_importando; }
    bool exportando() const { return bool(m_exportacion); }
    double restante() const; // segundos que faltan; menos de 0 si todavía no se sabe
    bool exportacionEnPausa() const { return m_enPausa; }
    QVariantList listaExportaciones() const;
    double avance() const { return m_avance; }
    bool hayRecuperacion() const { return m_hayRecuperacion; }
    static QVariantList listaTransiciones();
    static QVariantList listaMovimientos();
    static QVariantList listaFusiones();
    static QVariantList listaFormas();
    QVariantList gruposPosibles() const;
    QVariantList mascarasPosibles() const;
    static QStringList fuentes();
    static bool movil();

    Almacen *almacen() { return &m_almacen; }
    Miniaturas *miniaturas() { return m_miniaturas; }
    const Proyecto &proyecto() const { return m_p; }
    // Lo que debe dibujar la vista previa ahora mismo.
    std::pair<Proyecto, qint64> muestra() const;

    Q_INVOKABLE void nuevo();
    Q_INVOKABLE bool abrir(const QUrl &archivo);
    Q_INVOKABLE bool guardar();
    Q_INVOKABLE bool guardarComo(const QUrl &archivo);
    Q_INVOKABLE void recuperar();
    Q_INVOKABLE void descartarRecuperacion();
    Q_INVOKABLE void autoguardar();
    Q_INVOKABLE void deshacer();
    Q_INVOKABLE void rehacer();

    Q_INVOKABLE void importar(const QList<QUrl> &archivos);
    Q_INVOKABLE void importarCapas(const QList<QUrl> &archivos);
    // Pone un efecto de sonido propio donde está el cursor.
    Q_INVOKABLE void agregarSonido(const QString &id);
    // Graba el micrófono mientras el pase corre sin sonido; al pausar o al terminar, la voz queda en su pista.
    Q_INVOKABLE void grabarVoz();
    Q_INVOKABLE void importarMusica(const QUrl &archivo, bool otraPista = false);
    Q_INVOKABLE void buscarPerdidos(const QUrl &carpeta);

    Q_INVOKABLE void elegirDiapositiva(int i);
    Q_INVOKABLE void elegirCapa(int i);
    Q_INVOKABLE void agregarDiapositiva();
    Q_INVOKABLE void duplicarDiapositiva();
    Q_INVOKABLE void quitarDiapositiva();
    Q_INVOKABLE void moverDiapositiva(int de, int a);
    Q_INVOKABLE void cambiarDiapositiva(const QString &campo, const QVariant &valor);
    Q_INVOKABLE void aplicarATodas(const QString &campo);

    Q_INVOKABLE void agregarTexto(const QString &contenido);
    Q_INVOKABLE void agregarIcono(const QString &icono);
    // Guarda el diseño de este pase para usarlo en otros.
    Q_INVOKABLE bool guardarTema(const QString &nombre);
    // Lo mismo con el diseño de una sola diapositiva.
    Q_INVOKABLE bool guardarEstilo(const QString &nombre);
    Q_INVOKABLE void usarEstilo(const QString &id, bool todas);
    Q_INVOKABLE void borrarEstilo(const QString &id);
    // La transición propia de la diapositiva actual. Los campos del viaje llevan punto: «entra.x».
    Q_INVOKABLE void cambiarTransicion(const QString &campo, const QVariant &valor);
    Q_INVOKABLE void guardarTransicion(const QString &nombre);
    Q_INVOKABLE void usarTransicion(int i);
    Q_INVOKABLE void borrarTransicion(int i);
    Q_INVOKABLE void probarTransicion();
    Q_INVOKABLE void usarTema(const QString &id);
    Q_INVOKABLE void usarPaseComoTema(const QUrl &archivo);
    Q_INVOKABLE void borrarTema(const QString &id);
    Q_INVOKABLE void agregarRegla(int regla);
    Q_INVOKABLE void cambiarRegla(int i, double fuerza, double ritmo);
    Q_INVOKABLE void quitarRegla(int i);
    // Detiene el video un momento, desde el instante que se está viendo.
    Q_INVOKABLE void congelarVideo(double segundos);
    // Pantalla completa, con los botones que tenga el pase.
    Q_INVOKABLE void presentar(bool si);
    Q_INVOKABLE void pasar(int cuantas);
    Q_INVOKABLE void tocarPase(double x, double y);
    Q_INVOKABLE int botonEn(double x, double y) const; // -1 si ahí no hay ninguno
    Q_INVOKABLE void compartir(const QUrl &archivo);      // el menú para compartir del teléfono
    Q_INVOKABLE void mostrarArchivo(const QUrl &archivo); // abre su carpeta
    Q_INVOKABLE void exportarDvd(const QUrl &archivo, bool pal);
    Q_INVOKABLE void exportarBluRay(const QUrl &carpeta); // crea dentro otra con el nombre del pase
    Q_INVOKABLE void exportarWeb(const QUrl &archivo, int alto);
    Q_INVOKABLE void agregarColor();
    Q_INVOKABLE void agregarAjuste();
    Q_INVOKABLE void copiarCapaATodas();
    Q_INVOKABLE void agruparCapa();
    Q_INVOKABLE void quitarCapa();
    Q_INVOKABLE void moverCapa(int de, int a);
    Q_INVOKABLE void cambiarCapa(const QString &campo, const QVariant &valor);
    Q_INVOKABLE void moverYEscalar(double x, double y, double escala, double giro);
    Q_INVOKABLE void editarAqui(); // deja de reproducir y edita en el momento que se ve
    Q_INVOKABLE void agregarClave();
    Q_INVOKABLE void quitarClave();
    Q_INVOKABLE void moverClave(double a); // la del instante elegido
    Q_INVOKABLE void cambiarCurva(int curva);
    Q_INVOKABLE void copiarAspecto();
    Q_INVOKABLE void pegarAspecto(bool enTodas);
    Q_INVOKABLE void aplicarMovimiento(const QString &tipo);
    Q_INVOKABLE void movimientoATodas(const QString &tipo);
    Q_INVOKABLE void darEstiloFoto(int estilo, bool todas);

    Q_INVOKABLE void cambiarMusica(const QString &campo, const QVariant &valor);
    // Punto de la curva de volumen, en segundos desde el inicio de la pista. Con i < 0 crea uno y devuelve su lugar.
    Q_INVOKABLE int ponerPuntoVolumen(int i, double t, double v);
    Q_INVOKABLE void quitarPuntoVolumen(int i);
    Q_INVOKABLE void quitarMusica();
    Q_INVOKABLE void ajustarAMusica();
    // Busca el ritmo de la pista elegida y pone ahí los cambios de foto; ver Proyecto::alRitmo.
    Q_INVOKABLE void ajustarAlRitmo(int cada);
    // Viste todo el pase con una plantilla incluida; la portada y el cierre solo van si traen texto.
    Q_INVOKABLE void usarPlantilla(const QString &id, const QString &titulo, const QString &cierre, bool conservar, bool conMusica);
    Q_INVOKABLE void prepararMuestras();
    // Lo que la persona escribió en la galería de títulos, para verlo en las muestras. También toma la capa elegida.
    Q_INVOKABLE void escribirMuestras(const QString &linea1, const QString &linea2);
    // Un título de cine sobre la diapositiva elegida o en una suya. Sin texto, lleva el de ejemplo.
    Q_INVOKABLE void usarTitulo(const QString &id, const QString &linea1, const QString &linea2, bool enDiapositivaNueva);
    Q_INVOKABLE void verTitulo(); // reproduce desde que entra la capa elegida
    Q_INVOKABLE void variarTransiciones(); // una distinta en cada cambio
    Q_INVOKABLE void importarMarca(const QUrl &archivo);
    Q_INVOKABLE void cambiarMarca(const QString &campo, double valor); // lugar, tamano, margen u opacidad
    Q_INVOKABLE void quitarMarca();
    bool gamaAmplia() const { return m_p.gamaAmplia; }
    void cambiarGama(bool amplia);
    Q_INVOKABLE void cambiarLienzo(int ancho, int alto);
    Q_INVOKABLE void cambiarCuadros(int num, int den);

    Q_INVOKABLE void reproducir();
    Q_INVOKABLE void pausar();
    Q_INVOKABLE void irA(double segundos);
    Q_INVOKABLE void latir(); // una vez por cuadro de pantalla mientras se reproduce

    Q_INVOKABLE void exportar(const QUrl &archivo, int alto, int calidad, bool rapido = false, bool av1 = false, bool estela = false);
    // `destino` es una carpeta, o un ZIP en Android.
    Q_INVOKABLE void exportarImagenes(const QUrl &destino, int alto, const QString &formato);
    Q_INVOKABLE void exportarRespaldo(const QUrl &archivo);
    Q_INVOKABLE void pausarExportacion(bool si);
    Q_INVOKABLE void quitarExportacion(const QString &id); // si está en curso, la cancela

    // Esquinas de una capa en fracciones del lienzo, para los controles en pantalla.
    Q_INVOKABLE QVariantList contorno(int capa) const;
    // Por dónde pasa el centro de la capa, en fracciones del lienzo. Vacío si no se desplaza.
    Q_INVOKABLE QVariantList trayectoria() const;
    Q_INVOKABLE int capaEn(double x, double y) const;
    Q_INVOKABLE static QString reloj(double segundos);

signals:
    void archivoCambio();
    void temasCambio();
    void muestrasCambio();
    void presentandoCambio();
    void transicionesPropiasCambio();
    void proyectoCambio();
    void seleccionCambio();
    void fichaCambio();
    void posicionCambio();
    void reproduccionCambio();
    void muestraCambio();
    void importacionCambio();
    void exportacionCambio();    // avance de la que está en curso
    void exportacionesCambio(); // la lista
    void cambioRitmo();
    void cambioGrabacion();
    void aviso(const QString &texto, bool problema);
    void exportacionLista(const QUrl &archivo, const QString &tipo); // video, imagenes o respaldo

private:
    // Guarda el estado para deshacer, antes de un cambio. Los datos quedan compartidos con el
    // historial: hay que volver a pedir d() o c() después, o el cambio también alteraría la copia.
    void tocar(const QString &grupo = {});
    void cambiado();                       // después de un cambio
    void cargar(const Proyecto &p, const QString &ruta);
    void refrescar();
    void sonar(); // reproduce desde el cursor
    void ponerPista(const Medio &m, PistaAudio a);
    void empezarGrabacion();
    void terminarGrabacion();
    void leerArchivos(const QList<QUrl> &archivos, const std::function<void(const QList<Medio> &)> &alTerminar);
    QString traerALaApp(const QUrl &u) const;
    Diapositiva *d();
    Capa *c();
    const Capa *c() const;
    void ponerValor(Animable &a, double v, bool animada);
    QSizeF natural(const Capa &capa) const;
    // El instante elegido si ahí el título ya entró y aún no sale; si no, el primero en que se ve completo.
    qint64 momentoVisible(const Diapositiva &x, const Capa &capa) const;
    QString nombreDe(const Capa &capa) const;
    Capa capaDe(const Medio &m);
    static void mover(Capa &c, const QString &tipo, qint64 duracion);
    static QString rutaDe(const QUrl &u);

    Almacen m_almacen;
    Miniaturas *m_miniaturas; // del motor de QML
    Reproductor m_reproductor;
    Grabador m_grabador;
    QString m_rutaVoz;
    qint64 m_inicioVoz = 0;
    Proyecto m_p;
    QString m_ruta;
    QList<Proyecto> m_atras, m_adelante;
    QString m_grupo;
    QElapsedTimer m_relojGrupo;
    bool m_modificado = false;
    Modelo m_diapositivas, m_capas;
    QHash<QString, std::pair<Diapositiva, int>> m_revisiones;
    int m_actual = -1, m_capa = -1;
    int m_pista = 0;
    qint64 m_instante = 0;
    std::optional<Capa> m_aspecto; // copiado con copiarAspecto()
    qint64 m_duracionAspecto = 0;
    bool m_editando = true;
    qint64 m_posicion = 0;
    int m_perdidos = 0, m_importando = 0;
    QSet<QString> m_idsPerdidos;
    // Cada exportación guarda una copia del pase: se puede seguir editando mientras espera su turno.
    struct Encargo {
        QString id, ruta, tipo;
        HiloExportacion::Trabajo trabajo;
        enum { EnEspera, EnCurso, Lista, Fallida } estado = EnEspera;
        QString error;
    };
    void encargar(const QString &ruta, const QString &tipo, HiloExportacion::Trabajo trabajo);
    void siguienteExportacion();
    QSize tamanoPara(int alto) const; // `alto` es el lado menor, para que 1080 signifique lo mismo en vertical
    void abrirRespaldo(const QString &ruta);
    std::unique_ptr<HiloExportacion> m_exportacion;
    QList<Encargo> m_encargos;
    bool m_enPausa = false;
    QElapsedTimer m_relojExportacion;
    qint64 m_trabajado = 0; // ms antes de la última pausa
    double m_avance = 0;
    QTimer m_autoguardado;
    QString m_carpetaAuto;
    void leerTemas();
    void irADiapositiva(int i);
    int numeroDeDiapositiva(const QString &id) const;
    bool m_presentando = false;
    int m_yaEspero = -1; // última diapositiva que ya se detuvo a esperar
    int m_muestras = 0;
    QVariantList m_temas, m_estilos;
    QVariantList leerCarpeta(const QString &carpeta) const;
    bool guardarDiseno(Proyecto t, const QString &carpeta, const QString &nombre);
    void borrarDiseno(const QVariantList &lista, const QString &carpeta, const QString &id);
    QJsonArray m_transiciones;
    void guardarTransiciones();
    bool m_hayRecuperacion = false;
    bool m_buscandoRitmo = false;
};

} // namespace mf
