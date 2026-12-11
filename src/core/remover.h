// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
//
// The only code in the app that deletes anything. Each item is checked against
// the safety policy, then re-checked on disk: if the file was replaced, moved,
// turned into a symlink or modified since the scan, it is left alone.
#pragma once
#include "fsutil.h"
#include "safepath.h"

#include <QList>
#include <QVector>

struct CleanItem
{
    QByteArray path;           // clean absolute path, as found by a scan
    FileId id;                 // what was there at scan time
    qint64 bytes = 0;          // size shown to the user (disk usage for folders)
    bool contentsOnly = false; // empty the folder but keep it (trash, thumbnails)
};

enum class RemoveMode { Trash, Delete };

struct RemoveReport
{
    qint64 freed = 0;   // bytes released (deleted) or moved to the trash
    int done = 0;       // items removed or trashed
    int changed = 0;    // skipped: changed or replaced since the scan
    int missing = 0;    // already gone
    int refused = 0;    // outside what Disk Control may touch
    int failed = 0;     // permission denied, I/O error, no trash on that disk...
    QList<QByteArray> failedPaths;
    bool cancelled = false;
};

namespace Remover {
RemoveReport remove(const QVector<CleanItem> &items, RemoveMode mode, const SafePath::Policy &policy,
                    const QByteArray &homeTrashDir, const CancelFlag *cancel = nullptr,
                    std::atomic<int> *progress = nullptr);
}
