// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "duplicatespage.h"
#include "core/format.h"
#include "settings.h"
#include "task.h"
#include "widgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QSet>
#include <QVBoxLayout>
#include <memory>

DuplicatesPage::DuplicatesPage(Settings *settings, QWidget *parent)
    : FileListPage(tr("Duplicates"),
                   tr("Find identical copies of the same file. One copy of each is always kept, and it is checked "
                      "again before any other copy is removed."),
                   settings, parent)
{
    addFolderChooser(QStringLiteral("duplicates"));

    auto *sizeBox = new QVBoxLayout;
    sizeBox->setSpacing(2);
    sizeBox->addWidget(makeLabel(tr("Files of at least"), 0.9, false, true));
    m_minSize = new QComboBox;
    m_minSize->addItem(tr("100 KB"), 100);
    m_minSize->addItem(tr("1 MB"), 1024);
    m_minSize->addItem(tr("10 MB"), 10 * 1024);
    m_minSize->addItem(tr("100 MB"), 100 * 1024);
    m_minSize->setCurrentIndex(qMax(0, m_minSize->findData(settings->choice(QStringLiteral("dupes/minKB"), 1024))));
    sizeBox->addWidget(m_minSize);
    optionsRow()->addLayout(sizeBox);

    m_hidden = new QCheckBox(tr("Hidden files"));
    m_hidden->setToolTip(tr("Also look inside hidden folders, where apps keep their data."));
    m_hidden->setChecked(settings->includeHidden());
    optionsRow()->addWidget(m_hidden, 0, Qt::AlignBottom);
    optionsRow()->addStretch();

    auto *keepBox = new QVBoxLayout;
    keepBox->setSpacing(2);
    keepBox->addWidget(makeLabel(tr("Select"), 0.9, false, true));
    m_keep = new QComboBox;
    m_keep->addItem(tr("All but the oldest copy"));
    m_keep->addItem(tr("All but the newest copy"));
    m_keep->addItem(tr("All but the copy with the shortest path"));
    m_keep->addItem(tr("Nothing"));
    m_keep->setCurrentIndex(qBound(0, settings->choice(QStringLiteral("dupes/keep"), 0), 3));
    connect(m_keep, QOverload<int>::of(&QComboBox::activated), this, [this](int i) {
        this->settings()->setChoice(QStringLiteral("dupes/keep"), i);
        autoSelect();
    });
    keepBox->addWidget(m_keep);
    optionsRow()->insertLayout(optionsRow()->count() - 2, keepBox);

    tree()->setColumnCount(4);
    tree()->setHeaderLabels({tr("Name"), tr("Size"), tr("Modified"), tr("Folder")});
    tree()->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree()->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tree()->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    tree()->header()->setSectionResizeMode(3, QHeaderView::Stretch);
    setEmptyText(tr("Choose a folder, then press Scan to look for identical files."));
    connect(tree(), &QTreeWidget::itemChanged, this, &DuplicatesPage::onItemChanged);

    addRemoveButtons();
    updateSummary();
}

QString DuplicatesPage::progressText() const
{
    const qint64 hashed = task()->bytes.load();
    if (hashed > 0)
        return tr("Comparing files (%1 read)…").arg(Format::bytes(hashed));
    return FileListPage::progressText();
}

void DuplicatesPage::startScan()
{
    if (isBusy())
        return;
    const QByteArray root = folder();
    if (root.isEmpty()) {
        showResult(tr("That folder can no longer be opened. Choose another one."), false);
        return;
    }
    settings()->setChoice(QStringLiteral("dupes/minKB"), m_minSize->currentData().toInt());
    tree()->clear();
    m_groups.clear();
    showResult(QString(), true);
    DuplicateOptions o;
    o.root = root;
    o.minSize = qint64(m_minSize->currentData().toInt()) * 1024;
    o.includeHidden = m_hidden->isChecked();
    o.sameFileSystem = settings()->sameFileSystem();
    o.exclude = excludedFolders();
    beginWork(tr("Looking for duplicates"));
    auto result = std::make_shared<QVector<DuplicateGroup>>();
    task()->run([o, result](Task *t) { *result = findDuplicates(o, &t->cancelFlag, &t->files, &t->bytes); },
                [this, result] {
                    m_groups = *result;
                    QSignalBlocker block(tree());
                    const QString home = QFile::decodeName(homeCanonical());
                    qint64 wasted = 0;
                    const int shown = qMin(int(m_groups.size()), 5000);
                    for (int g = 0; g < shown; ++g) {
                        const DuplicateGroup &grp = m_groups.at(g);
                        wasted += grp.wasted();
                        QByteArray parent, name;
                        Fs::splitParent(grp.files.first().path, &parent, &name);
                        ResultItem *top = addRow(nullptr, tree(),
                                                 {tr("%1 (%n copies)", nullptr, int(grp.files.size())).arg(Fs::decode(name))});
                        setSize(top, 1, grp.size);
                        top->setToolTip(1, tr("%1 each, %2 can be freed").arg(Format::bytes(grp.size), Format::bytes(grp.wasted())));
                        QFont f = top->font(0);
                        f.setBold(true);
                        top->setFont(0, f);
                        for (int i = 0; i < grp.files.size(); ++i) {
                            const FoundFile &ff = grp.files.at(i);
                            QByteArray p, n;
                            Fs::splitParent(ff.path, &p, &n);
                            QString dir = Fs::decode(p);
                            if (dir == home || dir.startsWith(home + QLatin1Char('/')))
                                dir = QStringLiteral("~") + dir.mid(home.size());
                            ResultItem *row = addRow(top, nullptr, {Fs::decode(n), QString(), dateText(ff.id.mtimeSecs()), dir});
                            setSize(row, 1, ff.id.size);
                            row->setData(0, ResultItem::IndexRole, i);
                            row->setData(0, GroupRole, g);
                            row->setFlags(row->flags() | Qt::ItemIsUserCheckable);
                            row->setCheckState(0, Qt::Unchecked);
                            row->setToolTip(0, Fs::decode(ff.path));
                        }
                        top->setExpanded(true);
                    }
                    autoSelect();
                    setEmptyText(task()->isCancelled() ? tr("Stopped.") : tr("No duplicates found."));
                    endWork();
                    if (!m_groups.isEmpty())
                        showResult(tr("%n group(s) of identical files; up to %1 can be freed.", nullptr, int(m_groups.size()))
                                       .arg(Format::bytes(wasted)), true);
                });
}

