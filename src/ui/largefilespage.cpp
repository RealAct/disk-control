// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "largefilespage.h"
#include "confirmdialog.h"
#include "core/format.h"
#include "core/trash.h"
#include "settings.h"
#include "task.h"
#include "widgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QUrl>
#include <memory>

// ---- FileListPage -------------------------------------------------------------

void FileListPage::addRemoveButtons()
{
    m_openFolder = new PillButton(tr("Open Folder"));
    m_openFolder->setToolTip(tr("Show the selected file in the file manager."));
    connect(m_openFolder, &QAbstractButton::clicked, this, [this] {
        QTreeWidgetItem *row = tree()->currentItem();
        const QByteArray p = row ? pathOfRow(row) : QByteArray();
        if (p.isEmpty())
            return;
        QByteArray parent, name;
        if (Fs::splitParent(p, &parent, &name))
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFile::decodeName(parent)));
    });
    connect(tree(), &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *cur) {
        m_openFolder->setEnabled(cur && !pathOfRow(cur).isEmpty());
    });
    m_openFolder->setEnabled(false);
    auto *trash = new PillButton(tr("Move to Trash"), PillButton::Primary);
    trash->setToolTip(tr("You can restore them from the trash until you empty it."));
    connect(trash, &QAbstractButton::clicked, this, [this] { removeSelected(RemoveMode::Trash); });
    auto *del = new PillButton(tr("Delete"), PillButton::Danger);
    del->setToolTip(tr("Delete permanently. This cannot be undone."));
    connect(del, &QAbstractButton::clicked, this, [this] { removeSelected(RemoveMode::Delete); });
    footer()->addWidget(m_openFolder);
    footer()->addWidget(trash);
    footer()->addWidget(del);
    m_actions = {trash, del};
}

void FileListPage::updateSummary()
{
    QStringList lines;
    const QVector<CleanItem> items = selectedItems(&lines);
    qint64 total = 0;
    for (const CleanItem &i : items)
        total += i.bytes;
    if (tree()->topLevelItemCount() == 0)
        setSummary(QString());
    else
        setSummary(items.isEmpty() ? tr("Nothing selected")
                                   : tr("%n selected (%1)", nullptr, int(items.size())).arg(Format::bytes(total)));
    setActionsEnabled(!items.isEmpty());
}

void FileListPage::removeSelected(RemoveMode mode)
{
    QStringList lines;
    const QVector<CleanItem> items = selectedItems(&lines);
    if (items.isEmpty())
        return;
    qint64 total = 0;
    for (const CleanItem &i : items)
        total += i.bytes;
    const bool trash = mode == RemoveMode::Trash;
    const QString title = trash ? tr("Move to the trash?") : tr("Delete permanently?");
    const QString msg = trash
        ? tr("%n item(s) (%1) will be moved to the trash. You can restore them from there until you empty it.",
             nullptr, int(items.size())).arg(Format::bytes(total))
        : tr("%n item(s) (%1) will be deleted permanently. This cannot be undone.", nullptr, int(items.size()))
              .arg(Format::bytes(total));
    if (!ConfirmDialog::ask(window(), title, msg, lines, trash ? tr("Move to Trash") : tr("Delete"), !trash))
        return;

    beginWork(trash ? tr("Moving to the trash") : tr("Deleting"));
    auto report = std::make_shared<RemoveReport>();
    const SafePath::Policy policy = userPolicy(extraRoots());
    const QByteArray homeTrash = Trash::homeTrash();
    task()->run(
        [this, items, mode, policy, homeTrash, report](Task *t) {
            const QVector<CleanItem> checked = verifyBeforeRemoving(items, &t->cancelFlag);
            *report = Remover::remove(checked, mode, policy, homeTrash, &t->cancelFlag, &t->items);
            report->changed += int(items.size() - checked.size());
        },
        [this, report, mode] {
            afterRemoving(*report, mode);
            endWork();
        });
}

