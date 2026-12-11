// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include <QObject>
#include <QSettings>
#include <QStringList>

// Typed wrapper around the user's settings (~/.config/disk-control/disk-control.ini).
class Settings : public QObject
{
    Q_OBJECT
public:
    enum class CloseAction { HideToTray, MinimizeToDock, Quit };

    explicit Settings(QObject *parent = nullptr);

    bool showTrayIcon() const;
    void setShowTrayIcon(bool v);
    CloseAction closeAction() const;
    void setCloseAction(CloseAction v);

    bool includeHidden() const;
    void setIncludeHidden(bool v);
    bool sameFileSystem() const;
    void setSameFileSystem(bool v);
    int tempAgeDays() const;      // 1..90
    void setTempAgeDays(int v);
    int leftoverUnusedDays() const; // 30..730
    void setLeftoverUnusedDays(int v);
    QStringList excludedFolders() const;
    void setExcludedFolders(const QStringList &v);

    // Overview: also show Deepin's Data partition (/data) when it is a partition of its own.
    bool showDataPartition() const;
    void setShowDataPartition(bool v);

    bool lowSpaceWarning() const;
    void setLowSpaceWarning(bool v);
    int lowSpacePercent() const;  // 3..50
    void setLowSpacePercent(int v);

    // Remembered choices on the tool pages.
    QString lastFolder(const QString &tool) const;
    void setLastFolder(const QString &tool, const QString &folder);
    int choice(const QString &key, int fallback) const;
    void setChoice(const QString &key, int v);

signals:
    void changed();

private:
    QSettings m_s;
};
