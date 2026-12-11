// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
//
// Moving files to the trash, as the freedesktop.org Trash specification
// describes, so Deepin's file manager (and any other) can restore them.
#pragma once
#include <QByteArray>

namespace Trash {
// $XDG_DATA_HOME/Trash, by default ~/.local/share/Trash.
QByteArray homeTrash();

enum class Result { Moved, NoTrash, Failed };
// Moves parentfd/name, whose absolute path is absPath and which lives on file
// system dev, to the home trash when it is on the same disk, or to the
// .Trash-<uid> folder at the top of its own disk otherwise. Never copies.
Result moveToTrash(int parentfd, const QByteArray &name, const QByteArray &absPath, quint64 dev,
                   const QByteArray &homeTrashDir);
}
