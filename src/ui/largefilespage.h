// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include "core/largefiles.h"
#include "core/remover.h"
#include "toolpage.h"

class QComboBox;
class QCheckBox;

// Removing found files (moving them to the trash, or deleting) is shared with the
// Duplicates and Leftovers pages.
class FileListPage : public ToolPage
{
    Q_OBJECT
public:
    using ToolPage::ToolPage;

protected:
    // Adds Open Folder, Move to Trash and Delete to the footer.
    void addRemoveButtons();
    // The items to remove for the checked rows, with a line per item for the confirmation.
    virtual QVector<CleanItem> selectedItems(QStringList *lines) const = 0;
    virtual QByteArray pathOfRow(QTreeWidgetItem *row) const = 0;
    // Called on the worker thread before removing; may drop items (Duplicates checks the kept copies).
    virtual QVector<CleanItem> verifyBeforeRemoving(const QVector<CleanItem> &items, CancelFlag *) const { return items; }
    // After removing: drop rows that are gone.
    virtual void afterRemoving(const RemoveReport &report, RemoveMode mode);
    virtual QList<QByteArray> extraRoots() const { return {folder()}; }
    virtual void removeSelected(RemoveMode mode);
    void pruneGoneRows();
    virtual bool topRowObsolete(QTreeWidgetItem *top) const;
    void updateSummary() override;

    PillButton *m_openFolder = nullptr;
};

class LargeFilesPage : public FileListPage
{
    Q_OBJECT
public:
    explicit LargeFilesPage(Settings *settings, QWidget *parent = nullptr);
    void startScan() override;

protected:
    QVector<CleanItem> selectedItems(QStringList *lines) const override;
    QByteArray pathOfRow(QTreeWidgetItem *row) const override;
    bool autoScan() const override { return false; }
    qint64 reclaimable(int *items) const override;

private:
    QVector<FoundFile> m_files;
    QComboBox *m_size;
    QComboBox *m_age;
    QCheckBox *m_hidden;
};
