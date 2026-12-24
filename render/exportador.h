// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "almacen.h"
#include "medios/codificador.h"

#include <QMutex>
#include <QOffscreenSurface>
#include <QThread>
#include <QWaitCondition>

#include <functional>
#include <memory>

class QRhi;

namespace mf {

// Superficie que OpenGL necesita para dibujar sin ventana. Se crea en el hilo principal.
std::unique_ptr<QOffscreenSurface> superficieOculta();
std::unique_ptr<QRhi> crearRhi(QOffscreenSurface *superficie);

// Dibuja cuadros sin ventana y los devuelve como imágenes. Para pruebas y exportación.
class Dibujante {
public:
    Dibujante(QOffscreenSurface *superficie, Almacen *almacen, QSize tamano); // lanza std::runtime_error
    ~Dibujante();
    void mostrarEn(const QColorSpace &perfil); // como se vería en esa pantalla; ver Compositor
    // Los datos valen hasta la llamada siguiente. `invertido`: el primer renglón es el de abajo.
    const QByteArray &cuadro(const Proyecto &p, qint64 t, bool *invertido);
    QImage imagen(const Proyecto &p, qint64 t);
    QString motor() const;

private:
    struct Interno;
    std::unique_ptr<Interno> d;
};

struct ResultadoExportacion {
    bool bien = false;
    bool cancelada = false;
    QString error, motor, codificador;
    QString aviso; // por qué no sirvió el codificador del equipo, si hubo que usar x264
    qint64 cuadros = 0;
};

// Hace la exportación completa en el hilo que la llama.
ResultadoExportacion exportar(const Proyecto &p, const QString &ruta, const AjustesVideo &ajustes, QOffscreenSurface *superficie,
                              const std::function<bool(double)> &avance);

struct AjustesImagenes {
    QSize tamano;
    QString formato = QStringLiteral("jpg"); // o «png»
    int calidad = 95;
};
// Una imagen por diapositiva. Si `ruta` termina en .zip o es un content://, van todas en un ZIP;
// si no, `ruta` es una carpeta que ya existe.
ResultadoExportacion exportarImagenes(const Proyecto &p, const QString &ruta, const AjustesImagenes &ajustes,
                                      QOffscreenSurface *superficie, const std::function<bool(double)> &avance);
// Escribe en un archivo que solo aparece completo; un content:// se escribe directamente. Lanza ff::Error.
void escribirArchivo(const QString &ruta, const std::function<void(QIODevice *)> &llenar);

// Un disco que empieza solo y tiene un capítulo por diapositiva. DVD: una imagen ISO, en NTSC o PAL.
// Blu-ray y AVCHD: una carpeta con BDMV y CERTIFICATE, para grabar en un disco o copiar a una memoria.
ResultadoExportacion exportarDvd(const Proyecto &p, const QString &ruta, const QString &nombre, bool pal, QOffscreenSurface *superficie,
                                 const std::function<bool(double)> &avance);
ResultadoExportacion exportarBluRay(const Proyecto &p, const QString &carpeta, QOffscreenSurface *superficie,
                                    const std::function<bool(double)> &avance);

ResultadoExportacion exportarRespaldo(const Proyecto &p, const QString &ruta, const std::function<bool(double)> &avance);

// Hace en otro hilo cualquiera de las exportaciones de arriba.
class HiloExportacion : public QThread {
    Q_OBJECT
public:
    using Trabajo = std::function<ResultadoExportacion(QOffscreenSurface *, const std::function<bool(double)> &)>;
    explicit HiloExportacion(Trabajo t, QObject *padre = nullptr);
    ~HiloExportacion() override;
    void cancelar();
    void pausar(bool si); // al reanudar sigue donde iba
    ResultadoExportacion resultado; // válido al emitirse finished()

signals:
    void avance(double fraccion);

protected:
    void run() override;

private:
    Trabajo m_trabajo;
    std::unique_ptr<QOffscreenSurface> m_superficie;
    QMutex m_mutex;
    QWaitCondition m_seguir;
    bool m_cancelar = false, m_pausa = false;
};

} // namespace mf
