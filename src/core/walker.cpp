// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "walker.h"
#include "dc-patterns.h"
#include "safepath.h"

#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

namespace {
struct Ctx
{
    const WalkOptions &o;
    const std::function<void(const QByteArray &, const FileId &)> &cb;
    quint64 rootDev;
    bool cancelled() const { return o.cancel && o.cancel->load(std::memory_order_relaxed); }
};

void walkDir(Ctx &c, int dirfd, const QByteArray &path, int depth)
{
    const int dup = ::fcntl(dirfd, F_DUPFD_CLOEXEC, 3);
    if (dup < 0)
        return;
    DIR *d = ::fdopendir(dup);
    if (!d) {
        ::close(dup);
        return;
    }
    while (struct dirent *e = ::readdir(d)) {
        if (c.cancelled())
            break;
        const char *name = e->d_name;
        if (dc_bad_name(name) || (c.o.skipHidden && name[0] == '.'))
            continue;
        // d_type spares a stat() for symlinks and other special files.
        if (e->d_type == DT_LNK || e->d_type == DT_SOCK || e->d_type == DT_FIFO || e->d_type == DT_CHR
            || e->d_type == DT_BLK)
            continue;
        struct stat st;
        if (::fstatat(dirfd, name, &st, AT_SYMLINK_NOFOLLOW) != 0)
            continue;
        const QByteArray child = path == "/" ? path + name : path + '/' + name;
        if (S_ISDIR(st.st_mode)) {
            if (depth >= c.o.maxDepth)
                continue;
            if (c.o.sameFileSystem && quint64(st.st_dev) != c.rootDev)
                continue;
            if (c.o.exclude.contains(child) || (!c.o.systemFolders && SafePath::isSystemPath(child)))
                continue;
            if (c.o.skipDir && c.o.skipDir(name))
                continue;
            const int sub = ::openat(dirfd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (sub < 0)
                continue;
            walkDir(c, sub, child, depth + 1);
            ::close(sub);
        } else if (S_ISREG(st.st_mode)) {
            if (c.o.filesSeen)
                c.o.filesSeen->fetch_add(1, std::memory_order_relaxed);
            c.cb(child, FileId::fromStat(st));
        }
    }
    ::closedir(d);
}
} // namespace

void walkFiles(const QByteArray &root, const WalkOptions &options,
               const std::function<void(const QByteArray &path, const FileId &id)> &onFile)
{
    const QByteArray r = Fs::clean(root);
    if (r.isEmpty())
        return;
    const int fd = Fs::openDirNoFollow(r);
    if (fd < 0)
        return;
    struct stat st;
    if (::fstat(fd, &st) == 0) {
        Ctx c{options, onFile, quint64(st.st_dev)};
        walkDir(c, fd, r, 0);
    }
    ::close(fd);
}
