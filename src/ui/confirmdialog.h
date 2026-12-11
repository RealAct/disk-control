// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include <QDialog>
#include <QStringList>

// Shows exactly what is about to be removed, and how, before anything happens.
// Cancel is the default button.
class ConfirmDialog : public QDialog
{
    Q_OBJECT
public:
    static bool ask(QWidget *parent, const QString &title, const QString &message, const QStringList &items,
                    const QString &action, bool danger);

private:
    ConfirmDialog(QWidget *parent, const QString &title, const QString &message, const QStringList &items,
                  const QString &action, bool danger);
};
