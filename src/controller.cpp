// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "controller.h"
#include "appicon.h"
#include "core/format.h"
#include "notifier.h"
#include "privileged.h"
#include "settings.h"
#include "ui/aboutdialog.h"
#include "ui/mainwindow.h"
#include "ui/optionsdialog.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QStorageInfo>
#include <QSystemTrayIcon>
#include <QUrl>

Controller::Controller(QObject *parent)
    : QObject(parent)
    , m_settings(new Settings(this))
    , m_priv(new Privileged(this))
    , m_notifier(new Notifier(this))
{
    connect(m_settings, &Settings::changed, this, &Controller::applySettings);
    connect(m_notifier, &Notifier::cleanRequested, this, [this] { showModule(SisterApp::Module::Junk); });
    connect(m_notifier, &Notifier::openRequested, this, [this] { showModule(SisterApp::Module::Overview); });
    // statvfs() twice every 10 minutes: the only work done while sitting in the tray.
    m_spaceTimer.setTimerType(Qt::VeryCoarseTimer);
    m_spaceTimer.setInterval(10 * 60 * 1000);
    connect(&m_spaceTimer, &QTimer::timeout, this, &Controller::checkFreeSpace);
}

Controller::~Controller()
{
    delete m_window;
}

void Controller::start(bool background, SisterApp::Module module)
{
    applySettings();
    if (!background)
        showModule(module);
    QTimer::singleShot(30 * 1000, this, &Controller::checkFreeSpace);
}

void Controller::applySettings()
{
    const bool wantTray = m_settings->showTrayIcon() && QSystemTrayIcon::isSystemTrayAvailable();
    if (wantTray && !m_tray) {
        using M = SisterApp::Module;
        m_trayMenu = new QMenu;
        m_trayStatus = m_trayMenu->addAction(QString());
        m_trayStatus->setEnabled(false);
        m_trayMenu->addSeparator();
        QAction *open = m_trayMenu->addAction(tr("Open Main Window"), this, [this] { showModule(M::Overview); });
        QFont f = open->font();
        f.setBold(true);
        open->setFont(f);
        m_trayMenu->addAction(tr("Clean Junk Files…"), this, [this] { showModule(M::Junk); });
        m_trayMenu->addAction(tr("Find Large & Old Files…"), this, [this] { showModule(M::LargeFiles); });
        m_trayMenu->addAction(tr("Find Duplicates…"), this, [this] { showModule(M::Duplicates); });
        m_trayMenu->addAction(tr("Find App Leftovers…"), this, [this] { showModule(M::Leftovers); });
        m_trayMenu->addSeparator();
        m_trayMenu->addAction(AppIcon::memoryControl(), tr("Open Memory Control"), this, &Controller::openMemoryControl);
        m_trayMenu->addSeparator();
        m_trayMenu->addAction(tr("Options…"), this, &Controller::showOptions);
        m_trayMenu->addAction(tr("About Disk Control"), this, &Controller::showAbout);
        m_trayMenu->addSeparator();
        m_trayMenu->addAction(tr("Quit"), this, &Controller::quit);
        connect(m_trayMenu, &QMenu::aboutToShow, this, &Controller::updateTray);

        m_tray = new QSystemTrayIcon(AppIcon::plain(), this);
        m_tray->setContextMenu(m_trayMenu);
        connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
            if (r != QSystemTrayIcon::Trigger && r != QSystemTrayIcon::DoubleClick)
                return;
            if (m_window && m_window->isVisible() && !m_window->isMinimized() && m_window->isActiveWindow())
                handleClose();
            else
                showModule(SisterApp::Module::Overview);
        });
        m_tray->show();
        updateTray();
    } else if (!wantTray && m_tray) {
        m_tray->hide();
        m_tray->deleteLater();
        m_tray = nullptr;
        m_trayMenu->deleteLater();
        m_trayMenu = nullptr;
        m_trayStatus = nullptr;
    }
    if (m_settings->lowSpaceWarning())
        m_spaceTimer.start();
    else
        m_spaceTimer.stop();
}

void Controller::updateTray()
{
    if (!m_tray)
        return;
    const QStorageInfo home(QDir::homePath());
    const QString status = home.isValid() && home.bytesTotal() > 0
                               ? tr("%1 free of %2").arg(Format::bytes(home.bytesAvailable()), Format::bytes(home.bytesTotal()))
                               : tr("Disk Control");
    m_tray->setToolTip(tr("Disk Control: %1").arg(status));
    if (m_trayStatus)
        m_trayStatus->setText(status);
}

