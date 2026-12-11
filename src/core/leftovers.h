// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
//
// Finds what removed apps leave behind in the home folder. It is deliberately
// conservative: anything that could belong to an installed app, a running
// program or the desktop itself is never listed.
#pragma once
#include "remover.h"

#include <QHash>
#include <QSet>
#include <QStringList>
#include <QVector>

enum class LeftoverKind {
    RemovedPackage, // settings named after a package that dpkg's log says was removed
    FlatpakData,    // ~/.var/app/<id> of a Flatpak that is no longer installed
    BrokenLauncher, // ~/.local/share/applications/*.desktop whose program is gone
    Unmatched,      // matches nothing installed and unused for a long time
};

struct Leftover
{
    LeftoverKind kind;
    QString name;      // folder or file name as shown
    QString reason;    // e.g. the removed package's name, or the missing program
    QString location;  // "~/.config", "~/.local/share"...
    CleanItem item;
    qint64 lastModified = 0; // newest change anywhere inside, seconds
};

// What is installed (and what was removed), as normalized tokens.
struct KnownApps
{
    QSet<QString> installed;        // packages, launchers, programs, Flatpaks, snaps, running processes
    QHash<QString, QString> removedPackages; // normalized -> package name: removed (dpkg's log), not installed now
    QSet<QString> flatpaks;         // installed Flatpak app IDs (as is)
    QStringList configOnlyPackages; // dpkg state "config-files": removed, settings kept system-wide
    QStringList pathDirs;           // where to look for a launcher's program

    static KnownApps fromSystem(const QByteArray &home);
    bool matchesInstalled(const QString &rawName) const;
    QString matchesRemoved(const QString &rawName) const; // the package's name, or empty
};

// Lowercase letters and digits only: "Google-Chrome" -> "googlechrome".
QString normalizeAppName(const QString &name);
// Names that belong to the desktop or the system itself, never listed.
bool isDesktopName(const QString &normalized);
// Parsers, exposed for tests.
void parseDpkgStatus(const QByteArray &status, QSet<QString> *installed, QStringList *configOnly);
void parseDpkgLog(const QByteArray &log, QHash<QString, QString> *removed); // normalized -> name
QString launcherProgram(const QByteArray &desktopFile); // first word of Exec=, or empty

struct LeftoverPaths
{
    QByteArray home;
    QList<QPair<QByteArray, QString>> roots; // folder, label ("~/.config")
    QByteArray flatpakApps, launchers;
    static LeftoverPaths forHome(const QByteArray &home);
};

QVector<Leftover> findLeftovers(const LeftoverPaths &paths, const KnownApps &known, int unusedDays = 90,
                                qint64 nowSecs = 0, const CancelFlag *cancel = nullptr);