void FileListPage::afterRemoving(const RemoveReport &r, RemoveMode mode)
{
    pruneGoneRows();
    QString text = mode == RemoveMode::Trash ? tr("Moved %n item(s) (%1) to the trash.", nullptr, r.done).arg(Format::bytes(r.freed))
                                             : tr("Deleted %n item(s), %1 freed.", nullptr, r.done).arg(Format::bytes(r.freed));
    if (r.changed)
        text += QLatin1Char(' ') + tr("%n item(s) changed since the scan and were left alone.", nullptr, r.changed);
    if (r.failed + r.refused) {
        text += QLatin1Char(' ');
        text += mode == RemoveMode::Trash
                    ? tr("%n item(s) could not be moved to the trash (no trash on that disk, or no permission).", nullptr, r.failed + r.refused)
                    : tr("%n item(s) could not be deleted (no permission).", nullptr, r.failed + r.refused);
    }
    showResult(text, r.failed + r.refused == 0);
}

void FileListPage::pruneGoneRows()
{
    QSignalBlocker block(tree());
    for (int i = tree()->topLevelItemCount() - 1; i >= 0; --i) {
        QTreeWidgetItem *top = tree()->topLevelItem(i);
        for (int k = top->childCount() - 1; k >= 0; --k) {
            const QByteArray p = pathOfRow(top->child(k));
            if (!p.isEmpty() && !Fs::lstatId(p).valid())
                delete top->takeChild(k);
        }
        if (topRowObsolete(top))
            delete tree()->takeTopLevelItem(i);
    }
    refreshEmptyState();
    updateSummary();
}

bool FileListPage::topRowObsolete(QTreeWidgetItem *top) const
{
    const QByteArray p = pathOfRow(top);
    if (!p.isEmpty())
        return !Fs::lstatId(p).valid();
    // A group whose rows are all gone.
    return top->childCount() == 0 && (top->flags() & Qt::ItemIsAutoTristate);
}

// ---- LargeFilesPage -----------------------------------------------------------

LargeFilesPage::LargeFilesPage(Settings *settings, QWidget *parent)
    : FileListPage(tr("Large & old files"),
                   tr("Find the biggest files, and the ones nothing has changed for a long time, so you can decide "
                      "what to keep."),
                   settings, parent)
{
    addFolderChooser(QStringLiteral("large"));

    auto *sizeBox = new QVBoxLayout;
    sizeBox->setSpacing(2);
    sizeBox->addWidget(makeLabel(tr("Larger than"), 0.9, false, true));
    m_size = new QComboBox;
    for (int mb : {10, 50, 100, 500, 1024})
        m_size->addItem(mb >= 1024 ? tr("%1 GB").arg(mb / 1024) : tr("%1 MB").arg(mb), mb);
    m_size->setCurrentIndex(qMax(0, m_size->findData(settings->choice(QStringLiteral("large/minMB"), 100))));
    sizeBox->addWidget(m_size);
    optionsRow()->addLayout(sizeBox);

    auto *ageBox = new QVBoxLayout;
    ageBox->setSpacing(2);
    ageBox->addWidget(makeLabel(tr("Not changed for"), 0.9, false, true));
    m_age = new QComboBox;
    m_age->addItem(tr("Any time"), 0);
    m_age->addItem(tr("3 months"), 90);
    m_age->addItem(tr("6 months"), 182);
    m_age->addItem(tr("1 year"), 365);
    m_age->addItem(tr("2 years"), 730);
    m_age->setCurrentIndex(qMax(0, m_age->findData(settings->choice(QStringLiteral("large/days"), 0))));
    ageBox->addWidget(m_age);
    optionsRow()->addLayout(ageBox);

    m_hidden = new QCheckBox(tr("Hidden files"));
    m_hidden->setToolTip(tr("Also look inside hidden folders, where apps keep their data."));
    m_hidden->setChecked(settings->includeHidden());
    optionsRow()->addWidget(m_hidden, 0, Qt::AlignBottom);
    optionsRow()->addStretch();

    tree()->setColumnCount(4);
    tree()->setHeaderLabels({tr("Name"), tr("Size"), tr("Modified"), tr("Folder")});
    tree()->setRootIsDecorated(false);
    tree()->setSortingEnabled(true);
    tree()->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree()->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tree()->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    tree()->header()->setSectionResizeMode(3, QHeaderView::Stretch);
    setEmptyText(tr("Choose a folder and what counts as large or old, then press Scan."));
    addRemoveButtons();
    updateSummary();
}

