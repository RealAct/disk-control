// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include "fsutil.h"

#include <QList>
#include <functional>

struct WalkOptions
{
    bool skipHidden = true;        // names starting with "."
    bool sameFileSystem = true;    // do not enter other mounted disks
    QList<QByteArray> exclude;     // clean absolute paths that are skipped with everything below
    int maxDepth = 64;
    const CancelFlag *cancel = nullptr;
    std::atomic<qint64> *filesSeen = nullptr; // progress counter, optional
    bool systemFolders = false;    // allow walking inside /var, /usr... (read-only measuring)
    std::function<bool(const char *name)> skipDir; // optional: folder names never entered
};

// Visits every regular file below root, depth first. Symlinks are never followed
// (neither to files nor to folders) and the operating system's folders are never
// entered. root must be a clean, canonical folder path.
void walkFiles(const QByteArray &root, const WalkOptions &options,
               const std::function<void(const QByteArray &path, const FileId &id)> &onFile);
