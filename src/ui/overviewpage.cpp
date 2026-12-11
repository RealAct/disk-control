// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "overviewpage.h"
#include "appicon.h"
#include "settings.h"
#include "core/format.h"
#include "theme.h"
#include "widgets.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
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
// A partition the system booted from or keeps data on: a real block device that is
// not a loop image, a CD, or a removable or external drive.
bool isLocalPartition(const QStorageInfo &v)
{
    if (!v.isValid() || !v.isReady() || v.bytesTotal() <= 0)
        return false;
    const QString dev = QString::fromLocal8Bit(v.device());
    if (!dev.startsWith(QLatin1String("/dev/")) || dev.startsWith(QLatin1String("/dev/loop")))
        return false;
    const QByteArray fs = v.fileSystemType();
    if (fs == "squashfs" || fs == "iso9660" || fs == "udf")
        return false;
    const QString mount = v.rootPath();
    if (mount.startsWith(QLatin1String("/media/")) || mount.startsWith(QLatin1String("/run/media/")))
        return false;
    // /sys/class/block/sda1 -> .../block/sda/sda1; the disk's "removable" flag is on sda.
    const QString name = QFileInfo(QFileInfo(dev).canonicalFilePath()).fileName();
    const QString sys = QFileInfo(QStringLiteral("/sys/class/block/") + name).canonicalFilePath();
    if (!sys.isEmpty()) {
        const QString disk = QFile::exists(sys + QStringLiteral("/partition")) ? QFileInfo(sys).path() : sys;
        QFile removable(disk + QStringLiteral("/removable"));
        if (removable.open(QIODevice::ReadOnly) && removable.read(4).trimmed() == "1")
            return false;
    }
    return true;
}
} // namespace

OverviewPage::OverviewPage(Settings *settings, QWidget *parent)
    : QWidget(parent)
    , m_settings(settings)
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
                             [this] { emit toolRequested(M::Junk); }, &m_notes[int(M::Junk)]), 1, 0);
    grid->addWidget(toolTile(QStringLiteral(":/icons/large.svg"), tr("Large & old files"),
                             tr("Find the biggest and longest-untouched files in your home folder."), this,
                             [this] { emit toolRequested(M::LargeFiles); }, &m_notes[int(M::LargeFiles)]), 1, 1);
    grid->addWidget(toolTile(QStringLiteral(":/icons/duplicates.svg"), tr("Duplicates"),
                             tr("Spot identical copies of files and keep just one."), this,
                             [this] { emit toolRequested(M::Duplicates); }, &m_notes[int(M::Duplicates)]), 2, 0);
    grid->addWidget(toolTile(QStringLiteral(":/icons/leftovers.svg"), tr("App leftovers"),
                             tr("Settings and caches left behind by apps you removed."), this,
                             [this] { emit toolRequested(M::Leftovers); }, &m_notes[int(M::Leftovers)]), 2, 1);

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
    connect(m_settings, &Settings::changed, this, &OverviewPage::refresh);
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
    auto addBar = [vl, t](const QString &label, qint64 avail, qint64 size, const QString &tip = QString()) {
        const double f = size > 0 ? double(size - avail) / double(size) : 0;
        auto *row = new QHBoxLayout;
        auto *name = makeLabel(label);
        name->setToolTip(tip);
        row->addWidget(name);
        row->addStretch();
        row->addWidget(makeLabel(tr("%1 free of %2").arg(Format::bytes(avail), Format::bytes(size)), 1.0, false, true));
        vl->addLayout(row);
        auto *bar = new UsageBar;
        bar->setFraction(f, t->levelColor(f));
        bar->setToolTip(tip);
        vl->addWidget(bar);
    };
    // The system disk too, when home is on a disk of its own.
    if (home.isValid() && root.isValid() && home.device() != root.device() && root.bytesTotal() > 0)
        addBar(tr("System (/)"), root.bytesAvailable(), root.bytesTotal());
    // Deepin's Data partition, where it keeps the users' files, when it is a partition of its own.
    if (m_settings->showDataPartition()) {
        const QStorageInfo data(QStringLiteral("/data"));
        if (data.isValid() && data.isReady() && data.rootPath() == QLatin1String("/data") && data.bytesTotal() > 0
            && data.device() != root.device())
            addBar(tr("Data (/data)"), data.bytesAvailable(), data.bytesTotal());
    }
    // Every partition of the computer's own disks, each counted once.
    qint64 allSize = 0, allAvail = 0;
    QSet<QByteArray> seen;
    for (const QStorageInfo &v : QStorageInfo::mountedVolumes()) {
        if (!isLocalPartition(v) || seen.contains(v.device()))
            continue;
        seen.insert(v.device());
        allSize += v.bytesTotal();
        allAvail += v.bytesAvailable();
    }
    if (allSize <= 0) { // no block devices visible (a container, say): what is shown above
        allSize = total;
        allAvail = avail;
    }
    addBar(tr("Total disk space"), allAvail, allSize,
           tr("All partitions of this computer's disks, without removable drives."));
}

void OverviewPage::setChecking(SisterApp::Module module)
{
    QLabel *note = m_notes[int(module)];
    if (!note)
        return;
    note->setText(tr("Checking…"));
    note->setVisible(true);
}

void OverviewPage::setMeasure(SisterApp::Module module, qint64 bytes, int items, bool known)
{
    using M = SisterApp::Module;
    QLabel *note = m_notes[int(module)];
    if (!note)
        return;
    if (!known || bytes < 0) {
        note->hide();
        return;
    }
    QString text;
    switch (module) {
    case M::Junk:
        text = bytes > 0 ? tr("%1 can be cleaned").arg(Format::bytes(bytes)) : tr("Nothing to clean");
        break;
    case M::LargeFiles:
        text = items > 0 ? tr("%1 in %n large file(s)", nullptr, items).arg(Format::bytes(bytes)) : tr("No large files found");
        break;
    case M::Duplicates:
        text = bytes > 0 ? tr("%1 can be freed").arg(Format::bytes(bytes)) : tr("No duplicates found");
        break;
    case M::Leftovers:
        text = bytes > 0 ? tr("%1 can be cleaned").arg(Format::bytes(bytes)) : tr("No leftovers found");
        break;
    case M::Overview:
        return;
    }
    note->setText(text);
    note->setVisible(true);
}
