// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "optionsdialog.h"
#include "appicon.h"
#include "autostart.h"
#include "core/safepath.h"
#include "settings.h"
#include "sisterapp.h"
#include "widgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QListWidget>
#include <QScreen>
#include <QScrollArea>
#include <QSpinBox>
#include <QStyle>
#include <QVBoxLayout>

namespace {
QWidget *section(const QString &title, QLayout *content)
{
    auto *box = new QWidget;
    auto *v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(8);
    v->addWidget(makeLabel(title, 1.1, true));
    auto *card = new Card;
    content->setContentsMargins(16, 12, 16, 12);
    card->setLayout(content);
    v->addWidget(card);
    return box;
}
}

OptionsDialog::OptionsDialog(Settings *s, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Options"));
    setWindowIcon(AppIcon::plain());
    setMinimumWidth(540);
    // The sections scroll, so the dialog fits small screens.
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->setAutoFillBackground(false);
    auto *content = new QWidget;
    content->setAutoFillBackground(false);
    scroll->setWidget(content);
    outer->addWidget(scroll);
    auto *root = new QVBoxLayout(content);
    root->setContentsMargins(20, 16, 20, 20);
    root->setSpacing(16);

    // ---- General ----
    auto *general = new QVBoxLayout;
    auto *login = new QCheckBox(tr("Start Disk Control in the system tray at login"));
    login->setChecked(Autostart::isEnabled());
    connect(login, &QCheckBox::toggled, this, [login](bool on) {
        if (!Autostart::setEnabled(on)) {
            QSignalBlocker b(login);
            login->setChecked(!on);
        }
    });
    general->addWidget(login);
    auto *tray = new QCheckBox(tr("Show icon in the system tray"));
    tray->setChecked(s->showTrayIcon());
    connect(tray, &QCheckBox::toggled, s, &Settings::setShowTrayIcon);
    general->addWidget(tray);
    auto *closeRow = new QHBoxLayout;
    closeRow->addWidget(new QLabel(tr("Closing the window:")));
    auto *close = new QComboBox;
    close->addItem(tr("Hide to the system tray"));
    close->addItem(tr("Minimize to the dock"));
    close->addItem(tr("Quit Disk Control"));
    close->setCurrentIndex(int(s->closeAction()));
    connect(close, QOverload<int>::of(&QComboBox::currentIndexChanged), s,
            [s](int i) { s->setCloseAction(Settings::CloseAction(i)); });
    closeRow->addWidget(close, 1);
    general->addLayout(closeRow);
    root->addWidget(section(tr("General"), general));

    // ---- Overview ----
    auto *overview = new QVBoxLayout;
    auto *data = new QCheckBox(tr("Show the Data partition (/data)"));
    data->setToolTip(tr("Deepin keeps your files on a Data partition of its own. Shown only when /data is a separate partition."));
    data->setChecked(s->showDataPartition());
    connect(data, &QCheckBox::toggled, s, &Settings::setShowDataPartition);
    overview->addWidget(data);
    root->addWidget(section(tr("Overview"), overview));

    // ---- Low disk space ----
    auto *alertLay = new QHBoxLayout;
    auto *alert = new QCheckBox(tr("Warn me when free space falls below"));
    alert->setChecked(s->lowSpaceWarning());
    auto *pct = new QSpinBox;
    pct->setRange(3, 50);
    pct->setSuffix(QStringLiteral("%"));
    pct->setValue(s->lowSpacePercent());
    pct->setEnabled(alert->isChecked());
    connect(alert, &QCheckBox::toggled, s, &Settings::setLowSpaceWarning);
    connect(alert, &QCheckBox::toggled, pct, &QWidget::setEnabled);
    connect(pct, QOverload<int>::of(&QSpinBox::valueChanged), s, &Settings::setLowSpacePercent);
    alertLay->addWidget(alert);
    alertLay->addWidget(pct);
    alertLay->addStretch();
    root->addWidget(section(tr("Notifications"), alertLay));

    // ---- Scanning ----
    auto *scan = new QFormLayout;
    scan->setLabelAlignment(Qt::AlignLeft);
    auto *hidden = new QCheckBox(tr("Include hidden files by default"));
    hidden->setChecked(s->includeHidden());
    connect(hidden, &QCheckBox::toggled, s, &Settings::setIncludeHidden);
    scan->addRow(hidden);
    auto *oneDisk = new QCheckBox(tr("Stay on the disk of the chosen folder"));
    oneDisk->setToolTip(tr("Do not look inside other disks mounted below the folder."));
    oneDisk->setChecked(s->sameFileSystem());
    connect(oneDisk, &QCheckBox::toggled, s, &Settings::setSameFileSystem);
    scan->addRow(oneDisk);
    auto *tempDays = new QSpinBox;
    tempDays->setRange(1, 90);
    tempDays->setSuffix(tr(" days"));
    tempDays->setValue(s->tempAgeDays());
    connect(tempDays, QOverload<int>::of(&QSpinBox::valueChanged), s, &Settings::setTempAgeDays);
    scan->addRow(tr("Temporary files are junk after"), tempDays);
    auto *unused = new QSpinBox;
    unused->setRange(30, 730);
    unused->setSuffix(tr(" days"));
    unused->setValue(s->leftoverUnusedDays());
    connect(unused, QOverload<int>::of(&QSpinBox::valueChanged), s, &Settings::setLeftoverUnusedDays);
    scan->addRow(tr("Unmatched app folders count after"), unused);
    root->addWidget(section(tr("Scanning"), scan));

    // ---- Folders to skip ----
    auto *skip = new QVBoxLayout;
    auto *hint = makeLabel(tr("Large & old files and Duplicates never look inside these folders."), 0.92, false, true);
    hint->setWordWrap(true);
    skip->addWidget(hint);
    auto *list = new QListWidget;
    list->setMinimumHeight(90);
    list->setMaximumHeight(150);
    list->addItems(s->excludedFolders());
    skip->addWidget(list);
    auto *btns = new QHBoxLayout;
    auto *add = new PillButton(tr("Add…"));
    auto *remove = new PillButton(tr("Remove"));
    btns->addWidget(add);
    btns->addWidget(remove);
    btns->addStretch();
    skip->addLayout(btns);
    auto save = [s, list] {
        QStringList v;
        for (int i = 0; i < list->count(); ++i)
            v << list->item(i)->text();
        s->setExcludedFolders(v);
    };
    connect(add, &QAbstractButton::clicked, this, [this, list, save] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Folder to skip"), QDir::homePath());
        if (d.isEmpty() || !list->findItems(d, Qt::MatchExactly).isEmpty())
            return;
        list->addItem(d);
        save();
    });
    connect(remove, &QAbstractButton::clicked, this, [list, save] {
        delete list->currentItem();
        save();
    });
    root->addWidget(section(tr("Folders to skip"), skip));

    // ---- Memory Control ----
    auto *mc = new QVBoxLayout;
    const QString mcPath = SisterApp::memoryControlPath();
    auto *mcStatus = makeLabel(mcPath.isEmpty() ? tr("Memory Control is not installed.")
                                                : tr("Memory Control is installed: %1").arg(mcPath),
                               0.92, false, true);
    mcStatus->setWordWrap(true);
    mc->addWidget(mcStatus);
    root->addWidget(section(tr("Memory Control"), mc));
    root->addStretch();

    const QScreen *screen = parent ? parent->screen() : QGuiApplication::primaryScreen();
    const int maxH = screen ? screen->availableGeometry().height() - 120 : 640;
    const int sb = style()->pixelMetric(QStyle::PM_ScrollBarExtent);
    resize(qMax(580, content->sizeHint().width() + sb + 8), qMin(content->sizeHint().height() + 4, qMax(400, maxH)));
}
