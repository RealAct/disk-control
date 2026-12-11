// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
//
// Low-level, symlink-safe file system helpers. Paths are raw bytes (QByteArray),
// exactly as the kernel sees them, so names that are not valid UTF-8 survive.
#pragma once
#include <QByteArray>
#include <QString>
#include <atomic>
#include <sys/stat.h>

// Who a file is: enough to notice that it changed, or was replaced, between the
// scan and the moment it is deleted.
struct FileId
{
    quint64 dev = 0;
    quint64 ino = 0;
    qint64 size = 0;    // apparent size (st_size)
    qint64 usage = 0;   // space on disk (st_blocks * 512)
    qint64 mtimeNs = 0; // modification time, ns since the epoch
    quint32 mode = 0;
    quint32 uid = 0;
    quint32 nlink = 0;

    static FileId fromStat(const struct stat &st);
    bool valid() const { return ino != 0; }
    bool isDir() const { return S_ISDIR(mode); }
    bool isRegular() const { return S_ISREG(mode); }
    qint64 mtimeSecs() const { return mtimeNs / 1000000000LL; }
    // The same inode, of the same type.
    bool sameObject(const FileId &o) const
    {
        return valid() && dev == o.dev && ino == o.ino && (mode & S_IFMT) == (o.mode & S_IFMT);
    }
    // The same object and, for files, the same size and modification time. A directory's
    // own timestamps change whenever an entry does, so only its identity counts.
    bool unchanged(const FileId &o) const
    {
        return sameObject(o) && (isDir() || (size == o.size && mtimeNs == o.mtimeNs));
    }
};

using CancelFlag = std::atomic<bool>;

namespace Fs {
QByteArray encode(const QString &path);
QString decode(const QByteArray &path);

// lstat(): never follows a final symlink. Invalid FileId if it does not exist.
FileId lstatId(const QByteArray &path);

// An absolute path with no ".", ".." or empty components and no trailing slash,
// or an empty array if the path is not like that. Does not touch the disk.
QByteArray clean(const QByteArray &path);
// realpath(), or empty.
QByteArray canonical(const QByteArray &path);
// True when path equals root or lies below it (both must be clean()).
bool isWithin(const QByteArray &path, const QByteArray &root);
bool splitParent(const QByteArray &path, QByteArray *parent, QByteArray *name);

// Opens a directory by absolute path one component at a time with O_NOFOLLOW,
// so a symlink anywhere in the path makes it fail. Returns an fd or -1.
int openDirNoFollow(const QByteArray &absPath);

// Disk usage of a file or directory tree, never following symlinks or leaving
// its file system. Hard-linked files are counted once.
qint64 usage(const QByteArray &path, const CancelFlag *cancel = nullptr, qint64 *files = nullptr);

struct RemoveStats
{
    qint64 freed = 0;
    int removed = 0;
    int failures = 0;
};
// Deletes dirfd/name (a file, symlink or whole directory tree). Never follows a
// symlink and never enters another file system (dev).
RemoveStats removeAt(int dirfd, const char *name, quint64 dev, const CancelFlag *cancel);
// Deletes everything inside the open directory dirfd, keeping the directory.
RemoveStats removeContents(int dirfd, quint64 dev, const CancelFlag *cancel);

// Scans and hashing run at idle I/O priority and a lower CPU priority, so the
// desktop stays responsive. Applies to the calling thread only.
void lowerThreadPriority();
}
