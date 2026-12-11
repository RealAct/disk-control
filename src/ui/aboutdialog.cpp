// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "aboutdialog.h"
#include "config.h"
#include "credits.h"
#include "appicon.h"
#include "theme.h"
#include "widgets.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace {
QLabel *link(const QString &url)
{
    auto *l = new QLabel(QStringLiteral("<a href=\"%1\">%1</a>").arg(url.toHtmlEscaped()));
    l->setTextFormat(Qt::RichText);
    l->setOpenExternalLinks(true);
    l->setTextInteractionFlags(Qt::TextBrowserInteraction);
    l->setAlignment(Qt::AlignCenter);
    return l;
}

QLabel *centered(QLabel *l)
{
    l->setAlignment(Qt::AlignCenter);
    l->setWordWrap(true);
    return l;
}
}

AboutDialog::AboutDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("About Disk Control"));
    setWindowIcon(AppIcon::plain());
    setFixedWidth(440);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 16, 24, 24);
    root->setSpacing(12);
    // Grow to fit the content: never squeeze the icon or wrapped text.
    root->setSizeConstraint(QLayout::SetMinimumSize);

    // ---- Centered segmented switch ----
    auto *switchRow = new QHBoxLayout;
    switchRow->setSpacing(8);
    auto *aboutBtn = new PillButton(tr("About"));
    auto *creditsBtn = new PillButton(tr("Credits"));
    auto *group = new QButtonGroup(this);
    for (PillButton *b : {aboutBtn, creditsBtn}) {
        b->setCheckable(true);
        b->setMinimumWidth(110);
        group->addButton(b);
    }
    aboutBtn->setChecked(true);
    switchRow->addStretch();
    switchRow->addWidget(aboutBtn);
    switchRow->addWidget(creditsBtn);
    switchRow->addStretch();
    root->addLayout(switchRow);

    auto *pages = new QStackedWidget;
    root->addWidget(pages);
    connect(aboutBtn, &QAbstractButton::clicked, pages, [pages] { pages->setCurrentIndex(0); });
    connect(creditsBtn, &QAbstractButton::clicked, pages, [pages] { pages->setCurrentIndex(1); });

    // ---- About ----
    auto *about = new QWidget;
    auto *lay = new QVBoxLayout(about);
    lay->setContentsMargins(0, 8, 0, 0);
    lay->setSpacing(8);
    auto *icon = new QLabel;
    icon->setPixmap(AppIcon::plain().pixmap(96, 96));
    icon->setFixedSize(96, 96);
    icon->setScaledContents(true);
    lay->addWidget(icon, 0, Qt::AlignHCenter);
    lay->addSpacing(12);
    lay->addWidget(centered(makeLabel(tr("Disk Control"), 1.6, true)));
    lay->addWidget(centered(makeLabel(tr("Version %1").arg(QStringLiteral(DC_VERSION)), 1.0, false, true)));
    lay->addSpacing(8);
    lay->addWidget(centered(makeLabel(tr("Clean junk files, find large and old files, spot duplicates and remove what uninstalled apps left behind. "
                                         "Made for Deepin and other Debian-based desktops."))));
    lay->addSpacing(8);
    lay->addWidget(centered(makeLabel(tr("Created by %1 for %2").arg(QStringLiteral(DC_AUTHOR), QString::fromUtf8(DC_COMMUNITY_NAME)))));
    lay->addWidget(link(QString::fromUtf8(DC_COMMUNITY_URL)));
    lay->addSpacing(8);
    lay->addWidget(centered(makeLabel(tr("Licensed under the GNU GPL, version 3 or later."), 0.9, false, true)));
    pages->addWidget(about);

    // ---- Credits ----
    auto *credits = new QWidget;
    auto *cl = new QVBoxLayout(credits);
    cl->setContentsMargins(0, 8, 0, 0);
    cl->setSpacing(8);
    cl->addStretch();
    cl->addWidget(centered(makeLabel(tr("Created by %1").arg(QStringLiteral(DC_AUTHOR)), 1.2, true)));
    cl->addSpacing(12);
    cl->addWidget(link(QStringLiteral(DC_AUTHOR_URL)));
    cl->addSpacing(16);
    // The logo's outlines are white: on a light theme use the copy drawn in dark grey.
    const qreal dpr = devicePixelRatioF();
    QPixmap logo(Theme::instance()->isDark() ? QStringLiteral(":/icons/spider-logo.png")
                                             : QStringLiteral(":/icons/spider-logo-dark.png"));
    logo = logo.scaledToHeight(qRound(88 * dpr), Qt::SmoothTransformation);
    logo.setDevicePixelRatio(dpr);
    auto *logoLabel = new QLabel;
    logoLabel->setPixmap(logo);
    logoLabel->setAlignment(Qt::AlignCenter);
    logoLabel->setAccessibleName(QStringLiteral("RealAct"));
    cl->addWidget(logoLabel, 0, Qt::AlignHCenter);
    cl->addStretch();
    pages->addWidget(credits);
}
