// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include <QTimer>
#include <QTreeWidget>
#include <QWidget>

#include "core/safepath.h"

class Settings;
class Task;
class PillButton;
class QLabel;
class QHBoxLayout;
class Card;

// The user's home folder, canonical (symlinks resolved).
QByteArray homeCanonical();
// What may be deleted: the home folder, /tmp, /var/tmp and any folder the user chose to scan.
SafePath::Policy userPolicy(const QList<QByteArray> &extraRoots = {});

// A row in a results list that sorts numbers (sizes, dates) as numbers.
class ResultItem : public QTreeWidgetItem
{
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    static constexpr int SortRole = Qt::UserRole + 10;
    static constexpr int IndexRole = Qt::UserRole + 11;
    bool operator<(const QTreeWidgetItem &other) const override;
};

// The shared layout of the four tools: a title, a card of options with a Scan
// button, a progress line, the results list and a footer of actions.
class ToolPage : public QWidget
{
    Q_OBJECT
public:
    ToolPage(const QString &title, const QString &subtitle, Settings *settings, QWidget *parent = nullptr);

    // The page became visible: scans the first time, if it should.
    void activate();
    // Scans once in the background, for the Overview's cards, unless it already has.
    // Returns true if a scan started.
    bool measureQuietly();
    bool isBusy() const;
    // Busy with something the user started (not a background measurement).
    bool isBusyForUser() const { return isBusy() && !m_quiet; }
    virtual void startScan() = 0;

signals:
    void busyChanged(bool busy);
    // After each scan or clean-up: what the results hold. known is false when a scan was stopped.
    void measured(qint64 bytes, int items, bool known);

protected:
    QHBoxLayout *optionsRow() const { return m_options; }
    QTreeWidget *tree() const { return m_tree; }
    QHBoxLayout *footer() const { return m_footer; }
    Task *task() const { return m_task; }
    Settings *settings() const { return m_settings; }
    PillButton *scanButton() const { return m_scan; }

    void beginWork(const QString &what);  // shows the progress line, disables actions
    void endWork();
    void setSummary(const QString &text);
    void showResult(const QString &text, bool ok);
    void setEmptyText(const QString &text); // shown instead of an empty list
    void refreshEmptyState();
    virtual QString progressText() const;
    virtual void updateSummary() {}
    virtual bool autoScan() const { return true; }
    // What the current results could free, for the Overview (and how many items).
    virtual qint64 reclaimable(int *items) const = 0;
    void setActionsEnabled(bool on);
    QList<PillButton *> m_actions;          // disabled while busy or nothing is selected

    // Helpers for the results list.
    static QString dateText(qint64 secs);
    static ResultItem *addRow(QTreeWidgetItem *parent, QTreeWidget *tree, const QStringList &cols);
    static void setSize(QTreeWidgetItem *item, int column, qint64 bytes, bool upTo = false);
    QList<QTreeWidgetItem *> checkedLeaves() const;
    // Asks for a folder and checks it is not a system folder. Empty if cancelled.
    QString chooseFolder(const QString &current);
    // "Folder: ~/ [Change…]" in the options card, remembered per tool.
    void addFolderChooser(const QString &toolKey);
    QByteArray folder() const; // canonical, or empty if it is no longer valid
    QList<QByteArray> excludedFolders() const;

private:
    Settings *m_settings;
    Task *m_task;
    QHBoxLayout *m_options;
    PillButton *m_scan;
    QWidget *m_progressRow;
    QLabel *m_progress;
    PillButton *m_cancel;
    QTreeWidget *m_tree;
    class QStackedWidget *m_listStack;
    QLabel *m_empty;
    QLabel *m_summary;
    QLabel *m_result;
    QHBoxLayout *m_footer;
    QTimer m_poll;
    QString m_what;
    QString m_folder;
    QString m_folderKey;
    QLabel *m_folderLabel = nullptr;
    bool m_scannedOnce = false;
    bool m_quiet = false;
};
