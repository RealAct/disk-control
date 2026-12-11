// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "privileged.h"
#include "config.h"

#include <QFileInfo>

namespace {
const char *kPkexec = "/usr/bin/pkexec";
}

Privileged::Privileged(QObject *parent)
    : QObject(parent)
{
}

bool Privileged::isAvailable() const
{
    return QFileInfo(QString::fromLatin1(kPkexec)).isExecutable()
           && QFileInfo(QStringLiteral(DC_HELPER_PATH)).isExecutable();
}

void Privileged::cleanSystem(const QStringList &words)
{
    static const QStringList allowed = {QStringLiteral("apt"), QStringLiteral("logs"), QStringLiteral("crash"),
                                        QStringLiteral("journal")};
    QStringList args{QStringLiteral("clean-system")};
    for (const QString &a : allowed)
        if (words.contains(a))
            args << a;
    if (args.size() == 1) {
        emit finished(true, 0, 0, QString(), false);
        return;
    }
    start(args);
}

void Privileged::purgeConfigs()
{
    start({QStringLiteral("purge-configs")});
}

void Privileged::start(const QStringList &args)
{
    if (m_proc)
        return;
    if (!isAvailable()) {
        emit finished(false, 0, 0, tr("The privileged helper is not installed (%1).").arg(QStringLiteral(DC_HELPER_PATH)), false);
        return;
    }
    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::SeparateChannels);
    m_proc->setProgram(QString::fromLatin1(kPkexec));
    m_proc->setArguments(QStringList{QStringLiteral("--disable-internal-agent"), QStringLiteral(DC_HELPER_PATH)} + args);
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus status) {
        const QByteArray out = m_proc->readAllStandardOutput();
        const QString err = QString::fromUtf8(m_proc->readAllStandardError()).trimmed();
        m_proc->deleteLater();
        m_proc = nullptr;
        // Result lines: "<word> <bytes>" or "purged <count>". Anything else is ignored.
        qint64 freed = 0;
        int purged = 0;
        for (const QByteArray &line : out.split('\n')) {
            const QList<QByteArray> f = line.trimmed().split(' ');
            if (f.size() != 2)
                continue;
            bool ok = false;
            const qint64 n = f[1].toLongLong(&ok);
            if (!ok || n < 0)
                continue;
            if (f[0] == "purged")
                purged = int(qMin<qint64>(n, 100000));
            else
                freed += n;
        }
        if (status == QProcess::NormalExit && code == 0)
            emit finished(true, freed, purged, QString(), false);
        else if (code == 126 || code == 127)
            emit finished(false, 0, 0, tr("Authorization was cancelled or denied."), true);
        else if (code == 4)
            emit finished(false, freed, purged, tr("Some system files could not be removed."), false);
        else
            emit finished(false, freed, purged,
                          err.isEmpty() ? tr("The helper failed (exit code %1).").arg(code) : err.left(500), false);
    });
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart || !m_proc)
            return;
        m_proc->deleteLater();
        m_proc = nullptr;
        emit finished(false, 0, 0, tr("Could not start pkexec."), false);
    });
    m_proc->start(QIODevice::ReadOnly);
}
