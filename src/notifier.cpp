// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "notifier.h"
#include "config.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace {
const QString kService = QStringLiteral("org.freedesktop.Notifications");
const QString kPath = QStringLiteral("/org/freedesktop/Notifications");
}

Notifier::Notifier(QObject *parent)
    : QObject(parent)
{
    QDBusConnection::sessionBus().connect(kService, kPath, kService, QStringLiteral("ActionInvoked"),
                                          this, SLOT(onActionInvoked(uint, QString)));
}

void Notifier::notify(const QString &summary, const QString &body, bool offerClean)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kService, QStringLiteral("Notify"));
    QStringList actions;
    if (offerClean)
        actions << QStringLiteral("clean") << tr("Clean Junk Files");
    actions << QStringLiteral("default") << tr("Open");
    QVariantMap hints;
    hints.insert(QStringLiteral("desktop-entry"), QStringLiteral(DC_APP_ID));
    m << tr("Disk Control") << m_lastId /* replace our previous bubble */ << QStringLiteral(DC_APP_ID)
      << summary << body << actions << hints << int(10000);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<uint> r = *w;
        if (r.isValid())
            m_lastId = r.value();
        w->deleteLater();
    });
}

void Notifier::onActionInvoked(uint id, const QString &action)
{
    if (id == 0 || id != m_lastId) // only react to our own bubbles
        return;
    if (action == QLatin1String("clean"))
        emit cleanRequested();
    else
        emit openRequested();
}
