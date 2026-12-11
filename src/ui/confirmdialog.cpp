// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "confirmdialog.h"
#include "appicon.h"
#include "widgets.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>

ConfirmDialog::ConfirmDialog(QWidget *parent, const QString &title, const QString &message, const QStringList &items,
                             const QString &action, bool danger)
    : QDialog(parent)
{
    setWindowTitle(title);
    setWindowIcon(AppIcon::plain());
    setMinimumWidth(520);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(24, 20, 24, 20);
    lay->setSpacing(12);
    lay->addWidget(makeLabel(title, 1.25, true));
    auto *msg = makeLabel(message);
    msg->setWordWrap(true);
    lay->addWidget(msg);

    auto *card = new Card;
    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(8, 8, 8, 8);
    auto *list = new QListWidget;
    list->setFrameShape(QFrame::NoFrame);
    list->setStyleSheet(QStringLiteral("QListWidget { background: transparent; }"));
    list->setTextElideMode(Qt::ElideMiddle);
    list->setSelectionMode(QAbstractItemView::NoSelection);
    const int shown = qMin(int(items.size()), 500);
    for (int i = 0; i < shown; ++i) {
        auto *it = new QListWidgetItem(items.at(i), list);
        it->setToolTip(items.at(i));
    }
    if (items.size() > shown)
        new QListWidgetItem(tr("…and %n more", nullptr, int(items.size() - shown)), list);
    list->setMinimumHeight(qMin(240, list->sizeHintForRow(0) * (shown + 1) + 8));
    cl->addWidget(list);
    lay->addWidget(card, 1);

    auto *row = new QHBoxLayout;
    row->addStretch();
    auto *cancel = new PillButton(tr("Cancel"));
    auto *go = new PillButton(action, danger ? PillButton::Danger : PillButton::Primary);
    row->addWidget(cancel);
    row->addWidget(go);
    lay->addLayout(row);
    connect(cancel, &QAbstractButton::clicked, this, &QDialog::reject);
    connect(go, &QAbstractButton::clicked, this, &QDialog::accept);
    cancel->setFocus();
    resize(qMax(560, sizeHint().width()), qMin(560, sizeHint().height()));
}

bool ConfirmDialog::ask(QWidget *parent, const QString &title, const QString &message, const QStringList &items,
                        const QString &action, bool danger)
{
    ConfirmDialog d(parent, title, message, items, action, danger);
    return d.exec() == QDialog::Accepted;
}
