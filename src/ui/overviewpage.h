// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include "sisterapp.h"

#include <QPointer>
#include <QWidget>

class QLabel;
class Settings;
class QVBoxLayout;
class RingGauge;
class LegendRow;

// Disk usage at a glance, the four tools, and the way over to Memory Control.
class OverviewPage : public QWidget
{
    Q_OBJECT
public:
    explicit OverviewPage(Settings *settings, QWidget *parent = nullptr);
    void refresh(); // re-reads the disks; called when the page is shown
    // What a tool found, for its card ("2.1 GB can be cleaned").
    void setMeasure(SisterApp::Module module, qint64 bytes, int items, bool known);
    void setChecking(SisterApp::Module module);

signals:
    void toolRequested(SisterApp::Module module);
    void memoryControlRequested();

private:
    Settings *m_settings;
    void updateGauge();

    RingGauge *m_gauge;
    QLabel *m_reclaim;          // "Up to 38 GB can be reclaimed", under the gauge
    qint64 m_homeTotal = 0, m_homeUsed = 0;
    qint64 m_found[5] = {-1, -1, -1, -1, -1}; // per tool; -1 while not measured
    QLabel *m_diskTitle;
    LegendRow *m_used, *m_free, *m_total;
    QVBoxLayout *m_otherDisks;
    QPointer<QWidget> m_otherHost;
    QLabel *m_notes[5] = {};
};
