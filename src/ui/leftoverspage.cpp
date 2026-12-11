// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "leftoverspage.h"
#include "confirmdialog.h"
#include "core/format.h"
#include "privileged.h"
#include "settings.h"
#include "task.h"
#include "widgets.h"

#include <QCheckBox>
#include <QFile>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <memory>

namespace {
QString kindTitle(LeftoverKind k)
{
    switch (k) {
    case LeftoverKind::RemovedPackage: return LeftoversPage::tr("Settings of removed apps");
    case LeftoverKind::FlatpakData: return LeftoversPage::tr("Data of removed Flatpak apps");
    case LeftoverKind::BrokenLauncher: return LeftoversPage::tr("Menu entries of missing programs");
    case LeftoverKind::Unmatched: return LeftoversPage::tr("Possibly unused (check first)");
    }
    return {};
}

QString kindHint(LeftoverKind k)
{
    switch (k) {
    case LeftoverKind::RemovedPackage: return LeftoversPage::tr("Named after a package that was uninstalled, and no installed app uses that name.");
    case LeftoverKind::FlatpakData: return LeftoversPage::tr("This Flatpak app is no longer installed.");
    case LeftoverKind::BrokenLauncher: return LeftoversPage::tr("The program this launcher starts no longer exists.");
    case LeftoverKind::Unmatched: return LeftoversPage::tr("Matches no installed app and has not changed for a long time. "
                                                           "It may still belong to something, so check first.");
    }
    return {};
}
} // namespace

LeftoversPage::LeftoversPage(Settings *settings, Privileged *priv, QWidget *parent)
    : FileListPage(tr("App leftovers"),
                   tr("Settings, caches and menu entries left behind by apps you removed. Anything that matches an "
                      "installed or running app, or the desktop itself, is never listed."),
                   settings, parent)
    , m_priv(priv)
{
    m_unmatched = new QCheckBox(tr("Also list folders that match no installed app (less certain)"));
    m_unmatched->setChecked(settings->choice(QStringLiteral("leftovers/unmatched"), 1) != 0);
    connect(m_unmatched, &QCheckBox::toggled, this, [this](bool on) {
        this->settings()->setChoice(QStringLiteral("leftovers/unmatched"), on ? 1 : 0);
        populate();
    });
    optionsRow()->addWidget(m_unmatched);
    optionsRow()->addStretch();

    tree()->setColumnCount(4);
    tree()->setHeaderLabels({tr("Name"), tr("Size"), tr("Location"), tr("Why")});
    tree()->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree()->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tree()->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    tree()->header()->setSectionResizeMode(3, QHeaderView::Stretch);
    setEmptyText(tr("Scan to look for leftovers of removed apps."));
    addRemoveButtons();
    updateSummary();
}

void LeftoversPage::startScan()
{
    if (isBusy())
        return;
    tree()->clear();
    m_purgeRow = nullptr;
    m_found.clear();
    showResult(QString(), true);
    beginWork(tr("Looking for leftovers"));
    struct Out
    {
        QVector<Leftover> found;
        QStringList configOnly;
    };
    auto out = std::make_shared<Out>();
    const QByteArray home = homeCanonical();
    const int days = settings()->leftoverUnusedDays();
    task()->run(
        [home, days, out](Task *t) {
            const KnownApps known = KnownApps::fromSystem(home);
            out->configOnly = known.configOnlyPackages;
            out->found = findLeftovers(LeftoverPaths::forHome(home), known, days, 0, &t->cancelFlag);
        },
        [this, out] {
            m_found = out->found;
            m_configOnly = out->configOnly;
            populate();
            endWork();
        });
}

