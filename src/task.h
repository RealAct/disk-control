// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include "core/fsutil.h"

#include <QObject>
#include <QPointer>
#include <functional>

class QThread;

// Runs one piece of work (a scan, a clean-up) on a worker thread at low priority,
// then calls `done` back on the GUI thread. Progress is read from the counters by
// a timer instead of being signalled, so a fast scan cannot flood the GUI.
class Task : public QObject
{
    Q_OBJECT
public:
    explicit Task(QObject *parent = nullptr);
    ~Task() override; // cancels and waits

    bool isRunning() const { return m_thread != nullptr; }
    void run(std::function<void(Task *)> work, std::function<void()> done);
    void cancel();
    bool isCancelled() const { return cancelFlag.load(); }

    CancelFlag cancelFlag{false};
    std::atomic<qint64> files{0};
    std::atomic<qint64> bytes{0};
    std::atomic<int> items{0};

signals:
    void finished();

private:
    QThread *m_thread = nullptr;
};
