// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include "core/leftovers.h"
#include "largefilespage.h"

class QCheckBox;
class Privileged;

class LeftoversPage : public FileListPage
{
    Q_OBJECT
public:
    LeftoversPage(Settings *settings, Privileged *priv, QWidget *parent = nullptr);
    void startScan() override;

protected:
    QVector<CleanItem> selectedItems(QStringList *lines) const override;
    QByteArray pathOfRow(QTreeWidgetItem *row) const override;
    void afterRemoving(const RemoveReport &report, RemoveMode mode) override;
    QList<QByteArray> extraRoots() const override { return {}; }
    void updateSummary() override;
    void removeSelected(RemoveMode mode) override;
    qint64 reclaimable(int *items) const override;

private:
    void runPurge();
    void populate();
    bool purgeSelected() const;

    Privileged *m_priv;
    QVector<Leftover> m_found;
    QStringList m_configOnly;
    QCheckBox *m_unmatched;
    QTreeWidgetItem *m_purgeRow = nullptr;
};
