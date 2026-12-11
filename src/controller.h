// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include "sisterapp.h"

#include <QObject>
#include <QPointer>
#include <QTimer>

class Settings;
class Privileged;
class Notifier;
class MainWindow;
class QSystemTrayIcon;
class QMenu;
class QAction;

// Owns the long-lived pieces and wires them together. The main window is created
// lazily, so a session started in the background costs only the tray icon.
class Controller : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.realact.DiskControl")
public:
    explicit Controller(QObject *parent = nullptr);
    ~Controller() override;

    void start(bool background, SisterApp::Module module);

public slots:
    // On the session bus, so a second launch (from Memory Control, the launcher or the
    // dock) brings this window up on the module it asks for.
    Q_SCRIPTABLE void Activate(const QString &module);
    void showModule(SisterApp::Module m);
    void showOptions();
    void showAbout();
    void openMemoryControl();
    void quit();

private:
    void applySettings();
    void updateTray();
    void checkFreeSpace();
    bool handleClose();
    QWidget *dialogParent() const;

    Settings *m_settings;
    Privileged *m_priv;
    Notifier *m_notifier;
    QPointer<MainWindow> m_window;
    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_trayMenu = nullptr;
    QAction *m_trayStatus = nullptr;
    QTimer m_spaceTimer;
    bool m_quitting = false;
    bool m_warned = false;
};
