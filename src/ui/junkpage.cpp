// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "junkpage.h"
#include "confirmdialog.h"
#include "core/format.h"
#include "core/trash.h"
#include "privileged.h"
#include "settings.h"
#include "task.h"
#include "widgets.h"

#include <QDir>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <memory>

QString JunkPage::categoryName(JunkKind k)
{
    switch (k) {
    case JunkKind::AppCaches: return tr("App caches");
    case JunkKind::Thumbnails: return tr("Thumbnails");
    case JunkKind::FlatpakCaches: return tr("Flatpak app caches");
    case JunkKind::Trash: return tr("Trash");
    case JunkKind::TempFiles: return tr("Old temporary files");
    case JunkKind::OldUserLogs: return tr("Old session logs");
    case JunkKind::AptCache: return tr("Downloaded packages (APT)");
    case JunkKind::SystemLogs: return tr("Old system logs");
    case JunkKind::CrashReports: return tr("Crash reports");
    case JunkKind::Journal: return tr("System journal");
    }
    return {};
}

QString JunkPage::categoryHint(JunkKind k)
{
    switch (k) {
    case JunkKind::AppCaches: return tr("Files apps keep to start faster. They are rebuilt when needed. Close an app before cleaning its cache.");
    case JunkKind::Thumbnails: return tr("Previews of pictures and videos, recreated when you browse folders.");
    case JunkKind::FlatpakCaches: return tr("Caches of Flatpak apps.");
    case JunkKind::Trash: return tr("Files you already deleted. They cannot be restored after emptying the trash.");
    case JunkKind::TempFiles: return tr("Your files in /tmp and /var/tmp that nothing has changed for a while.");
    case JunkKind::OldUserLogs: return tr("Logs of earlier desktop sessions.");
    case JunkKind::AptCache: return tr("Installers of packages that are already installed. Needs your password.");
    case JunkKind::SystemLogs: return tr("Logs that were rotated away (compressed or numbered). Current logs are kept. Needs your password.");
    case JunkKind::CrashReports: return tr("Reports and memory dumps of programs that crashed. Needs your password.");
    case JunkKind::Journal: return tr("Keeps the last two weeks of the system journal and removes older entries. Needs your password.");
    }
    return {};
}

JunkPage::JunkPage(Settings *settings, Privileged *priv, QWidget *parent)
    : ToolPage(tr("Junk files"),
               tr("Caches, thumbnails, old temporary files, the trash and leftovers of system updates. "
                  "Your documents are never touched."),
               settings, parent)
    , m_priv(priv)
{
    auto *note = makeLabel(tr("Review the list, untick anything you want to keep, then clean."), 0.95, false, true);
    note->setWordWrap(true);
    optionsRow()->addWidget(note, 1);

    tree()->setColumnCount(2);
    tree()->setHeaderLabels({tr("Item"), tr("Size")});
    tree()->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree()->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    setEmptyText(tr("Scan to find junk files."));

    m_clean = new PillButton(tr("Clean"), PillButton::Primary);
    connect(m_clean, &QAbstractButton::clicked, this, &JunkPage::clean);
    footer()->addWidget(m_clean);
    m_actions = {m_clean};
    updateSummary();
}

void JunkPage::startScan()
{
    if (isBusy())
        return;
    tree()->clear();
    m_cats.clear();
    showResult(QString(), true);
    beginWork(tr("Looking for junk"));
    auto result = std::make_shared<QVector<JunkCategory>>();
    JunkPaths paths = JunkPaths::forHome(homeCanonical(), Trash::homeTrash());
    paths.tempAgeDays = settings()->tempAgeDays();
    task()->run([paths, result](Task *t) { *result = scanJunk(paths, &t->cancelFlag, &t->files); },
                [this, result] {
                    m_cats = *result;
                    populate();
                    endWork();
                });
}

void JunkPage::populate()
{
    QSignalBlocker block(tree());
    tree()->clear();
    m_found = 0;
    const bool helper = m_priv->isAvailable();
    for (int ci = 0; ci < m_cats.size(); ++ci) {
        const JunkCategory &c = m_cats.at(ci);
        if (c.bytes <= 0 || (c.isSystem() && !helper))
            continue;
        ResultItem *top = addRow(nullptr, tree(), {categoryName(c.kind)});
        top->setToolTip(0, categoryHint(c.kind));
        setSize(top, 1, c.bytes, c.upTo);
        top->setData(0, ResultItem::IndexRole, ci);
        const bool onByDefault = c.kind != JunkKind::Trash && c.kind != JunkKind::Journal;
        if (c.entries.isEmpty()) {
            top->setFlags(top->flags() | Qt::ItemIsUserCheckable);
            top->setCheckState(0, onByDefault ? Qt::Checked : Qt::Unchecked);
        } else {
            top->setFlags(top->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);
            for (int ei = 0; ei < c.entries.size(); ++ei) {
                const JunkEntry &e = c.entries.at(ei);
                ResultItem *row = addRow(top, nullptr, {e.label});
                setSize(row, 1, e.bytes);
                row->setData(0, ResultItem::IndexRole, ei);
                row->setFlags(row->flags() | Qt::ItemIsUserCheckable);
                row->setCheckState(0, onByDefault ? Qt::Checked : Qt::Unchecked);
            }
        }
        top->setExpanded(c.entries.size() > 1 && c.entries.size() <= 12);
        if (!c.upTo)
            m_found += c.bytes;
    }
    setEmptyText(tr("No junk found. Your disk is tidy."));
    emit measured(m_found);
}

