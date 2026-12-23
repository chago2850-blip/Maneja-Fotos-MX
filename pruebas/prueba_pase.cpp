// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/autoprueba.h"

#include <QFontDatabase>
#include <QGuiApplication>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QFontDatabase::addApplicationFont(QStringLiteral(":/fuentes/BricolageGrotesque.ttf"));
    return mf::autoprueba(argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("pase")) ? 1 : 0;
}
