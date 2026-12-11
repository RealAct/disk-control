// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QStringList>

// Runs the privileged helper through pkexec. The helper path is fixed at build time
// and the arguments come from a fixed set of words; no path or user text reaches root.
class Privileged : public QObject
{
    Q_OBJECT
public:
    explicit Privileged(QObject *parent = nullptr);

    bool isAvailable() const;
    bool isBusy() const { return m_proc != nullptr; }
    // words: any of "apt", "logs", "crash", "journal" (others are dropped).
    void cleanSystem(const QStringList &words);
    // Purges the settings of removed packages (the helper finds them itself).
    void purgeConfigs();

signals:
    // freed: bytes released; purged: packages purged. denied: polkit said no or was cancelled.
    void finished(bool ok, qint64 freed, int purged, const QString &message, bool denied);

private:
    void start(const QStringList &args);
    QPointer<QProcess> m_proc;
};