qint64 JunkPage::selectedBytes(QVector<CleanItem> *items, QStringList *lines, QStringList *systemWords) const
{
    qint64 total = 0;
    for (int i = 0; i < tree()->topLevelItemCount(); ++i) {
        QTreeWidgetItem *top = tree()->topLevelItem(i);
        const JunkCategory &c = m_cats.at(top->data(0, ResultItem::IndexRole).toInt());
        if (c.entries.isEmpty()) {
            if (top->checkState(0) != Qt::Checked)
                continue;
            if (systemWords)
                systemWords->append(c.helperWord());
            if (lines)
                lines->append(QStringLiteral("%1 — %2").arg(categoryName(c.kind), top->text(1)));
            if (!c.upTo)
                total += c.bytes;
            continue;
        }
        qint64 catBytes = 0;
        int count = 0;
        for (int k = 0; k < top->childCount(); ++k) {
            QTreeWidgetItem *row = top->child(k);
            if (row->checkState(0) != Qt::Checked)
                continue;
            const JunkEntry &e = c.entries.at(row->data(0, ResultItem::IndexRole).toInt());
            if (items)
                *items += e.items;
            catBytes += e.bytes;
            ++count;
        }
        if (count && lines)
            lines->append(QStringLiteral("%1 — %2").arg(categoryName(c.kind), Format::bytes(catBytes)));
        total += catBytes;
    }
    return total;
}

void JunkPage::updateSummary()
{
    QStringList words;
    QVector<CleanItem> items;
    const qint64 bytes = selectedBytes(&items, nullptr, &words);
    if (m_cats.isEmpty())
        setSummary(QString());
    else
        setSummary(tr("%1 selected").arg(Format::bytes(bytes)));
    setActionsEnabled(!items.isEmpty() || !words.isEmpty());
}

void JunkPage::clean()
{
    QVector<CleanItem> items;
    QStringList lines, words;
    const qint64 bytes = selectedBytes(&items, &lines, &words);
    if (items.isEmpty() && words.isEmpty())
        return;
    QString msg = tr("About %1 will be deleted permanently. These are caches and temporary files that apps "
                     "rebuild when they need them.").arg(Format::bytes(bytes));
    if (!words.isEmpty())
        msg += QLatin1Char(' ') + tr("Cleaning system files asks for your administrator password.");
    if (!ConfirmDialog::ask(window(), tr("Clean junk files?"), msg, lines, tr("Clean"), false))
        return;

    beginWork(tr("Cleaning"));
    auto freed = std::make_shared<qint64>(0);
    auto problems = std::make_shared<int>(0);
    const SafePath::Policy policy = userPolicy();
    const QByteArray trash = Trash::homeTrash();
    task()->run(
        [items, policy, trash, freed, problems](Task *t) {
            const RemoveReport r = Remover::remove(items, RemoveMode::Delete, policy, trash, &t->cancelFlag, &t->items);
            *freed = r.freed;
            *problems = r.failed + r.refused;
        },
        [this, words, freed, problems] {
            if (words.isEmpty() || task()->isCancelled()) {
                finishClean(*freed, *problems, task()->isCancelled());
                return;
            }
            // System files: one password prompt for all of them.
            auto conn = std::make_shared<QMetaObject::Connection>();
            *conn = connect(m_priv, &Privileged::finished, this,
                            [this, conn, freed, problems](bool ok, qint64 sysFreed, int, const QString &message, bool) {
                disconnect(*conn);
                finishClean(*freed + sysFreed, *problems, false);
                if (!ok)
                    showResult(tr("Cleaned %1. System files were not cleaned: %2").arg(Format::bytes(*freed + sysFreed), message), false);
            });
            m_priv->cleanSystem(words);
        });
}

void JunkPage::finishClean(qint64 freed, int problems, bool cancelled)
{
    endWork();
    QString text = tr("Cleaned %1.").arg(Format::bytes(freed));
    if (cancelled)
        text = tr("Stopped. %1 was cleaned before stopping.").arg(Format::bytes(freed));
    else if (problems)
        text += QLatin1Char(' ') + tr("%n item(s) could not be removed (in use or not yours).", nullptr, problems);
    // Rescan so the list shows what is left; the result line stays.
    startScan();
    showResult(text, problems == 0);
}