void LargeFilesPage::startScan()
{
    if (isBusy())
        return;
    const QByteArray root = folder();
    if (root.isEmpty()) {
        showResult(tr("That folder can no longer be opened. Choose another one."), false);
        return;
    }
    settings()->setChoice(QStringLiteral("large/minMB"), m_size->currentData().toInt());
    settings()->setChoice(QStringLiteral("large/days"), m_age->currentData().toInt());
    tree()->clear();
    m_files.clear();
    showResult(QString(), true);
    LargeFileOptions o;
    o.root = root;
    o.minSize = qint64(m_size->currentData().toInt()) << 20;
    o.olderThanDays = m_age->currentData().toInt();
    o.includeHidden = m_hidden->isChecked();
    o.sameFileSystem = settings()->sameFileSystem();
    o.exclude = excludedFolders();
    beginWork(tr("Looking for large files"));
    auto result = std::make_shared<QVector<FoundFile>>();
    task()->run([o, result](Task *t) { *result = findLargeFiles(o, &t->cancelFlag, &t->files); },
                [this, result] {
                    m_files = *result;
                    QSignalBlocker block(tree());
                    tree()->setSortingEnabled(false);
                    const QString home = QFile::decodeName(homeCanonical());
                    for (int i = 0; i < m_files.size(); ++i) {
                        const FoundFile &f = m_files.at(i);
                        QByteArray parent, name;
                        Fs::splitParent(f.path, &parent, &name);
                        QString dir = Fs::decode(parent);
                        if (dir == home || dir.startsWith(home + QLatin1Char('/')))
                            dir = QStringLiteral("~") + dir.mid(home.size());
                        ResultItem *row = addRow(nullptr, tree(), {Fs::decode(name), QString(), dateText(f.id.mtimeSecs()), dir});
                        setSize(row, 1, f.id.size);
                        row->setData(2, ResultItem::SortRole, f.id.mtimeSecs());
                        row->setData(0, ResultItem::IndexRole, i);
                        row->setFlags(row->flags() | Qt::ItemIsUserCheckable);
                        row->setCheckState(0, Qt::Unchecked);
                        row->setToolTip(0, Fs::decode(f.path));
                    }
                    tree()->setSortingEnabled(true);
                    tree()->sortByColumn(1, Qt::DescendingOrder);
                    setEmptyText(task()->isCancelled() ? tr("Stopped.") : tr("No files match. Try a smaller size or another folder."));
                    endWork();
                    if (!m_files.isEmpty())
                        showResult(tr("Tick the files you no longer need."), true);
                });
}

qint64 LargeFilesPage::reclaimable(int *items) const
{
    // The files still listed.
    qint64 total = 0;
    *items = 0;
    for (int i = 0; i < tree()->topLevelItemCount(); ++i) {
        const int k = tree()->topLevelItem(i)->data(0, ResultItem::IndexRole).toInt();
        if (k >= 0 && k < m_files.size()) {
            total += m_files.at(k).id.size;
            ++*items;
        }
    }
    return total;
}

QVector<CleanItem> LargeFilesPage::selectedItems(QStringList *lines) const
{
    QVector<CleanItem> out;
    for (QTreeWidgetItem *row : checkedLeaves()) {
        const FoundFile &f = m_files.at(row->data(0, ResultItem::IndexRole).toInt());
        CleanItem it;
        it.path = f.path;
        it.id = f.id;
        it.bytes = f.id.size;
        out.append(it);
        if (lines)
            lines->append(QStringLiteral("%1  (%2)").arg(Fs::decode(f.path), Format::bytes(f.id.size)));
    }
    return out;
}

QByteArray LargeFilesPage::pathOfRow(QTreeWidgetItem *row) const
{
    const QVariant v = row->data(0, ResultItem::IndexRole);
    if (!v.isValid() || v.toInt() < 0 || v.toInt() >= m_files.size())
        return {};
    return m_files.at(v.toInt()).path;
}
