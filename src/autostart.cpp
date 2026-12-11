// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "autostart.h"
#include "config.h"

#include <QDir>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
QString path()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
           + QStringLiteral("/autostart/" DC_APP_ID ".desktop");
}
}

bool Autostart::isEnabled()
{
    return QFile::exists(path());
}

bool Autostart::setEnabled(bool on)
{
    const QString p = path();
    if (!on)
        return !QFile::exists(p) || QFile::remove(p);
    QDir().mkpath(QFileInfo(p).absolutePath());
    QSaveFile f(p);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write("# Disk Control: created by Eli Linares for https://deepinenespa\xc3\xb1ol.org/ - https://realact.net\n"
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=Disk Control\n"
            "Exec=disk-control --background\n"
            "Icon=" DC_APP_ID "\n"
            "X-GNOME-Autostart-enabled=true\n"
            "X-Deepin-Vendor=user-custom\n"
            "NoDisplay=true\n");
    return f.commit();
}
