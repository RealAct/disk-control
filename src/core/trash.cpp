// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "trash.h"
#include "fsutil.h"

#include <QDateTime>
#include <QDir>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

namespace {
// Opens (creating it 0700 if needed) the folder name inside dirfd, refusing symlinks
// and folders owned by someone else.
int openOwnDir(int dirfd, const char *name, bool create)
{
    if (create && ::mkdirat(dirfd, name, 0700) != 0 && errno != EEXIST)
        return -1;
    const int fd = ::openat(dirfd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
        return -1;
    struct stat st;
    if (::fstat(fd, &st) != 0 || st.st_uid != ::geteuid()) {
        ::close(fd);
        return -1;
    }
    return fd;
}

// The top folder of the file system that path is on (its mount point).
QByteArray mountTop(const QByteArray &path, quint64 dev)
{
    QByteArray top = path;
    QByteArray parent, name;
    while (Fs::splitParent(top, &parent, &name)) {
        const FileId id = Fs::lstatId(parent);
        if (!id.valid() || id.dev != dev)
            break;
        top = parent;
    }
    return top;
}

bool writeAll(int fd, const QByteArray &data)
{
    qint64 done = 0;
    while (done < data.size()) {
        const ssize_t n = ::write(fd, data.constData() + done, size_t(data.size() - done));
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return false;
        }
        done += n;
    }
    return true;
}
} // namespace

QByteArray Trash::homeTrash()
{
    QByteArray data = qgetenv("XDG_DATA_HOME");
    if (Fs::clean(data).isEmpty())
        data = QFile::encodeName(QDir::homePath()) + "/.local/share";
    return data + "/Trash";
}

Trash::Result Trash::moveToTrash(int parentfd, const QByteArray &name, const QByteArray &absPath, quint64 dev,
                                 const QByteArray &homeTrashDir)
{
    // 1. Pick the trash on the same disk, so the move is a rename and never a copy.
    QByteArray trashDir, pathInInfo;
    int trashFd = -1;
    QByteArray tParent, tName;
    const FileId homeTrashId = Fs::lstatId(homeTrashDir);
    const FileId homeDataId = Fs::splitParent(homeTrashDir, &tParent, &tName) ? Fs::lstatId(tParent) : FileId();
    if ((homeTrashId.valid() && homeTrashId.dev == dev) || (!homeTrashId.valid() && homeDataId.valid() && homeDataId.dev == dev)) {
        const int parentDir = Fs::openDirNoFollow(tParent);
        if (parentDir >= 0) {
            trashFd = openOwnDir(parentDir, tName.constData(), true);
            ::close(parentDir);
        }
        // Percent-encode the raw bytes, so names that are not UTF-8 survive too.
        pathInInfo = absPath.toPercentEncoding("/");
    } else {
        const QByteArray top = mountTop(absPath, dev);
        if (top.isEmpty() || top == "/")
            return Result::NoTrash; // never litter the root file system
        const int topFd = Fs::openDirNoFollow(top);
        if (topFd < 0)
            return Result::NoTrash;
        const QByteArray own = ".Trash-" + QByteArray::number(::geteuid());
        trashFd = openOwnDir(topFd, own.constData(), true);
        ::close(topFd);
        pathInInfo = absPath.mid(top.size() + 1).toPercentEncoding("/");
    }
    if (trashFd < 0)
        return Result::NoTrash;
    const int filesFd = openOwnDir(trashFd, "files", true);
    const int infoFd = openOwnDir(trashFd, "info", true);
    ::close(trashFd);
    if (filesFd < 0 || infoFd < 0) {
        if (filesFd >= 0) ::close(filesFd);
        if (infoFd >= 0) ::close(infoFd);
        return Result::NoTrash;
    }

    // 2. Reserve a unique name by creating its .trashinfo with O_EXCL (as the spec asks).
    QByteArray base = name.left(200);
    QByteArray infoName;
    int infoFile = -1;
    for (int i = 1; i < 10000 && infoFile < 0; ++i) {
        const QByteArray candidate = i == 1 ? base : base + '.' + QByteArray::number(i);
        // A leftover in files/ without info still blocks the name.
        struct stat st;
        if (::fstatat(filesFd, candidate.constData(), &st, AT_SYMLINK_NOFOLLOW) == 0)
            continue;
        infoName = candidate + ".trashinfo";
        infoFile = ::openat(infoFd, infoName.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (infoFile < 0 && errno != EEXIST)
            break;
        if (infoFile >= 0)
            base = candidate;
    }
    if (infoFile < 0) {
        ::close(filesFd);
        ::close(infoFd);
        return Result::Failed;
    }
    const QByteArray info = "[Trash Info]\nPath=" + pathInInfo + "\nDeletionDate="
                            + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-ddThh:mm:ss")).toLatin1() + '\n';
    const bool written = writeAll(infoFile, info);
    ::close(infoFile);

    // 3. Move it. On any failure take the reservation back.
    Result r = Result::Failed;
    if (written && ::renameat(parentfd, name.constData(), filesFd, base.constData()) == 0)
        r = Result::Moved;
    else
        ::unlinkat(infoFd, infoName.constData(), 0);
    ::close(filesFd);
    ::close(infoFd);
    return r;
}
