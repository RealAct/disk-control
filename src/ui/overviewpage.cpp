// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "overviewpage.h"
#include "appicon.h"
#include "core/format.h"
#include "theme.h"
#include "widgets.h"

#include <QDir>
#include <QGridLayout>
#include <QLabel>
#include <QStorageInfo>
#include <QVBoxLayout>
#include <functional>

namespace {
QWidget *toolTile(const QString &icon, const QString &title, const QString &desc, QObject *ctx,
                  std::function<void()> onOpen, QLabel **note = nullptr)
{
    auto *card = new Card;
    auto *lay = new QVBoxLayout(card);
    lay->setContentsMargins(18, 16, 18, 16);
    lay->setSpacing(6);
    auto *iconLabel = new QLabel;
    auto setIcon = [iconLabel, icon] {
        iconLabel->setPixmap(tintedIcon(icon, Theme::instance()->accent()).pixmap(28, 28));
    };
    setIcon();
    iconLabel->setFixedSize(28, 28);
    QObject::connect(Theme::instance(), &Theme::changed, iconLabel, setIcon);
    lay->addWidget(iconLabel);
    lay->addWidget(makeLabel(title, 1.1, true));
    auto *d = makeLabel(desc, 0.92, false, true);
    d->setWordWrap(true);
    lay->addWidget(d, 1);
    if (note) {
        *note = makeLabel(QString(), 0.95, true);
        (*note)->setWordWrap(true);
        (*note)->hide();
        lay->addWidget(*note);
    }
    auto *btn = new PillButton(QObject::tr("Open"));
    QObject::connect(btn, &QAbstractButton::clicked, ctx, onOpen);
    auto *row = new QHBoxLayout;
    row->addWidget(btn);
    row->addStretch();
    lay->addLayout(row);
    return card;
}
} // namespace

OverviewPage::OverviewPage(QWidget *parent)
    : QWidget(parent)
{
    auto *grid = new QGridLayout(this);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(14);

    // ---- Storage ----
    auto *main = new Card;
    auto *ml = new QHBoxLayout(main);
    ml->setContentsMargins(24, 18, 24, 18);
    ml->setSpacing(28);
    m_gauge = new RingGauge;
    m_gauge->setMinimumSize(150, 150);
    m_gauge->setMaximumHeight(190);
    ml->addWidget(m_gauge, 4);
    auto *info = new QVBoxLayout;
    info->setSpacing(6);
    m_diskTitle = makeLabel(tr("Storage"), 1.45, true);
    info->addWidget(m_diskTitle);
    info->addSpacing(4);
    m_used = new LegendRow(tr("Used"));
    m_free = new LegendRow(tr("Free"));
    m_total = new LegendRow(tr("Size"));
    info->addWidget(m_used);
    info->addWidget(m_free);
    info->addWidget(m_total);
    info->addSpacing(6);
    m_otherDisks = new QVBoxLayout;
    m_otherDisks->setSpacing(6);
    info->addLayout(m_otherDisks);
    info->addStretch();
    ml->addLayout(info, 6);
    grid->addWidget(main, 0, 0, 1, 2);

    // ---- Tools ----
    using M = SisterApp::Module;
    grid->addWidget(toolTile(QStringLiteral(":/icons/junk.svg"), tr("Junk files"),
                             tr("Caches, logs, thumbnails and trash you no longer need."), this,
                             [this] { emit toolRequested(M::Junk); }, &m_junkNote), 1, 0);
    grid->addWidget(toolTile(QStringLiteral(":/icons/large.svg"), tr("Large & old files"),
                             tr("Find the biggest and longest-untouched files in your home folder."), this,
                             [this] { emit toolRequested(M::LargeFiles); }), 1, 1);
    grid->addWidget(toolTile(QStringLiteral(":/icons/duplicates.svg"), tr("Duplicates"),
                             tr("Spot identical copies of files and keep just one."), this,
                             [this] { emit toolRequested(M::Duplicates); }), 2, 0);
    grid->addWidget(toolTile(QStringLiteral(":/icons/leftovers.svg"), tr("App leftovers"),
                             tr("Settings and caches left behind by apps you removed."), this,
                             [this] { emit toolRequested(M::Leftovers); }), 2, 1);

    // ---- Memory Control ----
    auto *mc = new Card;
    auto *mcl = new QHBoxLayout(mc);
    mcl->setContentsMargins(18, 14, 18, 14);
    mcl->setSpacing(14);
    auto *mcIcon = new QLabel;
    mcIcon->setPixmap(AppIcon::memoryControl().pixmap(40, 40));
    mcIcon->setFixedSize(40, 40);
    mcl->addWidget(mcIcon);
    auto *mcText = new QVBoxLayout;
    mcText->setSpacing(2);
    mcText->addWidget(makeLabel(tr("Memory Control"), 1.1, true));
    auto *mcDesc = makeLabel(tr("Disk Control's sister app: see how your RAM is used and free it up."), 0.92, false, true);
    mcDesc->setWordWrap(true);
    mcText->addWidget(mcDesc);
    mcl->addLayout(mcText, 1);
    auto *mcBtn = new PillButton(tr("Open Memory Control"));
    connect(mcBtn, &QAbstractButton::clicked, this, &OverviewPage::memoryControlRequested);
    mcl->addWidget(mcBtn, 0, Qt::AlignVCenter);
    grid->addWidget(mc, 3, 0, 1, 2);

    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    connect(Theme::instance(), &Theme::changed, this, &OverviewPage::refresh);
    refresh();
}

