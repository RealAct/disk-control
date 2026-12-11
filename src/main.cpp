// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "appicon.h"
#include "config.h"
#include "controller.h"
#include "credits.h"
#include "sisterapp.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QLibraryInfo>
#include <QLocale>
#include <QSocketNotifier>
#include <QTranslator>
#include <csignal>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
// SIGTERM/SIGHUP (logout, systemctl stop) end the event loop normally, so running
// scans are stopped cleanly.
int g_sigPipe[2] = {-1, -1};
void onQuitSignal(int)
{
    const char c = 1;
    ssize_t r = ::write(g_sigPipe[1], &c, 1);
    (void)r;
}
void installQuitSignals()
{
    if (::pipe2(g_sigPipe, O_CLOEXEC | O_NONBLOCK) != 0)
        return;
    auto *n = new QSocketNotifier(g_sigPipe[0], QSocketNotifier::Read, qApp);
    QObject::connect(n, &QSocketNotifier::activated, qApp, [] {
        char buf[16];
        while (::read(g_sigPipe[0], buf, sizeof buf) > 0) {}
        QCoreApplication::quit();
    });
    struct sigaction sa = {};
    sa.sa_handler = onQuitSignal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGHUP, &sa, nullptr);
}
} // namespace

#ifdef DC_WITH_DTK
#include <DApplication>
DWIDGET_USE_NAMESPACE
class App : public DApplication
{
public:
    App(int &argc, char **argv) : DApplication(argc, argv) {}
    Controller *controller = nullptr;
protected:
    // Route DTK's titlebar menu entries to our own dialogs and quit path.
    void handleAboutAction() override { if (controller) controller->showAbout(); }
    void handleQuitAction() override { if (controller) controller->quit(); }
};
#else
#include <QApplication>
class App : public QApplication
{
public:
    App(int &argc, char **argv) : QApplication(argc, argv) {}
    Controller *controller = nullptr;
};
#endif

// Kept in the binary on purpose, so the credit travels with it.
__attribute__((used)) static const char kCredits[] = "Disk Control. " DC_CREDITS_LINE;

static const char *kObjectPath = "/io/github/realact/DiskControl";

int main(int argc, char *argv[])
{
    // A disk cleaner running as root could delete anything; this one never does.
    // The few system-wide clean-ups go through pkexec and a separate, minimal helper.
    if (geteuid() == 0 || getuid() == 0) {
        std::fputs("disk-control: refusing to run as root. Start it as your normal user.\n", stderr);
        return 1;
    }
    umask(077);

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    App app(argc, argv);

    // Follow the system language (Spanish today; add translations/*.ts for more).
    QTranslator qtTr, appTr;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QString qtTrDir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
#else
    const QString qtTrDir = QLibraryInfo::location(QLibraryInfo::TranslationsPath);
#endif
    if (qtTr.load(QLocale(), QStringLiteral("qtbase"), QStringLiteral("_"), qtTrDir))
        App::installTranslator(&qtTr);
    if (appTr.load(QLocale(), QStringLiteral("disk-control"), QStringLiteral("_"), QStringLiteral(":/i18n")))
        App::installTranslator(&appTr);
    App::setApplicationName(QStringLiteral("disk-control"));
    App::setApplicationDisplayName(QObject::tr("Disk Control"));
    App::setApplicationVersion(QStringLiteral(DC_VERSION));
    App::setOrganizationName(QStringLiteral("disk-control"));
    App::setDesktopFileName(QStringLiteral(DC_APP_ID));
    App::setWindowIcon(AppIcon::plain());
    App::setQuitOnLastWindowClosed(false);
#ifdef DC_WITH_DTK
    app.setProductName(QObject::tr("Disk Control"));
    app.setProductIcon(AppIcon::plain());
    app.setApplicationDescription(QObject::tr("Clean up your disk."));
    // Our translations are embedded (loaded above); DTK loads its own.
#endif

    QCommandLineParser parser;
    parser.setApplicationDescription(QObject::tr("Disk cleanup for Deepin and Debian-based desktops."));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption background(QStringLiteral("background"),
                                  QObject::tr("Start in the system tray without opening the window."));
    QCommandLineOption module(QStringLiteral("module"),
                              QObject::tr("Open a tool: junk, large-files, duplicates, leftovers or overview."),
                              QStringLiteral("name"), QStringLiteral("overview"));
    parser.addOption(background);
    parser.addOption(module);
    // Unknown options must not stop the app opening (Memory Control may grow new ones).
    parser.parse(app.arguments());
    if (parser.isSet(QStringLiteral("help")))
        parser.showHelp(0);
    if (parser.isSet(QStringLiteral("version")))
        parser.showVersion();
    const SisterApp::Module requested = SisterApp::parseModule(parser.value(module));

    // Single instance over the session bus: a second launch hands its module to the first.
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && !bus.registerService(QStringLiteral(DC_APP_ID))) {
        if (!parser.isSet(background)) {
            QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral(DC_APP_ID), QString::fromLatin1(kObjectPath),
                                                            QStringLiteral(DC_APP_ID), QStringLiteral("Activate"));
            m << SisterApp::moduleName(requested);
            bus.call(m, QDBus::Block, 2000);
        }
        return 0;
    }

    Controller controller;
    app.controller = &controller;
    if (bus.isConnected())
        bus.registerObject(QString::fromLatin1(kObjectPath), &controller, QDBusConnection::ExportScriptableSlots);
    controller.start(parser.isSet(background) && !parser.isSet(module), requested);
    installQuitSignals();
    return app.exec();
}
