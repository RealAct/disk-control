// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
#pragma once
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net

// "Launch at login" via the XDG autostart spec (~/.config/autostart).
namespace Autostart {
bool isEnabled();
bool setEnabled(bool on);
}
