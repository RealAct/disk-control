// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include "sisterapp.h"

#include <functional>

#ifdef DC_WITH_DTK
#include <DMainWindow>
using MainWindowBase = Dtk::Widget::DMainWindow;
#else
#include <QMainWindow>
using MainWindowBase = QMainWindow;
#endif

class Settings;
class Privileged;
class OverviewPage;
class JunkPage;
class LargeFilesPage;
class DuplicatesPage;
class LeftoversPage;
class ToolPage;
class QStackedWidget;
class SidebarButton;

class MainWindow : public MainWindowBase
{
    Q_OBJECT
public:
    MainWindow(Settings *settings, Privileged *priv, QWidget *parent = nullptr);

    void showModule(SisterApp::Module m);
    JunkPage *junk() const { return m_junk; }
    OverviewPage *overview() const { return m_overview; }
    bool isBusy() const;
    // Decides what closing the window means (hide, minimize, or really close).
    void setCloseHandler(std::function<bool()> handler) { m_closeHandler = std::move(handler); }

signals:
    void optionsRequested();
    void aboutRequested();
    void memoryControlRequested();

private slots:
    void measureNext();

protected:
    void closeEvent(QCloseEvent *e) override;
    void showEvent(QShowEvent *e) override;

private:
    QStackedWidget *m_stack;
    OverviewPage *m_overview;
    class QScrollArea *m_overviewArea = nullptr;
    JunkPage *m_junk;
    LargeFilesPage *m_large;
    DuplicatesPage *m_dupes;
    LeftoversPage *m_leftovers;
    SidebarButton *m_nav[5];
    ToolPage *m_tools[5] = {};
    std::function<bool()> m_closeHandler;
    bool m_shownOnce = false;
    QList<int> m_measureQueue; // tools still to measure for the Overview
};
