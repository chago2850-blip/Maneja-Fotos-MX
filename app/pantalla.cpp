// SPDX-License-Identifier: GPL-3.0-or-later
#include "pantalla.h"

#include <QFile>
#include <QGuiApplication>
#include <QScreen>
#include <QWindow>

#if defined(Q_OS_WIN)
#include <qt_windows.h>
#elif defined(MFMX_XCB)
#include <xcb/xcb.h>

#include <cstdlib>
#endif

namespace mf {

QColorSpace perfilDePantalla(const QWindow *ventana)
{
    if (!ventana || !ventana->screen())
        return {};
#if defined(Q_OS_WIN)
    const std::wstring nombre = ventana->screen()->name().toStdWString();
    const HDC dc = CreateDCW(nombre.c_str(), nullptr, nullptr, nullptr);
    if (!dc)
        return {};
    wchar_t ruta[32768];
    DWORD n = DWORD(std::size(ruta));
    const bool hay = GetICMProfileW(dc, &n, ruta);
    DeleteDC(dc);
    QFile f(QString::fromWCharArray(ruta));
    if (hay && f.open(QIODevice::ReadOnly))
        return QColorSpace::fromIccProfile(f.readAll());
#elif defined(Q_OS_MACOS)
    // Aquí Qt entrega el espacio de color de la ventana, que es el de su pantalla.
    return ventana->format().colorSpace();
#elif defined(MFMX_XCB)
    // Los escritorios con X11 dejan el perfil en la ventana raíz: _ICC_PROFILE para la primera pantalla y _ICC_PROFILE_n para las demás.
    auto *x11 = qApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!x11)
        return {};
    xcb_connection_t *c = x11->connection();
    const int i = int(QGuiApplication::screens().indexOf(ventana->screen()));
    const QByteArray nombre = i > 0 ? "_ICC_PROFILE_" + QByteArray::number(i) : QByteArray("_ICC_PROFILE");
    xcb_intern_atom_reply_t *atomo = xcb_intern_atom_reply(c, xcb_intern_atom(c, 1, uint16_t(nombre.size()), nombre.constData()), nullptr);
    if (!atomo)
        return {};
    const xcb_atom_t a = atomo->atom;
    std::free(atomo);
    if (a == XCB_ATOM_NONE)
        return {};
    const xcb_window_t raiz = xcb_setup_roots_iterator(xcb_get_setup(c)).data->root;
    xcb_get_property_reply_t *r = xcb_get_property_reply(c, xcb_get_property(c, 0, raiz, a, XCB_ATOM_ANY, 0, 1 << 22), nullptr);
    if (!r)
        return {};
    const QByteArray icc(static_cast<const char *>(xcb_get_property_value(r)), xcb_get_property_value_length(r));
    std::free(r);
    if (!icc.isEmpty())
        return QColorSpace::fromIccProfile(icc);
#endif
    return {};
}

} // namespace mf
