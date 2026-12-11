// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include <QDialog>

class Settings;

class OptionsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit OptionsDialog(Settings *settings, QWidget *parent = nullptr);
};
