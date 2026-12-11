// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "sisterapp.h"

#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

SisterApp::Module SisterApp::parseModule(const QString &name)
{
    // Compared as plain words: the argument is never used as a path or passed to a shell.
    if (name == QLatin1String("junk")) return Module::Junk;
    if (name == QLatin1String("large-files")) return Module::LargeFiles;
    if (name == QLatin1String("duplicates")) return Module::Duplicates;
    if (name == QLatin1String("leftovers")) return Module::Leftovers;
    return Module::Overview;
}

QString SisterApp::moduleName(Module m)
{
    switch (m) {
    case Module::Junk: return QStringLiteral("junk");
    case Module::LargeFiles: return QStringLiteral("large-files");
    case Module::Duplicates: return QStringLiteral("duplicates");
    case Module::Leftovers: return QStringLiteral("leftovers");
    case Module::Overview: break;
    }
    return QStringLiteral("overview");
}

QString SisterApp::memoryControlPath()
{
    QString p = QStandardPaths::findExecutable(QStringLiteral("memory-control"));
    if (p.isEmpty()) {
        // Launched from a desktop session with a short PATH: try the packaged location.
        const QFileInfo fi(QStringLiteral("/usr/bin/memory-control"));
        if (fi.isFile() && fi.isExecutable())
            p = fi.absoluteFilePath();
    }
    return p;
}

SisterApp::Result SisterApp::launchMemoryControl()
{
    const QString program = memoryControlPath();
    if (program.isEmpty())
        return Result::NotInstalled;
    // No arguments and no shell: Memory Control raises its window if it is already running.
    return QProcess::startDetached(program, {}) ? Result::Launched : Result::Failed;
}

QString SisterApp::memoryControlDownloadUrl()
{
    return QStringLiteral("https://github.com/RealAct/memory-control/releases/latest");
}