void Controller::checkFreeSpace()
{
    updateTray();
    if (!m_settings->lowSpaceWarning())
        return;
    const int limit = m_settings->lowSpacePercent();
    int worst = 100;
    QString where;
    const QStorageInfo home(QDir::homePath());
    for (const QStorageInfo &v : {QStorageInfo::root(), home}) {
        if (!v.isValid() || v.bytesTotal() <= 0 || v.isReadOnly())
            continue;
        const int pct = int(100 * v.bytesAvailable() / v.bytesTotal());
        if (pct < worst) {
            worst = pct;
            where = v.isRoot() ? tr("the system disk") : tr("your home folder's disk");
        }
    }
    if (worst < limit) {
        if (!m_warned) {
            m_warned = true;
            m_notifier->notify(tr("Disk space is running low"),
                               tr("Only %1% is free on %2. Cleaning junk files can free up space.").arg(worst).arg(where),
                               true);
        }
    } else if (worst > limit + 2) { // hysteresis before warning again
        m_warned = false;
    }
}

void Controller::Activate(const QString &module)
{
    // Only the fixed module words are recognised; anything else opens the overview.
    showModule(SisterApp::parseModule(module));
}

void Controller::showModule(SisterApp::Module m)
{
    if (!m_window) {
        m_window = new MainWindow(m_settings, m_priv);
        m_window->setAttribute(Qt::WA_DeleteOnClose, false);
        m_window->setCloseHandler([this] { return handleClose(); });
        connect(m_window, &MainWindow::optionsRequested, this, &Controller::showOptions);
        connect(m_window, &MainWindow::aboutRequested, this, &Controller::showAbout);
        connect(m_window, &MainWindow::memoryControlRequested, this, &Controller::openMemoryControl);
    }
    m_window->showModule(m);
    if (m_window->isMinimized())
        m_window->setWindowState(m_window->windowState() & ~Qt::WindowMinimized);
    m_window->show();
    m_window->raise();
    m_window->activateWindow();
}

bool Controller::handleClose()
{
    if (m_quitting)
        return true;
    switch (m_settings->closeAction()) {
    case Settings::CloseAction::HideToTray:
        if (m_tray) {
            m_window->hide();
            return false;
        }
        m_window->showMinimized();
        return false;
    case Settings::CloseAction::MinimizeToDock:
        m_window->showMinimized();
        return false;
    case Settings::CloseAction::Quit:
        quit();
        return m_quitting;
    }
    return false;
}

QWidget *Controller::dialogParent() const
{
    return (m_window && m_window->isVisible() && !m_window->isMinimized()) ? m_window.data() : nullptr;
}

void Controller::showOptions()
{
    static QPointer<OptionsDialog> dlg;
    if (!dlg) {
        dlg = new OptionsDialog(m_settings, dialogParent());
        dlg->setAttribute(Qt::WA_DeleteOnClose);
    }
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void Controller::showAbout()
{
    static QPointer<AboutDialog> dlg;
    if (!dlg) {
        dlg = new AboutDialog(dialogParent());
        dlg->setAttribute(Qt::WA_DeleteOnClose);
    }
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void Controller::openMemoryControl()
{
    switch (SisterApp::launchMemoryControl()) {
    case SisterApp::Result::Launched:
        return;
    case SisterApp::Result::NotInstalled: {
        QMessageBox box(QMessageBox::Information, tr("Memory Control is not installed"),
                        tr("Memory Control, Disk Control's sister app, shows how your RAM is used and frees it up. "
                           "Install Memory Control to open it from here."),
                        QMessageBox::NoButton, dialogParent());
        box.setIconPixmap(AppIcon::memoryControl().pixmap(64, 64));
        QPushButton *get = box.addButton(tr("Get Memory Control"), QMessageBox::AcceptRole);
        box.addButton(QMessageBox::Close);
        box.setDefaultButton(get);
        box.exec();
        if (box.clickedButton() == get)
            QDesktopServices::openUrl(QUrl(SisterApp::memoryControlDownloadUrl()));
        return;
    }
    case SisterApp::Result::Failed:
        QMessageBox::warning(dialogParent(), tr("Memory Control"), tr("Could not start Memory Control."));
        return;
    }
}

void Controller::quit()
{
    if (m_window && m_window->isBusy()) {
        const auto answer = QMessageBox::question(dialogParent(), tr("Quit Disk Control?"),
                                                  tr("A scan or clean-up is still running. Stop it and quit?"),
                                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
    }
    m_quitting = true;
    qApp->quit();
}
