// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "appicon.h"
#include "config.h"

QIcon AppIcon::plain()
{
    static const QIcon icon = QIcon::fromTheme(QStringLiteral(DC_APP_ID), QIcon(QStringLiteral(":/icons/disk-control.svg")));
    return icon;
}

QIcon AppIcon::memoryControl()
{
    static const QIcon icon = QIcon::fromTheme(QStringLiteral("io.github.realact.MemoryControl"),
                                               QIcon(QStringLiteral(":/icons/memory-control.svg")));
    return icon;
}
