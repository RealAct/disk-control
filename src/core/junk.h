// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include "remover.h"

#include <QString>
#include <QVector>

enum class JunkKind {
    // In the home folder, cleaned as the user (no password).
    AppCaches, Thumbnails, FlatpakCaches, Trash, TempFiles, OldUserLogs,
    // System-wide, cleaned by the helper through pkexec (password).
    AptCache, SystemLogs, CrashReports, Journal,
};

struct JunkEntry
{
    QString label;            // e.g. the cache folder's name
    qint64 bytes = 0;
    QVector<CleanItem> items; // what deleting this entry removes (empty for system entries)
};

struct JunkCategory
{
    explicit JunkCategory(JunkKind k = JunkKind::AppCaches) : kind(k) {}
    JunkKind kind;
    qint64 bytes = 0;
    bool upTo = false;        // bytes is the most it can free (the journal keeps recent entries)
    QVector<JunkEntry> entries;
    bool isSystem() const { return kind >= JunkKind::AptCache; }
    // The helper's word for a system category ("apt", "logs", "crash", "journal").
    QString helperWord() const;
};

// Where to look. forHome() gives the real locations; tests point them at a sandbox.
struct JunkPaths
{
    QByteArray home, cache, trash, flatpakApps, xorgLogs;
    QList<QByteArray> tempDirs;
    QByteArray aptArchives, aptPartial, aptCache, varLog, crash, coredump, journal;
    bool includeSystem = true;
    int tempAgeDays = 7; // temp files untouched for this long are junk
    static JunkPaths forHome(const QByteArray &home, const QByteArray &trash);
};

QVector<JunkCategory> scanJunk(const JunkPaths &paths, const CancelFlag *cancel = nullptr,
                               std::atomic<qint64> *filesSeen = nullptr);
