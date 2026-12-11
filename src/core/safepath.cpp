// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "safepath.h"
#include "fsutil.h"

#include <QFile>

namespace {
const char *const kSystemRoots[] = {"/bin", "/boot", "/dev", "/efi", "/etc", "/lib", "/lib32", "/lib64", "/libx32",
                                    "/lost+found", "/opt", "/proc", "/root", "/run", "/sbin", "/snap", "/srv",
                                    "/sys", "/usr", "/var", nullptr};
// Inside the system roots, but holding users' own files.
const char *const kUserAreas[] = {"/var/tmp", "/run/media", nullptr};
}

bool SafePath::isSystemPath(const QByteArray &p)
{
    if (p.isEmpty() || p == "/")
        return true;
    for (int i = 0; kUserAreas[i]; ++i)
        if (Fs::isWithin(p, kUserAreas[i]) && p != kUserAreas[i])
            return false;
    for (int i = 0; kSystemRoots[i]; ++i)
        if (Fs::isWithin(p, kSystemRoots[i]))
            return true;
    return false;
}

QByteArray SafePath::scanRoot(const QString &path, RootError *error)
{
    auto fail = [error](RootError e) {
        if (error)
            *error = e;
        return QByteArray();
    };
    const QByteArray c = Fs::canonical(QFile::encodeName(path));
    if (c.isEmpty())
        return fail(RootError::Missing);
    if (!Fs::lstatId(c).isDir())
        return fail(RootError::NotFolder);
    if (isSystemPath(c))
        return fail(RootError::System);
    if (error)
        *error = RootError::None;
    return c;
}

SafePath::Policy SafePath::defaultPolicy(const QByteArray &home, const QList<QByteArray> &userDirs)
{
    Policy p;
    p.home = home;
    p.allowedRoots = {home, QByteArrayLiteral("/tmp"), QByteArrayLiteral("/var/tmp")};
    for (const char *rel : {"/.config", "/.local", "/.local/share", "/.local/share/Trash", "/.local/share/Trash/files",
                            "/.local/share/Trash/info", "/.local/share/applications", "/.local/bin", "/.cache",
                            "/.var", "/.var/app", "/.ssh", "/.gnupg", "/.pki", "/.mozilla", "/Desktop", "/Documents",
                            "/Downloads", "/Music", "/Pictures", "/Videos", "/Templates", "/Public"})
        p.protectedPaths.append(home + rel);
    for (const QByteArray &d : userDirs)
        if (!d.isEmpty())
            p.protectedPaths.append(d);
    return p;
}

bool SafePath::mayDelete(const QByteArray &path, const Policy &policy)
{
    const QByteArray p = Fs::clean(path);
    if (p.isEmpty() || p == "/" || policy.home.isEmpty())
        return false;
    // Never the home folder, nor any folder that contains it.
    if (Fs::isWithin(policy.home, p))
        return false;
    for (const QByteArray &prot : policy.protectedPaths)
        if (p == prot)
            return false;
    bool inside = false;
    for (const QByteArray &root : policy.allowedRoots)
        if (Fs::isWithin(p, root) && p != root)
            inside = true;
    if (!inside)
        return false;
    // Outside the user areas, the operating system's folders are off limits.
    if (isSystemPath(p) && !Fs::isWithin(p, "/var/tmp"))
        return false;
    return true;
}

bool SafePath::mayEmpty(const QByteArray &path, const Policy &policy)
{
    const QByteArray p = Fs::clean(path);
    if (p.isEmpty() || p == "/" || policy.home.isEmpty() || Fs::isWithin(policy.home, p))
        return false;
    bool inside = false;
    for (const QByteArray &root : policy.allowedRoots)
        if (Fs::isWithin(p, root) && p != root)
            inside = true;
    return inside && (!isSystemPath(p) || Fs::isWithin(p, "/var/tmp"));
}
