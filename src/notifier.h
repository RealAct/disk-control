// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include <QObject>

// Desktop notifications over org.freedesktop.Notifications (Deepin's dde-osd serves it).
class Notifier : public QObject
{
    Q_OBJECT
public:
    explicit Notifier(QObject *parent = nullptr);
    void notify(const QString &summary, const QString &body, bool offerClean);

signals:
    void cleanRequested();
    void openRequested();

private slots:
    void onActionInvoked(uint id, const QString &action);

private:
    uint m_lastId = 0;
};
