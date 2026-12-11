// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "fsutil.h"
#include "dc-patterns.h"

#include <QFile>
#include <QSet>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

FileId FileId::fromStat(const struct stat &st)
{
    FileId id;
    id.dev = quint64(st.st_dev);
    id.ino = quint64(st.st_ino);
    id.size = qint64(st.st_size);
    id.usage = qint64(st.st_blocks) * 512;
    id.mtimeNs = qint64(st.st_mtim.tv_sec) * 1000000000LL + st.st_mtim.tv_nsec;
    id.mode = st.st_mode;
    id.uid = st.st_uid;
    id.nlink = quint32(st.st_nlink);
    return id;
}

QByteArray Fs::encode(const QString &path) { return QFile::encodeName(path); }
QString Fs::decode(const QByteArray &path) { return QFile::decodeName(path); }

FileId Fs::lstatId(const QByteArray &path)
{
    struct stat st;
    if (path.isEmpty() || ::lstat(path.constData(), &st) != 0)
        return {};
    return FileId::fromStat(st);
}

QByteArray Fs::clean(const QByteArray &path)
{
    if (!path.startsWith('/') || path.contains('\0'))
        return {};
    if (path == "/")
        return path;
    QByteArray p = path;
    if (p.endsWith('/'))
        p.chop(1);
    const QList<QByteArray> parts = p.mid(1).split('/');
    for (const QByteArray &c : parts)
        if (c.isEmpty() || c == "." || c == "..")
            return {};
    return p;
}

QByteArray Fs::canonical(const QByteArray &path)
{
    char *r = ::realpath(path.constData(), nullptr);
    if (!r)
        return {};
    QByteArray out(r);
    ::free(r);
    return out;
}

bool Fs::isWithin(const QByteArray &path, const QByteArray &root)
{
    if (path.isEmpty() || root.isEmpty())
        return false;
    if (root == "/")
        return path.startsWith('/');
    return path == root || (path.startsWith(root) && path.at(root.size()) == '/');
}

bool Fs::splitParent(const QByteArray &path, QByteArray *parent, QByteArray *name)
{
    const QByteArray c = clean(path);
    if (c.isEmpty() || c == "/")
        return false;
    const int slash = c.lastIndexOf('/');
    *parent = slash == 0 ? QByteArray("/") : c.left(slash);
    *name = c.mid(slash + 1);
    return !name->isEmpty();
}

