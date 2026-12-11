// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
//
// Where Disk Control may look and what it may delete. Every path that reaches
// the remover is checked here first, independently of how it was found.
#pragma once
#include <QByteArray>
#include <QList>
#include <QString>

namespace SafePath {
// The operating system's own folders (/usr, /etc, /var...) and the root folder.
// /tmp and /var/tmp are not included: their files belong to users.
bool isSystemPath(const QByteArray &cleanPath);

enum class RootError { None, Missing, NotFolder, System };
// Checks a folder the user chose to scan and returns its canonical path,
// or empty with the reason in *error.
QByteArray scanRoot(const QString &path, RootError *error = nullptr);

// Folders that are never deleted themselves (their contents may be):
// the home folder and its parents, ~/.config, ~/.local/share, ~/.cache, the
// trash, the user's Documents/Downloads/... folders, ~/.ssh and ~/.gnupg.
struct Policy
{
    QByteArray home;                 // canonical home folder
    QList<QByteArray> allowedRoots;  // deletion only happens inside these
    QList<QByteArray> protectedPaths; // extra paths never deleted themselves
};
Policy defaultPolicy(const QByteArray &home, const QList<QByteArray> &userDirs = {});
// True when path may be deleted under the policy.
bool mayDelete(const QByteArray &path, const Policy &policy);
// True when what is inside path may be deleted (the folder itself stays). Allows the
// protected folders (the trash, thumbnails...) but never the home folder or above.
bool mayEmpty(const QByteArray &path, const Policy &policy);
}
