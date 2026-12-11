// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "toolpage.h"
#include "core/format.h"
#include "core/safepath.h"
#include "core/trash.h"
#include "settings.h"
#include "task.h"
#include "theme.h"
#include "widgets.h"

#include <QDateTime>
#include <QDir>
#include <QStandardPaths>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QStackedWidget>
#include <QVBoxLayout>

QByteArray homeCanonical()
{
    const QByteArray h = Fs::canonical(QFile::encodeName(QDir::homePath()));
    return h.isEmpty() ? Fs::clean(QFile::encodeName(QDir::homePath())) : h;
}

SafePath::Policy userPolicy(const QList<QByteArray> &extraRoots)
{
    QList<QByteArray> userDirs;
    for (QStandardPaths::StandardLocation l : {QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation,
                                               QStandardPaths::DownloadLocation, QStandardPaths::MusicLocation,
                                               QStandardPaths::PicturesLocation, QStandardPaths::MoviesLocation})
        for (const QString &d : QStandardPaths::standardLocations(l))
            userDirs.append(Fs::canonical(QFile::encodeName(d)));
    SafePath::Policy p = SafePath::defaultPolicy(homeCanonical(), userDirs);
    for (const QByteArray &r : extraRoots)
        if (!r.isEmpty() && !SafePath::isSystemPath(r) && !p.allowedRoots.contains(r))
            p.allowedRoots.append(r);
    return p;
}

bool ResultItem::operator<(const QTreeWidgetItem &other) const
{
    const int col = treeWidget() ? treeWidget()->sortColumn() : 0;
    const QVariant a = data(col, SortRole), b = other.data(col, SortRole);
    if (a.isValid() && b.isValid())
        return a.toLongLong() < b.toLongLong();
    return text(col).localeAwareCompare(other.text(col)) < 0;
}

ToolPage::ToolPage(const QString &title, const QString &subtitle, Settings *settings, QWidget *parent)
    : QWidget(parent)
    , m_settings(settings)
    , m_task(new Task(this))
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(12);
    lay->addWidget(makeLabel(title, 1.45, true));
    auto *sub = makeLabel(subtitle, 0.95, false, true);
    sub->setWordWrap(true);
    lay->addWidget(sub);

    // ---- Options and Scan ----
    auto *opts = new Card;
    auto *ol = new QHBoxLayout(opts);
    ol->setContentsMargins(18, 12, 18, 12);
    ol->setSpacing(12);
    m_options = new QHBoxLayout;
    m_options->setSpacing(12);
    ol->addLayout(m_options, 1);
    m_scan = new PillButton(tr("Scan"), PillButton::Primary);
    connect(m_scan, &QAbstractButton::clicked, this, [this] {
        m_scannedOnce = true;
        startScan();
    });
    ol->addWidget(m_scan, 0, Qt::AlignVCenter);
    lay->addWidget(opts);

    // ---- Progress ----
    m_progressRow = new QWidget;
    auto *pl = new QHBoxLayout(m_progressRow);
    pl->setContentsMargins(4, 0, 0, 0);
    m_progress = makeLabel(QString(), 0.95, false, true);
    pl->addWidget(m_progress, 1);
    m_cancel = new PillButton(tr("Stop"));
    connect(m_cancel, &QAbstractButton::clicked, m_task, &Task::cancel);
    pl->addWidget(m_cancel);
    m_progressRow->hide();
    lay->addWidget(m_progressRow);
    m_poll.setInterval(250);
    connect(&m_poll, &QTimer::timeout, this, [this] { m_progress->setText(progressText()); });

    // ---- Results ----
    auto *card = new Card;
    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(10, 10, 10, 10);
    m_listStack = new QStackedWidget;
    m_empty = makeLabel(QString(), 1.0, false, true);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    m_empty->setMargin(24);
    m_listStack->addWidget(m_empty);
    m_tree = new QTreeWidget;
    m_tree->setFrameShape(QFrame::NoFrame);
    m_tree->setAttribute(Qt::WA_TranslucentBackground);
    m_tree->viewport()->setAutoFillBackground(false);
    auto styleTree = [this] {
        // Transparent over the card, with the theme's text colour. A palette (not a style
        // sheet) keeps the platform style's own check boxes and headers.
        QPalette pal = m_tree->palette();
        pal.setColor(QPalette::Base, Qt::transparent);
        pal.setColor(QPalette::Text, Theme::instance()->text());
        m_tree->setPalette(pal);
    };
    styleTree();
    connect(Theme::instance(), &Theme::changed, m_tree, styleTree);
    m_tree->setUniformRowHeights(true);
    m_tree->setAlternatingRowColors(false);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setTextElideMode(Qt::ElideMiddle);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionsMovable(false);
    m_listStack->addWidget(m_tree);
    cl->addWidget(m_listStack);
    lay->addWidget(card, 1);
    connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *, int col) {
        if (col == 0)
            updateSummary();
    });

    // ---- Footer ----
    auto *foot = new QHBoxLayout;
    foot->setSpacing(10);
    auto *texts = new QVBoxLayout;
    texts->setSpacing(2);
    m_summary = makeLabel(QString(), 1.0, true);
    m_summary->setWordWrap(true);
    texts->addWidget(m_summary);
    m_result = makeLabel(QString(), 0.92, false, true);
    m_result->setWordWrap(true);
    texts->addWidget(m_result);
    foot->addLayout(texts, 1);
    m_footer = new QHBoxLayout;
    m_footer->setSpacing(10);
    foot->addLayout(m_footer);
    lay->addLayout(foot);
    refreshEmptyState();
}