int Fs::openDirNoFollow(const QByteArray &absPath)
{
    const QByteArray p = clean(absPath);
    if (p.isEmpty())
        return -1;
    int fd = ::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (p == "/")
        return fd;
    const QList<QByteArray> parts = p.mid(1).split('/');
    for (const QByteArray &c : parts) {
        if (fd < 0)
            return -1;
        const int next = ::openat(fd, c.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        ::close(fd);
        fd = next;
    }
    return fd;
}

namespace {
struct InodeKey
{
    quint64 dev, ino;
    bool operator==(const InodeKey &o) const { return dev == o.dev && ino == o.ino; }
};
inline uint qHash(const InodeKey &k, uint seed = 0) { return ::qHash(k.ino ^ (k.dev << 32), seed); }

bool cancelled(const CancelFlag *c) { return c && c->load(std::memory_order_relaxed); }

qint64 usageAt(int dirfd, quint64 dev, int depth, const CancelFlag *cancel, QSet<InodeKey> &seen, qint64 *files)
{
    if (depth > 256 || cancelled(cancel))
        return 0;
    const int dup = ::fcntl(dirfd, F_DUPFD_CLOEXEC, 3);
    if (dup < 0)
        return 0;
    DIR *d = ::fdopendir(dup);
    if (!d) {
        ::close(dup);
        return 0;
    }
    qint64 total = 0;
    while (struct dirent *e = ::readdir(d)) {
        if (dc_bad_name(e->d_name))
            continue;
        struct stat st;
        if (::fstatat(dirfd, e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0 || quint64(st.st_dev) != dev)
            continue;
        if (st.st_nlink > 1 && !S_ISDIR(st.st_mode)) {
            const InodeKey k{quint64(st.st_dev), quint64(st.st_ino)};
            if (seen.contains(k))
                continue;
            seen.insert(k);
        }
        total += qint64(st.st_blocks) * 512;
        if (S_ISDIR(st.st_mode)) {
            const int sub = ::openat(dirfd, e->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (sub >= 0) {
                total += usageAt(sub, dev, depth + 1, cancel, seen, files);
                ::close(sub);
            }
        } else if (files) {
            ++*files;
        }
        if (cancelled(cancel))
            break;
    }
    ::closedir(d);
    return total;
}

Fs::RemoveStats removeContentsImpl(int dirfd, quint64 dev, const CancelFlag *cancel, int depth);

Fs::RemoveStats removeAtImpl(int dirfd, const char *name, quint64 dev, const CancelFlag *cancel, int depth)
{
    Fs::RemoveStats s;
    if (dc_bad_name(name))
        return s;
    struct stat st;
    if (::fstatat(dirfd, name, &st, AT_SYMLINK_NOFOLLOW) != 0) {
        if (errno != ENOENT)
            ++s.failures;
        return s;
    }
    if (quint64(st.st_dev) != dev) {
        ++s.failures; // a mount point: never delete across file systems
        return s;
    }
    if (S_ISDIR(st.st_mode)) {
        if (depth > 256) {
            ++s.failures;
            return s;
        }
        const int sub = ::openat(dirfd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (sub < 0) {
            ++s.failures;
            return s;
        }
        // Re-check that what we opened is what we stat'ed.
        struct stat st2;
        if (::fstat(sub, &st2) != 0 || st2.st_ino != st.st_ino || st2.st_dev != st.st_dev) {
            ::close(sub);
            ++s.failures;
            return s;
        }
        const Fs::RemoveStats inner = removeContentsImpl(sub, dev, cancel, depth + 1);
        ::close(sub);
        s.freed += inner.freed;
        s.removed += inner.removed;
        s.failures += inner.failures;
        if (inner.failures == 0 && !cancelled(cancel)) {
            if (::unlinkat(dirfd, name, AT_REMOVEDIR) == 0) {
                s.freed += qint64(st.st_blocks) * 512;
                ++s.removed;
            } else {
                ++s.failures;
            }
        }
        return s;
    }
    if (::unlinkat(dirfd, name, 0) == 0) {
        // A hard-linked file frees nothing until its last name goes.
        if (st.st_nlink <= 1)
            s.freed += qint64(st.st_blocks) * 512;
        ++s.removed;
    } else if (errno != ENOENT) {
        ++s.failures;
    }
    return s;
}

Fs::RemoveStats removeContentsImpl(int dirfd, quint64 dev, const CancelFlag *cancel, int depth)
{
    Fs::RemoveStats s;
    const int dup = ::fcntl(dirfd, F_DUPFD_CLOEXEC, 3);
    if (dup < 0) {
        ++s.failures;
        return s;
    }
    DIR *d = ::fdopendir(dup);
    if (!d) {
        ::close(dup);
        ++s.failures;
        return s;
    }
    // Collect names first: deleting while readdir() iterates can skip entries.
    QList<QByteArray> names;
    while (struct dirent *e = ::readdir(d))
        if (!dc_bad_name(e->d_name))
            names.append(QByteArray(e->d_name));
    ::closedir(d);
    for (const QByteArray &n : names) {
        if (cancelled(cancel))
            break;
        const Fs::RemoveStats r = removeAtImpl(dirfd, n.constData(), dev, cancel, depth);
        s.freed += r.freed;
        s.removed += r.removed;
        s.failures += r.failures;
    }
    return s;
}
} // namespace

qint64 Fs::usage(const QByteArray &path, const CancelFlag *cancel, qint64 *files)
{
    struct stat st;
    if (::lstat(path.constData(), &st) != 0)
        return 0;
    if (!S_ISDIR(st.st_mode)) {
        if (files)
            ++*files;
        return qint64(st.st_blocks) * 512;
    }
    const int fd = openDirNoFollow(path);
    if (fd < 0)
        return 0;
    QSet<InodeKey> seen;
    const qint64 total = qint64(st.st_blocks) * 512 + usageAt(fd, quint64(st.st_dev), 0, cancel, seen, files);
    ::close(fd);
    return total;
}

Fs::RemoveStats Fs::removeAt(int dirfd, const char *name, quint64 dev, const CancelFlag *cancel)
{
    return removeAtImpl(dirfd, name, dev, cancel, 0);
}

Fs::RemoveStats Fs::removeContents(int dirfd, quint64 dev, const CancelFlag *cancel)
{
    return removeContentsImpl(dirfd, dev, cancel, 0);
}

void Fs::lowerThreadPriority()
{
    const pid_t tid = pid_t(::syscall(SYS_gettid));
    // nice 10 for this thread only (Linux applies setpriority to a single TID).
    ::setpriority(PRIO_PROCESS, id_t(tid), 10);
#ifdef SYS_ioprio_set
    // IOPRIO_CLASS_IDLE (3) << IOPRIO_CLASS_SHIFT (13), for IOPRIO_WHO_PROCESS (1).
    ::syscall(SYS_ioprio_set, 1, int(tid), 3 << 13);
#endif
}
