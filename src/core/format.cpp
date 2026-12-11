// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "format.h"
#include <QCoreApplication>
#include <QLocale>

QString Format::bytes(qint64 bytes, int precision)
{
    static const char *units[] = {QT_TRANSLATE_NOOP("Format", "bytes"), QT_TRANSLATE_NOOP("Format", "KB"),
                                  QT_TRANSLATE_NOOP("Format", "MB"), QT_TRANSLATE_NOOP("Format", "GB"),
                                  QT_TRANSLATE_NOOP("Format", "TB")};
    double v = double(qMax<qint64>(0, bytes));
    int u = 0;
    while (v >= 1024.0 && u < 4) {
        v /= 1024.0;
        ++u;
    }
    const int prec = (u <= 1 || v >= 100.0) ? 0 : precision;
    return QStringLiteral("%1 %2").arg(QLocale().toString(v, 'f', prec),
                                       QCoreApplication::translate("Format", units[u]));
}

QString Format::percent(double fraction)
{
    return QStringLiteral("%1%").arg(qRound(qBound(0.0, fraction, 1.0) * 100.0));
}
