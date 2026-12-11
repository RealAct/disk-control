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
#include <QLocale>
#include <QStorageInfo>
#include <QStringList>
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
        // Every tool is measured when the window first opens.
        *note = makeLabel(QObject::tr("Checking…"), 0.95, true);
        (*note)->setWordWrap(true);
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
        QFile ro(sys + QStringLiteral("/ro")); // read-only images the system mounts for itself
        if (ro.open(QIODevice::ReadOnly) && ro.read(4).trimmed() == "1")
            return false;
        const QString disk = QFile::exists(sys + QStringLiteral("/partition")) ? QFileInfo(sys).path() : sys;
        QFile removable(disk + QStringLiteral("/removable"));
        if (removable.open(QIODevice::ReadOnly) && removable.read(4).trimmed() == "1")
            return false;
    }
    return true;
}
QString canonicalDevice(const QByteArray &device)
{
    const QString d = QString::fromLocal8Bit(device);
    const QString c = QFileInfo(d).canonicalFilePath();
    return c.isEmpty() ? d : c;
}

// The whole disks a block device lives on: sda for /dev/sda2, and the disks under an
// LVM, LUKS or RAID device (followed through /sys/class/block/<dev>/slaves).
void diskNames(const QString &sysDir, QSet<QString> *out, int depth = 0)
{
    if (sysDir.isEmpty() || depth > 8)
        return;
    const QStringList slaves = QDir(sysDir + QStringLiteral("/slaves")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (!slaves.isEmpty()) {
        for (const QString &s : slaves)
            diskNames(QFileInfo(sysDir + QStringLiteral("/slaves/") + s).canonicalFilePath(), out, depth + 1);
        return;
    }
    if (QFile::exists(sysDir + QStringLiteral("/partition")))
        out->insert(QFileInfo(QFileInfo(sysDir).path()).fileName());
    else
        out->insert(QFileInfo(sysDir).fileName());
}

QByteArray readSys(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.read(64).trimmed() : QByteArray();
}

// "512 GB" or "2 TB", as disks are sold (1 GB = 1000 MB).
QString nominalSize(qint64 bytes)
{
    const double gb = double(bytes) / 1e9;
    if (gb < 1000)
        return OverviewPage::tr("%1 GB").arg(qRound(gb));
    const double tb = gb / 1000;
    return OverviewPage::tr("%1 TB").arg(QLocale().toString(tb, 'f', qAbs(tb - qRound(tb)) < 0.05 ? 0 : 1));
}

// Deepin's Data partition: the one labelled _dde_data by its installer, else whatever is
// mounted on /data, else the partition of its own that holds the home folder.
QStorageInfo dataPartition(const QStorageInfo &home, const QStorageInfo &root)
{
    const QString labelled = QFileInfo(QStringLiteral("/dev/disk/by-label/_dde_data")).canonicalFilePath();
    if (!labelled.isEmpty()) {
        QStorageInfo best;
        for (const QStorageInfo &v : QStorageInfo::mountedVolumes()) {
            if (!v.isValid() || !v.isReady() || canonicalDevice(v.device()) != labelled)
                continue;
            if (!best.isValid() || v.rootPath() == QLatin1String("/data") || (best.rootPath() != QLatin1String("/data")
                                                                              && v.rootPath().size() < best.rootPath().size()))
                best = v;
        }
        if (best.isValid())
            return best;
    }
    const QStorageInfo data(QStringLiteral("/data"));
    if (data.isValid() && data.isReady() && data.rootPath() == QLatin1String("/data") && data.device() != root.device())
        return data;
    if (home.isValid() && home.isReady() && root.isValid() && home.device() != root.device())
        return home;
    return {};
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
    // What the colours in the gauge stand for: the four things Disk Control cleans.
    const Theme *th = Theme::instance();
    auto *legend = new QVBoxLayout;
    legend->setSpacing(4);
    legend->addStretch();
    const std::pair<QString, QColor> keys[] = {{tr("Junk files"), th->junkColor()},
                                               {tr("Large & old files"), th->largeColor()},
                                               {tr("Duplicates"), th->duplicatesColor()},
                                               {tr("App leftovers"), th->leftoversColor()},
                                               // The rest of the used space on this disk: the user's own files and app data.
                                               {tr("Other files"), th->otherUsedColor()}};
    for (const auto &k : keys) {
        auto *row = new LegendRow(k.first);
        row->setValue(QString(), k.second);
        row->setMinimumWidth(row->fontMetrics().horizontalAdvance(k.first) + 24); // never cut off
        legend->addWidget(row);
        if (&k == &keys[4]) // the grey follows the light or dark theme
            connect(Theme::instance(), &Theme::changed, row,
                    [row] { row->setValue(QString(), Theme::instance()->otherUsedColor()); });
    }
    legend->addStretch();
    ml->addLayout(legend, 3);
    auto *gaugeBox = new QVBoxLayout;
    gaugeBox->setSpacing(6);
    m_gauge = new RingGauge;
    m_gauge->setMinimumSize(150, 150);
    m_gauge->setMaximumHeight(190);
    gaugeBox->addWidget(m_gauge, 1);
    m_reclaim = makeLabel(QString(), 0.95, true);
    m_reclaim->setAlignment(Qt::AlignHCenter);
    m_reclaim->setWordWrap(true);
    gaugeBox->addWidget(m_reclaim);
    ml->addLayout(gaugeBox, 4);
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
    m_homeTotal = total;
    m_homeUsed = used;
    updateGauge();
    m_diskTitle->setText(main.isRoot() ? tr("Storage") : tr("Home folder disk"));
    m_used->setValue(Format::bytes(used), t->accent());
    Q_UNUSED(f)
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
        const QStorageInfo data = dataPartition(home, root);
        if (data.isValid() && data.bytesTotal() > 0)
            // Deepin can mount the partition in several places (/var, /home, /opt…): name it by
            // where it lives only when that is the familiar /data.
            addBar(data.rootPath() == QLatin1String("/data") ? tr("Data (/data)") : tr("Data partition"),
                   data.bytesAvailable(), data.bytesTotal());
    }
    // The computer's own disks, whole: their size as the disk reports it (what Deepin Disk
    // Manager shows), and the free space of their mounted partitions, each counted once.
    qint64 partSize = 0, allAvail = 0;
    QSet<QString> seen, disks;
    for (const QStorageInfo &v : QStorageInfo::mountedVolumes()) {
        const QString dev = canonicalDevice(v.device());
        if (!isLocalPartition(v) || seen.contains(dev))
            continue;
        seen.insert(dev);
        partSize += v.bytesTotal();
        allAvail += v.bytesAvailable();
        diskNames(QFileInfo(QStringLiteral("/sys/class/block/") + QFileInfo(dev).fileName()).canonicalFilePath(), &disks);
    }
    qint64 diskSize = 0;
    QStringList kinds;
    for (const QString &d : qAsConst(disks)) {
        const qint64 sectors = readSys(QStringLiteral("/sys/block/") + d + QStringLiteral("/size")).toLongLong();
        if (sectors <= 0)
            continue;
        diskSize += sectors * 512; // the kernel always counts 512-byte sectors here
        const bool ssd = readSys(QStringLiteral("/sys/block/") + d + QStringLiteral("/queue/rotational")) == "0";
        kinds << tr("%1 %2").arg(nominalSize(sectors * 512), ssd ? tr("SSD") : tr("HDD"));
    }
    QString label = tr("Total disk space");
    if (diskSize < partSize) { // no disk information (a container, say): the partitions
        diskSize = partSize;
    } else if (kinds.size() == 1) {
        label = tr("Total disk space (%1)").arg(kinds.first());
    }
    if (diskSize <= 0) { // nothing visible at all: what is shown above
        diskSize = total;
        allAvail = avail;
    }
    addBar(label, allAvail, diskSize,
           tr("The whole size of this computer's disks, without removable drives. Disks are sold in "
              "1000-based units, so a 512 GB disk holds %1 as counted here (1 GB = 1024 MB). Space outside "
              "the mounted partitions (boot, swap, unallocated) counts as used.")
               .arg(Format::bytes(qint64(512) * 1000 * 1000 * 1000)));
}