void LeftoversPage::populate()
{
    QSignalBlocker block(tree());
    tree()->clear();
    m_purgeRow = nullptr;
    QTreeWidgetItem *groups[4] = {};
    const QString home = QFile::decodeName(homeCanonical());
    for (int i = 0; i < m_found.size(); ++i) {
        const Leftover &l = m_found.at(i);
        if (l.kind == LeftoverKind::Unmatched && !m_unmatched->isChecked())
            continue;
        QTreeWidgetItem *&g = groups[int(l.kind)];
        if (!g) {
            g = addRow(nullptr, tree(), {kindTitle(l.kind)});
            g->setToolTip(0, kindHint(l.kind));
            g->setFlags(g->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);
            g->setData(0, ResultItem::IndexRole, -1);
            QFont f = g->font(0);
            f.setBold(true);
            g->setFont(0, f);
            g->setExpanded(true);
        }
        QString why;
        switch (l.kind) {
        case LeftoverKind::RemovedPackage: why = tr("Package “%1” was removed").arg(l.reason); break;
        case LeftoverKind::FlatpakData: why = tr("Flatpak not installed"); break;
        case LeftoverKind::BrokenLauncher: why = tr("“%1” is missing").arg(l.reason); break;
        case LeftoverKind::Unmatched: why = tr("Unchanged since %1").arg(dateText(l.lastModified)); break;
        }
        ResultItem *row = addRow(g, nullptr, {l.name, QString(), l.location, why});
        setSize(row, 1, l.item.bytes);
        row->setToolTip(0, Fs::decode(l.item.path));
        row->setData(0, ResultItem::IndexRole, i);
        row->setFlags(row->flags() | Qt::ItemIsUserCheckable);
        row->setCheckState(0, l.kind == LeftoverKind::Unmatched ? Qt::Unchecked : Qt::Checked);
    }
    for (QTreeWidgetItem *g : groups) {
        if (!g)
            continue;
        qint64 total = 0;
        for (int k = 0; k < g->childCount(); ++k)
            total += g->child(k)->data(1, ResultItem::SortRole).toLongLong();
        setSize(g, 1, total);
    }
    if (!m_configOnly.isEmpty() && m_priv->isAvailable()) {
        m_purgeRow = addRow(nullptr, tree(), {tr("System settings of %n removed package(s)", nullptr, int(m_configOnly.size()))});
        m_purgeRow->setToolTip(0, tr("Packages that were uninstalled but whose system-wide settings were kept. "
                                     "Removing them runs “dpkg --purge” and asks for your administrator password."));
        m_purgeRow->setText(2, QStringLiteral("/etc"));
        m_purgeRow->setText(3, tr("Needs your password"));
        m_purgeRow->setFlags(m_purgeRow->flags() | Qt::ItemIsUserCheckable);
        m_purgeRow->setCheckState(0, Qt::Unchecked);
        m_purgeRow->setData(0, ResultItem::IndexRole, -2);
        QFont f = m_purgeRow->font(0);
        f.setBold(true);
        m_purgeRow->setFont(0, f);
        for (const QString &p : qAsConst(m_configOnly)) {
            QTreeWidgetItem *c = addRow(m_purgeRow, nullptr, {p});
            c->setFlags(c->flags() & ~Qt::ItemIsUserCheckable);
        }
    }
    setEmptyText(task()->isCancelled() ? tr("Stopped.") : tr("No leftovers found."));
    refreshEmptyState();
    updateSummary();
}

bool LeftoversPage::purgeSelected() const
{
    return m_purgeRow && m_purgeRow->checkState(0) == Qt::Checked;
}

QVector<CleanItem> LeftoversPage::selectedItems(QStringList *lines) const
{
    QVector<CleanItem> out;
    for (QTreeWidgetItem *row : checkedLeaves()) {
        const int i = row->data(0, ResultItem::IndexRole).toInt();
        if (i < 0 || i >= m_found.size())
            continue;
        const Leftover &l = m_found.at(i);
        out.append(l.item);
        if (lines)
            lines->append(QStringLiteral("%1  (%2)").arg(Fs::decode(l.item.path), Format::bytes(l.item.bytes)));
    }
    return out;
}

QByteArray LeftoversPage::pathOfRow(QTreeWidgetItem *row) const
{
    const QVariant v = row->data(0, ResultItem::IndexRole);
    if (!v.isValid() || v.toInt() < 0 || v.toInt() >= m_found.size())
        return {};
    return m_found.at(v.toInt()).item.path;
}

void LeftoversPage::updateSummary()
{
    FileListPage::updateSummary();
    if (purgeSelected()) {
        setActionsEnabled(true);
        QStringList lines;
        const int n = int(selectedItems(&lines).size());
        setSummary(n ? tr("%n selected, plus system settings", nullptr, n) : tr("System settings selected"));
    }
}

void LeftoversPage::removeSelected(RemoveMode mode)
{
    QStringList lines;
    if (selectedItems(&lines).isEmpty() && purgeSelected())
        runPurge();
    else
        FileListPage::removeSelected(mode);
}

qint64 LeftoversPage::reclaimable(int *items) const
{
    // The leftovers that are ticked by default: not the "possibly unused" folders.
    qint64 total = 0;
    *items = 0;
    for (int i = 0; i < tree()->topLevelItemCount(); ++i) {
        const QTreeWidgetItem *top = tree()->topLevelItem(i);
        for (int k = 0; k < top->childCount(); ++k) {
            const QVariant v = top->child(k)->data(0, ResultItem::IndexRole);
            if (top == m_purgeRow || !v.isValid() || v.toInt() < 0 || v.toInt() >= m_found.size())
                continue;
            const Leftover &l = m_found.at(v.toInt());
            if (l.kind == LeftoverKind::Unmatched)
                continue;
            total += l.item.bytes;
            ++*items;
        }
    }
    return total;
}

void LeftoversPage::afterRemoving(const RemoveReport &report, RemoveMode mode)
{
    FileListPage::afterRemoving(report, mode);
    if (purgeSelected())
        runPurge();
}

void LeftoversPage::runPurge()
{
    if (!ConfirmDialog::ask(window(), tr("Remove system settings?"),
                            tr("The system-wide settings of these removed packages will be purged with "
                               "“dpkg --purge”. This asks for your administrator password."),
                            m_configOnly, tr("Remove"), true))
        return;
    auto conn = std::make_shared<QMetaObject::Connection>();
    *conn = connect(m_priv, &Privileged::finished, this,
                    [this, conn](bool ok, qint64, int purged, const QString &message, bool) {
        disconnect(*conn);
        const QString text = ok ? tr("Purged the settings of %n package(s).", nullptr, purged)
                                : tr("System settings were not removed: %1").arg(message);
        startScan();
        showResult(text, ok);
    });
    m_priv->purgeConfigs();
}
