// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "settings.h"

Settings::Settings(QObject *parent)
    : QObject(parent)
    , m_s(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("disk-control"), QStringLiteral("disk-control"))
{
}

bool Settings::showTrayIcon() const { return m_s.value(QStringLiteral("tray/show"), true).toBool(); }
void Settings::setShowTrayIcon(bool v) { m_s.setValue(QStringLiteral("tray/show"), v); emit changed(); }

Settings::CloseAction Settings::closeAction() const
{
    const QString v = m_s.value(QStringLiteral("window/close"), QStringLiteral("tray")).toString();
    if (v == QLatin1String("dock"))
        return CloseAction::MinimizeToDock;
    if (v == QLatin1String("quit"))
        return CloseAction::Quit;
    return CloseAction::HideToTray;
}
void Settings::setCloseAction(CloseAction v)
{
    m_s.setValue(QStringLiteral("window/close"), v == CloseAction::MinimizeToDock ? QStringLiteral("dock")
                                                 : v == CloseAction::Quit         ? QStringLiteral("quit")
                                                                                  : QStringLiteral("tray"));
    emit changed();
}

bool Settings::includeHidden() const { return m_s.value(QStringLiteral("scan/hidden"), false).toBool(); }
void Settings::setIncludeHidden(bool v) { m_s.setValue(QStringLiteral("scan/hidden"), v); emit changed(); }
bool Settings::sameFileSystem() const { return m_s.value(QStringLiteral("scan/oneDisk"), true).toBool(); }
void Settings::setSameFileSystem(bool v) { m_s.setValue(QStringLiteral("scan/oneDisk"), v); emit changed(); }

int Settings::tempAgeDays() const { return qBound(1, m_s.value(QStringLiteral("junk/tempDays"), 7).toInt(), 90); }
void Settings::setTempAgeDays(int v) { m_s.setValue(QStringLiteral("junk/tempDays"), qBound(1, v, 90)); emit changed(); }

int Settings::leftoverUnusedDays() const
{
    return qBound(30, m_s.value(QStringLiteral("leftovers/unusedDays"), 90).toInt(), 730);
}
void Settings::setLeftoverUnusedDays(int v)
{
    m_s.setValue(QStringLiteral("leftovers/unusedDays"), qBound(30, v, 730));
    emit changed();
}

QStringList Settings::excludedFolders() const { return m_s.value(QStringLiteral("scan/exclude")).toStringList(); }
void Settings::setExcludedFolders(const QStringList &v) { m_s.setValue(QStringLiteral("scan/exclude"), v); emit changed(); }

bool Settings::showDataPartition() const { return m_s.value(QStringLiteral("overview/dataPartition"), true).toBool(); }
void Settings::setShowDataPartition(bool v) { m_s.setValue(QStringLiteral("overview/dataPartition"), v); emit changed(); }
bool Settings::lowSpaceWarning() const { return m_s.value(QStringLiteral("alerts/lowSpace"), true).toBool(); }
void Settings::setLowSpaceWarning(bool v) { m_s.setValue(QStringLiteral("alerts/lowSpace"), v); emit changed(); }
int Settings::lowSpacePercent() const { return qBound(3, m_s.value(QStringLiteral("alerts/lowSpacePercent"), 10).toInt(), 50); }
void Settings::setLowSpacePercent(int v) { m_s.setValue(QStringLiteral("alerts/lowSpacePercent"), qBound(3, v, 50)); emit changed(); }

QString Settings::lastFolder(const QString &tool) const { return m_s.value(QStringLiteral("folders/") + tool).toString(); }
void Settings::setLastFolder(const QString &tool, const QString &folder) { m_s.setValue(QStringLiteral("folders/") + tool, folder); }
int Settings::choice(const QString &key, int fallback) const { return m_s.value(QStringLiteral("choices/") + key, fallback).toInt(); }
void Settings::setChoice(const QString &key, int v) { m_s.setValue(QStringLiteral("choices/") + key, v); }
