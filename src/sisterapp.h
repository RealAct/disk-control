// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include <QString>

// Disk Control's side of the sister-app contract with Memory Control
// (docs/SISTER-APP.md in the memory-control repository).
namespace SisterApp {
// The modules Memory Control can ask for: disk-control --module=<name>
enum class Module { Overview, Junk, LargeFiles, Duplicates, Leftovers };
// Unknown or missing names open the overview, as the contract asks.
Module parseModule(const QString &name);
QString moduleName(Module m);

// Memory Control, opened from the sidebar, the Overview and the tray.
QString memoryControlPath(); // absolute path, or empty when not installed
enum class Result { Launched, NotInstalled, Failed };
Result launchMemoryControl();
QString memoryControlDownloadUrl();
}
