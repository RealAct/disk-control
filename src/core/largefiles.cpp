// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "largefiles.h"
#include "walker.h"

#include <QDateTime>
#include <algorithm>

QVector<FoundFile> findLargeFiles(const LargeFileOptions &o, const CancelFlag *cancel, std::atomic<qint64> *filesSeen)
{
    const qint64 now = o.nowSecs ? o.nowSecs : QDateTime::currentSecsSinceEpoch();
    const qint64 cutoff = o.olderThanDays > 0 ? now - qint64(o.olderThanDays) * 86400 : 0;
    auto smaller = [](const FoundFile &a, const FoundFile &b) { return a.id.size > b.id.size; }; // min-heap on size
    QVector<FoundFile> heap;
    heap.reserve(qMin(o.maxResults, 4096) + 1);

    WalkOptions w;
    w.skipHidden = !o.includeHidden;
    w.sameFileSystem = o.sameFileSystem;
    w.exclude = o.exclude;
    w.cancel = cancel;
    w.filesSeen = filesSeen;
    walkFiles(o.root, w, [&](const QByteArray &path, const FileId &id) {
        if (id.size < o.minSize)
            return;
        if (cutoff && id.mtimeSecs() > cutoff)
            return;
        if (heap.size() >= o.maxResults && id.size <= heap.front().id.size)
            return;
        heap.append({path, id});
        std::push_heap(heap.begin(), heap.end(), smaller);
        if (heap.size() > o.maxResults) {
            std::pop_heap(heap.begin(), heap.end(), smaller);
            heap.removeLast();
        }
    });
    std::sort(heap.begin(), heap.end(), [](const FoundFile &a, const FoundFile &b) {
        return a.id.size != b.id.size ? a.id.size > b.id.size : a.path < b.path;
    });
    return heap;
}
