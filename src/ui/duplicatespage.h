// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include "core/duplicates.h"
#include "largefilespage.h"

class QComboBox;
class QCheckBox;

class DuplicatesPage : public FileListPage
{
    Q_OBJECT
public:
    explicit DuplicatesPage(Settings *settings, QWidget *parent = nullptr);
    void startScan() override;

protected:
    QVector<CleanItem> selectedItems(QStringList *lines) const override;
    QByteArray pathOfRow(QTreeWidgetItem *row) const override;
    QVector<CleanItem> verifyBeforeRemoving(const QVector<CleanItem> &items, CancelFlag *cancel) const override;
    bool topRowObsolete(QTreeWidgetItem *top) const override;
    QString progressText() const override;
    bool autoScan() const override { return false; }
    qint64 reclaimable(int *items) const override;

private:
    void autoSelect();
    void onItemChanged(QTreeWidgetItem *item, int column);

    QVector<DuplicateGroup> m_groups;
    QComboBox *m_minSize;
    QComboBox *m_keep;
    QCheckBox *m_hidden;
    static constexpr int GroupRole = Qt::UserRole + 12;
};