void DuplicatesPage::autoSelect()
{
    QSignalBlocker block(tree());
    const int mode = m_keep->currentIndex();
    for (int i = 0; i < tree()->topLevelItemCount(); ++i) {
        QTreeWidgetItem *top = tree()->topLevelItem(i);
        int keep = -1;
        for (int k = 0; k < top->childCount(); ++k) {
            const QByteArray p = pathOfRow(top->child(k));
            if (p.isEmpty())
                continue;
            const FileId id = m_groups.at(top->child(k)->data(0, GroupRole).toInt())
                                  .files.at(top->child(k)->data(0, ResultItem::IndexRole).toInt()).id;
            if (keep < 0) {
                keep = k;
                continue;
            }
            const QTreeWidgetItem *best = top->child(keep);
            const FileId bestId = m_groups.at(best->data(0, GroupRole).toInt()).files.at(best->data(0, ResultItem::IndexRole).toInt()).id;
            if ((mode == 0 && id.mtimeNs < bestId.mtimeNs) || (mode == 1 && id.mtimeNs > bestId.mtimeNs)
                || (mode == 2 && p.size() < pathOfRow(top->child(keep)).size()))
                keep = k;
        }
        for (int k = 0; k < top->childCount(); ++k)
            top->child(k)->setCheckState(0, (mode == 3 || k == keep) ? Qt::Unchecked : Qt::Checked);
    }
    updateSummary();
}

void DuplicatesPage::onItemChanged(QTreeWidgetItem *item, int column)
{
    if (column != 0 || !item->parent() || item->checkState(0) != Qt::Checked)
        return;
    QTreeWidgetItem *top = item->parent();
    for (int k = 0; k < top->childCount(); ++k)
        if (top->child(k)->checkState(0) != Qt::Checked)
            return;
    // Every copy ticked: keep this one.
    QSignalBlocker block(tree());
    item->setCheckState(0, Qt::Unchecked);
    showResult(tr("One copy of each file is always kept."), false);
}

qint64 DuplicatesPage::reclaimable(int *items) const
{
    // Every copy but one, in the groups still listed.
    qint64 total = 0;
    *items = 0;
    for (int i = 0; i < tree()->topLevelItemCount(); ++i) {
        const QTreeWidgetItem *top = tree()->topLevelItem(i);
        if (top->childCount() < 2)
            continue;
        const int g = top->child(0)->data(0, GroupRole).toInt();
        if (g < 0 || g >= m_groups.size())
            continue;
        total += m_groups.at(g).size * (top->childCount() - 1);
        ++*items;
    }
    return total;
}

QVector<CleanItem> DuplicatesPage::selectedItems(QStringList *lines) const
{
    QVector<CleanItem> out;
    for (QTreeWidgetItem *row : checkedLeaves()) {
        if (!row->data(0, GroupRole).isValid())
            continue;
        const FoundFile &f = m_groups.at(row->data(0, GroupRole).toInt()).files.at(row->data(0, ResultItem::IndexRole).toInt());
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

QByteArray DuplicatesPage::pathOfRow(QTreeWidgetItem *row) const
{
    const QVariant g = row->data(0, GroupRole), i = row->data(0, ResultItem::IndexRole);
    if (!g.isValid() || !i.isValid() || g.toInt() >= m_groups.size())
        return {};
    const DuplicateGroup &grp = m_groups.at(g.toInt());
    return i.toInt() < grp.files.size() ? grp.files.at(i.toInt()).path : QByteArray();
}

bool DuplicatesPage::topRowObsolete(QTreeWidgetItem *top) const
{
    return top->childCount() < 2; // a single copy left is no longer a duplicate
}

QVector<CleanItem> DuplicatesPage::verifyBeforeRemoving(const QVector<CleanItem> &items, CancelFlag *cancel) const
{
    // Runs on the worker thread; m_groups does not change while the page is busy.
    QSet<QByteArray> selected;
    for (const CleanItem &i : items)
        selected.insert(i.path);
    QSet<QByteArray> allowed;
    for (const DuplicateGroup &g : m_groups) {
        QList<QByteArray> chosen;
        bool keeperOk = false;
        for (const FoundFile &f : g.files) {
            if (selected.contains(f.path)) {
                chosen.append(f.path);
            } else if (!keeperOk) {
                // A kept copy must still be there, unchanged, with the very same content.
                keeperOk = hashFile(f.path, f.id, false, cancel) == g.hash;
            }
        }
        if (keeperOk)
            for (const QByteArray &p : chosen)
                allowed.insert(p);
    }
    QVector<CleanItem> out;
    for (const CleanItem &i : items)
        if (allowed.contains(i.path))
            out.append(i);
    return out;
}
