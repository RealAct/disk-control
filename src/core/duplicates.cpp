// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "duplicates.h"
#include "walker.h"

#include <QCryptographicHash>
#include <QHash>
#include <QSet>
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

namespace {
constexpr qint64 kEdge = 64 * 1024;

int openForReading(const QByteArray &path)
{
    // O_NOATIME keeps scans from touching access times; it is only allowed on our own files.
    int fd = ::open(path.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NOCTTY | O_NOATIME);
    if (fd < 0 && errno == EPERM)
        fd = ::open(path.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NOCTTY);
    return fd;
}

bool feed(int fd, qint64 offset, qint64 length, QCryptographicHash &h, QByteArray &buf, const CancelFlag *cancel,
          std::atomic<qint64> *bytesHashed)
{
    while (length > 0) {
        if (cancel && cancel->load(std::memory_order_relaxed))
            return false;
        const ssize_t n = ::pread(fd, buf.data(), size_t(qMin<qint64>(length, buf.size())), off_t(offset));
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        h.addData(QByteArrayView(buf.constData(), n));
#else
        h.addData(buf.constData(), int(n));
#endif
        offset += n;
        length -= n;
        if (bytesHashed)
            bytesHashed->fetch_add(n, std::memory_order_relaxed);
    }
    return true;
}
} // namespace

QByteArray hashFile(const QByteArray &path, const FileId &id, bool partial, const CancelFlag *cancel,
                    std::atomic<qint64> *bytesHashed)
{
    const int fd = openForReading(path);
    if (fd < 0)
        return {};
    struct stat st;
    if (::fstat(fd, &st) != 0 || !FileId::fromStat(st).unchanged(id)) {
        ::close(fd);
        return {};
    }
    ::posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL);
    QCryptographicHash h(QCryptographicHash::Sha256);
    QByteArray buf(256 * 1024, Qt::Uninitialized);
    bool ok;
    if (!partial || id.size <= 2 * kEdge) {
        ok = feed(fd, 0, id.size, h, buf, cancel, bytesHashed);
    } else {
        ok = feed(fd, 0, kEdge, h, buf, cancel, bytesHashed) && feed(fd, id.size - kEdge, kEdge, h, buf, cancel, bytesHashed);
    }
    // Don't leave what we read in the page cache: it would push out what the user is using.
    ::posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED);
    ::close(fd);
    return ok ? h.result() : QByteArray();
}

QVector<DuplicateGroup> findDuplicates(const DuplicateOptions &o, const CancelFlag *cancel,
                                       std::atomic<qint64> *filesSeen, std::atomic<qint64> *bytesHashed)
{
    // 1. Same size.
    QHash<qint64, QVector<FoundFile>> bySize;
    WalkOptions w;
    w.skipHidden = !o.includeHidden;
    w.sameFileSystem = o.sameFileSystem;
    w.exclude = o.exclude;
    w.cancel = cancel;
    w.filesSeen = filesSeen;
    QSet<QPair<quint64, quint64>> seenInodes;
    walkFiles(o.root, w, [&](const QByteArray &path, const FileId &id) {
        if (id.size < qMax<qint64>(1, o.minSize))
            return;
        if (id.nlink > 1) {
            const QPair<quint64, quint64> key(id.dev, id.ino);
            if (seenInodes.contains(key))
                return;
            seenInodes.insert(key);
        }
        bySize[id.size].append({path, id});
    });

    QVector<DuplicateGroup> groups;
    QList<qint64> sizes = bySize.keys();
    std::sort(sizes.begin(), sizes.end(), std::greater<qint64>()); // big files first: most space to win
    for (qint64 size : sizes) {
        const QVector<FoundFile> &same = bySize[size];
        if (same.size() < 2)
            continue;
        if (cancel && cancel->load())
            break;
        // 2. Same first and last 64 KiB.
        QHash<QByteArray, QVector<FoundFile>> byEdge;
        for (const FoundFile &f : same) {
            const QByteArray h = hashFile(f.path, f.id, true, cancel, bytesHashed);
            if (!h.isEmpty())
                byEdge[h].append(f);
        }
        for (auto it = byEdge.cbegin(); it != byEdge.cend(); ++it) {
            if (it.value().size() < 2)
                continue;
            // 3. Same content. Files up to 128 KiB were already hashed whole.
            QHash<QByteArray, QVector<FoundFile>> byFull;
            if (size <= 2 * kEdge) {
                byFull.insert(it.key(), it.value());
            } else {
                for (const FoundFile &f : it.value()) {
                    const QByteArray h = hashFile(f.path, f.id, false, cancel, bytesHashed);
                    if (!h.isEmpty())
                        byFull[h].append(f);
                }
            }
            for (auto g = byFull.cbegin(); g != byFull.cend(); ++g) {
                if (g.value().size() < 2)
                    continue;
                DuplicateGroup grp;
                grp.size = size;
                grp.hash = g.key();
                grp.files = g.value();
                std::sort(grp.files.begin(), grp.files.end(),
                          [](const FoundFile &a, const FoundFile &b) { return a.path < b.path; });
                groups.append(grp);
            }
        }
    }
    std::sort(groups.begin(), groups.end(), [](const DuplicateGroup &a, const DuplicateGroup &b) {
        return a.wasted() != b.wasted() ? a.wasted() > b.wasted() : a.files.first().path < b.files.first().path;
    });
    return groups;
}
