// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include "fsutil.h"

#include <QList>
#include <QVector>

struct FoundFile
{
    QByteArray path;
    FileId id;
};

struct LargeFileOptions
{
    QByteArray root;              // canonical folder (SafePath::scanRoot)
    qint64 minSize = 100LL << 20; // bytes
    int olderThanDays = 0;        // 0: any age; otherwise not modified for this many days
    bool includeHidden = false;
    bool sameFileSystem = true;
    QList<QByteArray> exclude;
    int maxResults = 2000;        // the biggest ones are kept
    qint64 nowSecs = 0;           // 0: the current time (tests pin it)
};

// Biggest first.
QVector<FoundFile> findLargeFiles(const LargeFileOptions &o, const CancelFlag *cancel = nullptr,
                                  std::atomic<qint64> *filesSeen = nullptr);