void ToolPage::activate()
{
    if (!m_scannedOnce && autoScan() && !isBusy()) {
        m_scannedOnce = true;
        startScan();
    }
}

bool ToolPage::measureQuietly()
{
    if (m_scannedOnce || isBusy())
        return false;
    m_scannedOnce = true;
    m_quiet = true;
    startScan();
    if (!isBusy())
        m_quiet = false;
    return isBusy();
}

bool ToolPage::isBusy() const
{
    return m_task->isRunning();
}

void ToolPage::beginWork(const QString &what)
{
    m_what = what;
    m_progress->setText(progressText());
    m_progressRow->show();
    m_cancel->setEnabled(true);
    m_scan->setEnabled(false);
    setActionsEnabled(false);
    m_poll.start();
    emit busyChanged(true);
}

void ToolPage::endWork()
{
    m_poll.stop();
    m_progressRow->hide();
    m_scan->setEnabled(true);
    refreshEmptyState();
    updateSummary();
    m_quiet = false;
    int items = 0;
    const qint64 bytes = reclaimable(&items);
    emit measured(bytes, items, !m_task->isCancelled());
    emit busyChanged(false);
}

QString ToolPage::progressText() const
{
    const qint64 files = m_task->files.load();
    if (files > 0)
        return tr("%1 (%2 files checked)…").arg(m_what, QLocale().toString(files));
    return m_what + QStringLiteral("…");
}

void ToolPage::setSummary(const QString &text)
{
    m_summary->setText(text);
}

void ToolPage::showResult(const QString &text, bool ok)
{
    m_result->setText(text);
    QPalette pal = m_result->palette();
    pal.setColor(QPalette::WindowText, ok ? Theme::instance()->secondaryText() : Theme::instance()->bad());
    m_result->setPalette(pal);
}

void ToolPage::setEmptyText(const QString &text)
{
    m_empty->setText(text);
    refreshEmptyState();
}

void ToolPage::refreshEmptyState()
{
    m_listStack->setCurrentIndex(m_tree->topLevelItemCount() > 0 ? 1 : 0);
}

void ToolPage::setActionsEnabled(bool on)
{
    for (PillButton *b : qAsConst(m_actions))
        b->setEnabled(on && !isBusy());
}

QString ToolPage::dateText(qint64 secs)
{
    if (secs <= 0)
        return QString();
    return QLocale().toString(QDateTime::fromSecsSinceEpoch(secs).date(), QLocale::ShortFormat);
}

