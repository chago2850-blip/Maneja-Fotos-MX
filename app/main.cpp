// SPDX-License-Identifier: GPL-3.0-or-later
#include "autoprueba.h"
#include "editor.h"
#include "nucleo/archivo.h"
#include "render/exportador.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QStandardPaths>

#include <cstdio>

extern "C" {
#include <libavutil/log.h>
}
#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
extern "C" {
#include <libavcodec/jni.h>
}
#endif

using namespace mf;

static int exportarDesdeConsola(const QString &proyecto, const QString &salida, int alto)
{
    QString error;
    const auto p = abrirProyecto(proyecto, &error);
    if (!p) {
        std::fprintf(stderr, "%s\n", qPrintable(error));
        return 1;
    }
    for (const QString &id : mediosPerdidos(*p))
        std::fprintf(stderr, "Falta el archivo: %s\n", qPrintable(p->medio(id)->ruta));
    AjustesVideo a;
    a.tamano = p->lienzo;
    if (alto > 0)
        a.tamano = QSize(p->lienzo.width() * alto / p->lienzo.height(), alto);
    a.tamano = QSize(a.tamano.width() & ~1, a.tamano.height() & ~1);
    const auto superficie = superficieOculta();
    const auto r = exportar(*p, salida, a, superficie.get(), [](double f) {
        std::fprintf(stderr, "\r%5.1f %%", f * 100);
        return true;
    });
    std::fprintf(stderr, "\n%s\n", qPrintable(r.bien ? QStringLiteral("Listo: %1 cuadros, %2").arg(r.cuadros).arg(r.motor) : r.error));
    return r.bien ? 0 : 1;
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Maneja-Fotos-MX"));
    QCoreApplication::setOrganizationName(QStringLiteral("Maneja-Fotos-MX"));
    QCoreApplication::setApplicationVersion(QStringLiteral(MFMX_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("mx.manejafotos.app"));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/logo/icono-256.png")));
    av_log_set_level(AV_LOG_ERROR);
#ifdef Q_OS_ANDROID
    // El codificador de video del dispositivo se usa a través de Java.
    av_jni_set_java_vm(QJniEnvironment::javaVM(), nullptr);
#endif
    for (const QString &f : QDir(QStringLiteral(":/fuentes")).entryList())
        QFontDatabase::addApplicationFont(QStringLiteral(":/fuentes/") + f);
    app.setFont(QFont(QStringLiteral("Figtree")));

    QCommandLineParser args;
    args.setApplicationDescription(QCoreApplication::translate("main", "Pases de diapositivas con fotos, video, música y títulos."));
    args.addHelpOption();
    args.addVersionOption();
    const QCommandLineOption exporta(QStringLiteral("exportar"), QCoreApplication::translate("main", "Exporta el proyecto a este MP4 y termina."), QStringLiteral("video.mp4"));
    const QCommandLineOption altura(QStringLiteral("alto"), QCoreApplication::translate("main", "Alto del video exportado, en píxeles."), QStringLiteral("px"));
    const QCommandLineOption prueba(QStringLiteral("autoprueba"), QCoreApplication::translate("main", "Revisa que el motor funcione en este equipo y termina."));
    args.addOptions({exporta, altura, prueba});
    args.addPositionalArgument(QStringLiteral("proyecto"), QCoreApplication::translate("main", "Proyecto .mfmx"));
    args.process(app);
    const QString proyecto = args.positionalArguments().value(0);

    if (args.isSet(prueba))
        return autoprueba(QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/mfmx-autoprueba")) ? 1 : 0;
    if (args.isSet(exporta))
        return exportarDesdeConsola(proyecto, args.value(exporta), args.value(altura).toInt());

    QQuickStyle::setStyle(QStringLiteral("Basic"));
    // Debe existir antes y destruirse después que la interfaz.
    Editor editor(nullptr);
    QQmlApplicationEngine motor;
    QObject::connect(&motor, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); },
                     Qt::QueuedConnection);
    motor.loadFromModule("ManejaFotos", "Main");
    if (!proyecto.isEmpty())
        editor.abrir(QUrl::fromLocalFile(QFileInfo(proyecto).absoluteFilePath()));
    return app.exec();
}