void OverviewPage::updateGauge()
{
    const Theme *t = Theme::instance();
    using M = SisterApp::Module;
    const double total = m_homeTotal > 0 ? double(m_homeTotal) : 1.0;
    const std::pair<M, QColor> order[] = {{M::Junk, t->junkColor()},
                                          {M::LargeFiles, t->largeColor()},
                                          {M::Duplicates, t->duplicatesColor()},
                                          {M::Leftovers, t->leftoversColor()}};
    QVector<RingGauge::Segment> segs;
    qint64 reclaim = 0;
    bool pending = false;
    for (const auto &o : order) {
        const qint64 b = m_found[int(o.first)];
        if (b < 0)
            pending = true;
        segs.append({qMax<qint64>(0, b) / total, o.second});
        reclaim += qMax<qint64>(0, b);
    }
    m_gauge->setSegments(segs, double(m_homeUsed) / total, t->otherUsedColor(), tr("used"));
    if (reclaim > 0)
        m_reclaim->setText(pending ? tr("At least %1 can be reclaimed so far").arg(Format::bytes(reclaim))
                                   : tr("Up to %1 can be reclaimed").arg(Format::bytes(reclaim)));
    else
        m_reclaim->setText(pending ? tr("Checking what can be reclaimed…") : tr("Nothing to reclaim"));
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
    if (module != M::Overview) {
        m_found[int(module)] = known ? qMax<qint64>(0, bytes) : 0;
        updateGauge();
    }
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
