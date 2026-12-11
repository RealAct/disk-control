// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include <QString>

namespace Format {
// Human-readable size from bytes, e.g. "9.8 GB" (binary units, as desktop tools show them).
QString bytes(qint64 bytes, int precision = 1);
QString percent(double fraction);
}
