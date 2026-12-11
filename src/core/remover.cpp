// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "remover.h"
#include "trash.h"

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

namespace {
enum class Outcome { Done, Changed, Missing, Refused, Failed };

Outcome removeOne(const CleanItem &item, RemoveMode mode, const SafePath::Policy &policy,
                  const QByteArray &homeTrashDir, const CancelFlag *cancel, qint64 *freed)
{
    *freed = 0;
    if (!item.id.valid())
        return Outcome::Refused;
    if (item.contentsOnly ? !SafePath::mayEmpty(item.path, policy) : !SafePath::mayDelete(item.path, policy))
        return Outcome::Refused;
    QByteArray parent, name;
    if (!Fs::splitParent(item.path, &parent, &name))
        return Outcome::Refused;
    // Open the parent without following symlinks anywhere along the way.
    const int pfd = Fs::openDirNoFollow(parent);
    if (pfd < 0)
        return errno == ENOENT ? Outcome::Missing : Outcome::Failed;
    struct stat st;
    if (::fstatat(pfd, name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0) {
        const int err = errno;
        ::close(pfd);
        return err == ENOENT ? Outcome::Missing : Outcome::Failed;
    }
    const FileId now = FileId::fromStat(st);
    if (!now.unchanged(item.id)) {
        ::close(pfd);
        return Outcome::Changed;
    }

    Outcome result = Outcome::Failed;
    if (item.contentsOnly) {
        // Empty the folder in place (always a real delete: emptying the trash, caches).
        const int dfd = ::openat(pfd, name.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        struct stat st2;
        if (dfd >= 0 && ::fstat(dfd, &st2) == 0 && FileId::fromStat(st2).sameObject(now)) {
            const Fs::RemoveStats s = Fs::removeContents(dfd, now.dev, cancel);
            *freed = s.freed;
            result = s.failures == 0 ? Outcome::Done : Outcome::Failed;
        }
        if (dfd >= 0)
            ::close(dfd);
    } else if (mode == RemoveMode::Trash) {
        if (Trash::moveToTrash(pfd, name, item.path, now.dev, homeTrashDir) == Trash::Result::Moved) {
            *freed = item.bytes;
            result = Outcome::Done;
        }
    } else {
        const Fs::RemoveStats s = Fs::removeAt(pfd, name.constData(), now.dev, cancel);
        *freed = s.freed;
        result = s.failures == 0 && s.removed > 0 ? Outcome::Done : Outcome::Failed;
    }
    ::close(pfd);
    return result;
}
} // namespace

RemoveReport Remover::remove(const QVector<CleanItem> &items, RemoveMode mode, const SafePath::Policy &policy,
                             const QByteArray &homeTrashDir, const CancelFlag *cancel, std::atomic<int> *progress)
{
    RemoveReport r;
    for (const CleanItem &item : items) {
        if (cancel && cancel->load()) {
            r.cancelled = true;
            break;
        }
        qint64 freed = 0;
        switch (removeOne(item, mode, policy, homeTrashDir, cancel, &freed)) {
        case Outcome::Done: ++r.done; break;
        case Outcome::Changed: ++r.changed; break;
        case Outcome::Missing: ++r.missing; break;
        case Outcome::Refused: ++r.refused; r.failedPaths.append(item.path); break;
        case Outcome::Failed: ++r.failed; r.failedPaths.append(item.path); break;
        }
        r.freed += freed;
        if (progress)
            progress->fetch_add(1);
    }
    return r;
}
