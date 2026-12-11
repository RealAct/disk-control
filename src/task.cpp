// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "task.h"

#include <QThread>

Task::Task(QObject *parent)
    : QObject(parent)
{
}

Task::~Task()
{
    if (m_thread) {
        cancelFlag = true;
        m_thread->wait();
        delete m_thread;
    }
}

void Task::run(std::function<void(Task *)> work, std::function<void()> done)
{
    if (m_thread)
        return;
    cancelFlag = false;
    files = 0;
    bytes = 0;
    items = 0;
    m_thread = QThread::create([this, work] {
        Fs::lowerThreadPriority();
        work(this);
    });
    connect(m_thread, &QThread::finished, this, [this, done] {
        m_thread->deleteLater();
        m_thread = nullptr;
        if (done)
            done();
        emit finished();
    });
    m_thread->start(QThread::LowPriority);
}

void Task::cancel()
{
    cancelFlag = true;
}