ResultItem *ToolPage::addRow(QTreeWidgetItem *parent, QTreeWidget *tree, const QStringList &cols)
{
    ResultItem *it = parent ? new ResultItem(parent, cols) : new ResultItem(tree, cols);
    for (int c = 0; c < cols.size(); ++c)
        it->setToolTip(c, cols.at(c));
    return it;
}

void ToolPage::setSize(QTreeWidgetItem *item, int column, qint64 bytes, bool upTo)
{
    item->setText(column, upTo ? tr("up to %1").arg(Format::bytes(bytes)) : Format::bytes(bytes));
    item->setData(column, ResultItem::SortRole, bytes);
    item->setTextAlignment(column, Qt::AlignRight | Qt::AlignVCenter);
}

QList<QTreeWidgetItem *> ToolPage::checkedLeaves() const
{
    QList<QTreeWidgetItem *> out;
    QList<QTreeWidgetItem *> stack;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        stack.append(m_tree->topLevelItem(i));
    while (!stack.isEmpty()) {
        QTreeWidgetItem *it = stack.takeFirst();
        if (it->childCount() == 0) {
            if ((it->flags() & Qt::ItemIsUserCheckable) && it->checkState(0) == Qt::Checked
                && it->data(0, ResultItem::IndexRole).isValid())
                out.append(it);
        } else {
            for (int i = 0; i < it->childCount(); ++i)
                stack.append(it->child(i));
        }
    }
    return out;
}

QString ToolPage::chooseFolder(const QString &current)
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Choose a folder to scan"), current);
    if (dir.isEmpty())
        return {};
    SafePath::RootError err = SafePath::RootError::None;
    const QByteArray root = SafePath::scanRoot(dir, &err);
    if (root.isEmpty()) {
        QMessageBox::information(this, tr("Choose a folder"),
                                 err == SafePath::RootError::System
                                     ? tr("“%1” is a system folder. Disk Control only scans your own files: "
                                          "choose your home folder, a folder inside it or an external drive.").arg(dir)
                                     : tr("“%1” cannot be opened.").arg(dir));
        return {};
    }
    return QFile::decodeName(root);
}

void ToolPage::addFolderChooser(const QString &toolKey)
{
    m_folderKey = toolKey;
    m_folder = m_settings->lastFolder(toolKey);
    if (m_folder.isEmpty() || SafePath::scanRoot(m_folder).isEmpty())
        m_folder = QFile::decodeName(homeCanonical());
    auto *box = new QVBoxLayout;
    box->setSpacing(2);
    box->addWidget(makeLabel(tr("Folder"), 0.9, false, true));
    auto *row = new QHBoxLayout;
    m_folderLabel = makeLabel(QString(), 1.0, true);
    m_folderLabel->setMaximumWidth(320);
    auto show = [this] {
        const QString home = QFile::decodeName(homeCanonical());
        QString shown = m_folder;
        if (shown == home)
            shown = tr("Home folder");
        else if (shown.startsWith(home + QLatin1Char('/')))
            shown = QStringLiteral("~") + shown.mid(home.size());
        m_folderLabel->setText(m_folderLabel->fontMetrics().elidedText(shown, Qt::ElideMiddle, 300));
        m_folderLabel->setToolTip(m_folder);
    };
    show();
    row->addWidget(m_folderLabel);
    auto *change = new PillButton(tr("Change…"));
    connect(change, &QAbstractButton::clicked, this, [this, show] {
        const QString f = chooseFolder(m_folder);
        if (f.isEmpty())
            return;
        m_folder = f;
        m_settings->setLastFolder(m_folderKey, f);
        show();
    });
    row->addWidget(change);
    box->addLayout(row);
    m_options->addLayout(box);
}

QByteArray ToolPage::folder() const
{
    return SafePath::scanRoot(m_folder);
}

QList<QByteArray> ToolPage::excludedFolders() const
{
    QList<QByteArray> out;
    for (const QString &f : m_settings->excludedFolders()) {
        const QByteArray c = Fs::canonical(QFile::encodeName(f));
        if (!c.isEmpty())
            out.append(c);
    }
    // The trash is never searched: its files are already deleted.
    const QByteArray trash = Fs::canonical(Trash::homeTrash());
    if (!trash.isEmpty())
        out.append(trash);
    return out;
}