void OverviewPage::refresh()
{
    const Theme *t = Theme::instance();
    // The disk the home folder is on is the one the tools clean.
    const QStorageInfo home(QDir::homePath());
    const QStorageInfo root = QStorageInfo::root();
    const QStorageInfo &main = home.isValid() && home.bytesTotal() > 0 ? home : root;
    const qint64 total = main.bytesTotal(), avail = main.bytesAvailable();
    const qint64 used = total > avail ? total - avail : 0;
    const double f = total > 0 ? double(used) / double(total) : 0;
    m_gauge->setValues(f, 0, f, tr("used"));
    m_diskTitle->setText(main.isRoot() ? tr("Storage") : tr("Home folder disk"));
    m_used->setValue(Format::bytes(used), t->levelColor(f));
    m_free->setValue(Format::bytes(avail), t->freeColor());
    m_total->setValue(Format::bytes(total), t->track());

    // The system disk too, when home is on a disk of its own.
    if (m_otherHost) {
        m_otherDisks->removeWidget(m_otherHost);
        m_otherHost->hide();
        m_otherHost->deleteLater();
    }
    m_otherHost = new QWidget;
    auto *vl = new QVBoxLayout(m_otherHost);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(6);
    m_otherDisks->addWidget(m_otherHost);
    if (home.isValid() && root.isValid() && home.device() != root.device() && root.bytesTotal() > 0) {
        const qint64 rt = root.bytesTotal(), ra = root.bytesAvailable();
        const double rf = rt > 0 ? double(rt - ra) / double(rt) : 0;
        auto *row = new QHBoxLayout;
        row->addWidget(makeLabel(tr("System (/)")));
        row->addStretch();
        row->addWidget(makeLabel(tr("%1 free of %2").arg(Format::bytes(ra), Format::bytes(rt)), 1.0, false, true));
        vl->addLayout(row);
        auto *bar = new UsageBar;
        bar->setFraction(rf, t->levelColor(rf));
        vl->addWidget(bar);
    }
}

void OverviewPage::setJunkBytes(qint64 bytes)
{
    m_junkNote->setVisible(true);
    m_junkNote->setText(bytes > 0 ? tr("%1 can be cleaned").arg(Format::bytes(bytes)) : tr("Nothing to clean"));
}
