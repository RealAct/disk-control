// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "leftovers.h"
#include "dc-patterns.h"
#include "walker.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <algorithm>
#include <unistd.h>

namespace {
const char *const kDesktopPrefixes[] = {
    "accountsservice", "akonadi", "applications", "atspi", "autostart", "ayatana", "baloo", "budgie", "cache",
    "cacertificates", "cinnamon", "compiz", "compton", "config", "containers", "dbus", "dconf", "dde", "deepin", "desktopdirectories",
    "diskcontrol", "dri", "dsg", "dtk", "enchant", "environment", "evolutiondata", "fcitx", "flatpak", "fontconfig",
    "fonts", "freedesktop", "gconf", "gnome", "gnupg", "goa", "gstreamer", "gtk", "gvfs", "ibus", "icc", "icons",
    "indicator", "kactivity", "kconf", "kde", "kded", "keyrings", "kglobal", "kio", "kwallet", "kwin", "kxkb",
    "local", "lxde", "lxqt", "lxsession", "mate", "memorycontrol", "menus", "mesa", "mime", "mozilla", "nss",
    "nvidia", "openbox", "orca", "orgfreedesktop", "orggnome", "orgkde", "picom", "pipewire", "pki", "plasma",
    "pulse", "qt5ct", "qt6ct", "qtproject", "radv", "recentlyused", "session", "snap", "sounds", "speechdispatcher",
    "ssh", "systemd", "themes", "thumbnails", "tracker", "trash", "trolltech", "userdirs", "userplaces", "var", "vulkan",
    "wireplumber", "xdg", "xfce", "xfwm", "xorg", "xsettings", "xsession", nullptr};

void addName(QSet<QString> &set, const QString &raw)
{
    QString n = normalizeAppName(raw);
    if (n.size() >= 2)
        set.insert(n);
    // Reverse-DNS IDs (org.gnome.Foo, io.github.x.Bar): the last part names the app.
    if (raw.count(QLatin1Char('.')) >= 2) {
        const QString last = normalizeAppName(raw.section(QLatin1Char('.'), -1));
        if (last.size() >= 2)
            set.insert(last);
    }
}

void addChildren(QSet<QString> &set, const QString &dir, bool stripExtension = false)
{
    const QStringList names = QDir(dir).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System);
    for (QString n : names) {
        if (stripExtension)
            n = n.section(QLatin1Char('.'), 0, -2).isEmpty() ? n : n.left(n.lastIndexOf(QLatin1Char('.')));
        addName(set, n);
    }
}

QByteArray readSmall(const QString &path, qint64 max = 64 << 20)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.read(max);
}

QString desktopValue(const QByteArray &text, const char *key)
{
    bool inMain = false;
    const QByteArray prefix = QByteArray(key) + '=';
    for (const QByteArray &raw : text.split('\n')) {
        const QByteArray line = raw.trimmed();
        if (line.startsWith('[')) {
            inMain = line == "[Desktop Entry]";
            continue;
        }
        if (inMain && line.startsWith(prefix))
            return QString::fromUtf8(line.mid(prefix.size())).trimmed();
    }
    return {};
}

void addLaunchers(QSet<QString> &set, const QString &dir)
{
    const QStringList files = QDir(dir).entryList({QStringLiteral("*.desktop")}, QDir::Files);
    for (const QString &f : files) {
        addName(set, f.left(f.size() - 8));
        const QByteArray text = readSmall(dir + QLatin1Char('/') + f, 256 * 1024);
        for (const char *key : {"StartupWMClass", "Icon", "Name"}) {
            const QString v = desktopValue(text, key);
            if (!v.isEmpty() && !v.contains(QLatin1Char('/')))
                addName(set, v);
        }
        const QString prog = launcherProgram(text);
        if (!prog.isEmpty())
            addName(set, prog.startsWith(QLatin1String("flatpak:")) ? prog.mid(8) : QFileInfo(prog).fileName());
    }
}

qint64 newestChange(const QByteArray &path, const FileId &id, const CancelFlag *cancel)
{
    qint64 newest = id.mtimeSecs();
    if (!id.isDir())
        return newest;
    WalkOptions o;
    o.skipHidden = false;
    o.maxDepth = 12;
    o.cancel = cancel;
    walkFiles(path, o, [&](const QByteArray &, const FileId &f) { newest = qMax(newest, f.mtimeSecs()); });
    return newest;
}

bool prefixMatch(const QString &a, const QString &b)
{
    // Equal, or one starts with the other and the shorter is specific enough.
    if (a == b)
        return true;
    if (a.size() >= 4 && b.startsWith(a))
        return true;
    if (b.size() >= 4 && a.startsWith(b))
        return true;
    return false;
}
} // namespace

QString normalizeAppName(const QString &name)
{
    QString out;
    out.reserve(name.size());
    for (const QChar c : name) {
        if (c.isLetterOrNumber() && c.unicode() < 128)
            out.append(c.toLower());
    }
    return out;
}

bool isDesktopName(const QString &n)
{
    if (n.size() < 3)
        return true; // too short to tell what it is
    for (int i = 0; kDesktopPrefixes[i]; ++i)
        if (n.startsWith(QLatin1String(kDesktopPrefixes[i])))
            return true;
    return false;
}

void parseDpkgStatus(const QByteArray &status, QSet<QString> *installed, QStringList *configOnly)
{
    QByteArray pkg;
    QByteArray state;
    auto flush = [&] {
        if (!pkg.isEmpty()) {
            if (state.endsWith(" installed") || state.endsWith(" half-configured") || state.endsWith(" unpacked")
                || state.endsWith(" triggers-awaited") || state.endsWith(" triggers-pending")) {
                if (installed)
                    installed->insert(normalizeAppName(QString::fromLatin1(pkg)));
            } else if (state.endsWith(" config-files") && configOnly && dc_valid_package_name(pkg.constData())) {
                configOnly->append(QString::fromLatin1(pkg));
            }
        }
        pkg.clear();
        state.clear();
    };
    for (const QByteArray &line : status.split('\n')) {
        if (line.isEmpty())
            flush();
        else if (line.startsWith("Package: "))
            pkg = line.mid(9).trimmed();
        else if (line.startsWith("Status: "))
            state = line.mid(8).trimmed();
    }
    flush();
    if (configOnly) {
        configOnly->removeDuplicates();
        configOnly->sort();
    }
}

void parseDpkgLog(const QByteArray &log, QHash<QString, QString> *removed)
{
    // "2026-01-02 10:00:00 remove foo:amd64 1.0-1 <none>" (also "purge")
    for (const QByteArray &line : log.split('\n')) {
        const QList<QByteArray> f = line.split(' ');
        if (f.size() < 4 || (f[2] != "remove" && f[2] != "purge"))
            continue;
        const QByteArray pkg = f[3].split(':').first();
        if (dc_valid_package_name(pkg.constData()))
            removed->insert(normalizeAppName(QString::fromLatin1(pkg)), QString::fromLatin1(pkg));
    }
}

QString launcherProgram(const QByteArray &desktopFile)
{
    const QString exec = desktopValue(desktopFile, "Exec");
    if (exec.isEmpty())
        return {};
    // Split into words, honouring double quotes.
    QStringList words;
    QString cur;
    bool quoted = false, any = false;
    for (int i = 0; i < exec.size(); ++i) {
        const QChar c = exec.at(i);
        if (c == QLatin1Char('"')) {
            quoted = !quoted;
            any = true;
        } else if (c == QLatin1Char('\\') && quoted && i + 1 < exec.size()) {
            cur.append(exec.at(++i));
        } else if (c.isSpace() && !quoted) {
            if (any || !cur.isEmpty())
                words.append(cur);
            cur.clear();
            any = false;
        } else {
            cur.append(c);
        }
    }
    if (any || !cur.isEmpty())
        words.append(cur);
    int i = 0;
    if (i < words.size() && QFileInfo(words[i]).fileName() == QLatin1String("env")) {
        ++i;
        while (i < words.size() && (words[i].contains(QLatin1Char('=')) || words[i].startsWith(QLatin1Char('-'))))
            ++i;
    }
    if (i >= words.size())
        return {};
    const QString prog = words[i];
    if (QFileInfo(prog).fileName() == QLatin1String("flatpak")) {
        for (int k = i + 1; k < words.size(); ++k)
            if (!words[k].startsWith(QLatin1Char('-')) && words[k].count(QLatin1Char('.')) >= 2)
                return QStringLiteral("flatpak:") + words[k];
    }
    return prog;
}

KnownApps KnownApps::fromSystem(const QByteArray &homeRaw)
{
    KnownApps k;
    const QString home = QFile::decodeName(homeRaw);
    // Packages.
    parseDpkgStatus(readSmall(QStringLiteral("/var/lib/dpkg/status")), &k.installed, &k.configOnlyPackages);
    QHash<QString, QString> removed;
    const QStringList logs = QDir(QStringLiteral("/var/log")).entryList({QStringLiteral("dpkg.log*")}, QDir::Files);
    for (const QString &l : logs)
        if (!l.endsWith(QLatin1String(".gz")))
            parseDpkgLog(readSmall(QStringLiteral("/var/log/") + l), &removed);
    for (const QString &p : k.configOnlyPackages)
        removed.insert(normalizeAppName(p), p);

    // Launchers, from every place a desktop shows apps from.
    for (const QString &d : {QStringLiteral("/usr/share/applications"), QStringLiteral("/usr/local/share/applications"),
                             QStringLiteral("/var/lib/flatpak/exports/share/applications"),
                             QStringLiteral("/var/lib/snapd/desktop/applications"),
                             home + QStringLiteral("/.local/share/flatpak/exports/share/applications"),
                             home + QStringLiteral("/.local/share/applications")})
        addLaunchers(k.installed, d);

    // Programs.
    k.pathDirs = QString::fromLocal8Bit(qgetenv("PATH")).split(QLatin1Char(':'), Qt::SkipEmptyParts);
    for (const QString &d : {QStringLiteral("/usr/bin"), QStringLiteral("/bin"), QStringLiteral("/usr/sbin"),
                             QStringLiteral("/usr/local/bin"), QStringLiteral("/usr/games"),
                             QStringLiteral("/usr/local/games"), home + QStringLiteral("/.local/bin"),
                             QStringLiteral("/snap/bin")})
        if (!k.pathDirs.contains(d))
            k.pathDirs.append(d);
    for (const QString &d : qAsConst(k.pathDirs))
        addChildren(k.installed, d);
    // Folders that installed software keeps its files in.
    for (const QString &d : {QStringLiteral("/opt"), QStringLiteral("/usr/share"), QStringLiteral("/usr/lib"),
                             QStringLiteral("/usr/libexec"), QStringLiteral("/usr/local/share"),
                             QStringLiteral("/usr/local/lib"), QStringLiteral("/etc"), QStringLiteral("/snap"),
                             QStringLiteral("/usr/share/doc")})
        addChildren(k.installed, d);
    for (const QString &opt : QDir(QStringLiteral("/opt")).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        addChildren(k.installed, QStringLiteral("/opt/") + opt);
    addChildren(k.installed, home + QStringLiteral("/Applications"), true); // AppImages

    // Flatpaks.
    for (const QString &d : {QStringLiteral("/var/lib/flatpak/app"), home + QStringLiteral("/.local/share/flatpak/app")}) {
        for (const QString &id : QDir(d).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            k.flatpaks.insert(id);
            addName(k.installed, id);
        }
    }

    // Anything running right now is certainly installed.
    for (const QString &pid : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs)) {
        if (!pid.at(0).isDigit())
            continue;
        const QByteArray comm = readSmall(QStringLiteral("/proc/") + pid + QStringLiteral("/comm"), 64).trimmed();
        if (!comm.isEmpty())
            addName(k.installed, QString::fromUtf8(comm));
    }

    for (auto it = removed.cbegin(); it != removed.cend(); ++it)
        if (!k.installed.contains(it.key()))
            k.removedPackages.insert(it.key(), it.value());
    return k;
}

bool KnownApps::matchesInstalled(const QString &rawName) const
{
    const QString n = normalizeAppName(rawName);
    if (n.isEmpty())
        return true;
    if (installed.contains(n))
        return true;
    // Also the last part of a reverse-DNS name.
    if (rawName.count(QLatin1Char('.')) >= 2 && installed.contains(normalizeAppName(rawName.section(QLatin1Char('.'), -1))))
        return true;
    for (const QString &t : installed)
        if (prefixMatch(n, t))
            return true;
    return false;
}

QString KnownApps::matchesRemoved(const QString &rawName) const
{
    const QString n = normalizeAppName(rawName);
    if (n.size() < 3)
        return {};
    for (auto it = removedPackages.cbegin(); it != removedPackages.cend(); ++it)
        if (prefixMatch(n, it.key()))
            return it.value();
    return {};
}

LeftoverPaths LeftoverPaths::forHome(const QByteArray &home)
{
    LeftoverPaths p;
    p.home = home;
    auto xdg = [&home](const char *env, const char *fallback) {
        const QByteArray v = Fs::clean(qgetenv(env));
        return v.isEmpty() ? home + fallback : v;
    };
    p.roots = {{xdg("XDG_CONFIG_HOME", "/.config"), QStringLiteral("~/.config")},
               {xdg("XDG_DATA_HOME", "/.local/share"), QStringLiteral("~/.local/share")},
               {xdg("XDG_CACHE_HOME", "/.cache"), QStringLiteral("~/.cache")},
               {home, QStringLiteral("~")}};
    p.flatpakApps = home + "/.var/app";
    p.launchers = xdg("XDG_DATA_HOME", "/.local/share") + "/applications";
    return p;
}

QVector<Leftover> findLeftovers(const LeftoverPaths &paths, const KnownApps &known, int unusedDays, qint64 nowSecs,
                                const CancelFlag *cancel)
{
    QVector<Leftover> out;
    const qint64 now = nowSecs ? nowSecs : QDateTime::currentSecsSinceEpoch();
    const qint64 unusedCutoff = now - qint64(unusedDays) * 86400;
    auto add = [&](LeftoverKind kind, const QByteArray &path, const QString &name, const QString &reason,
                   const QString &location, const FileId &id, qint64 newest) {
        Leftover l;
        l.kind = kind;
        l.name = name;
        l.reason = reason;
        l.location = location;
        l.item.path = path;
        l.item.id = id;
        l.item.bytes = Fs::usage(path, cancel);
        l.lastModified = newest;
        out.append(l);
    };

    for (const auto &root : paths.roots) {
        const bool homeTop = root.first == paths.home;
        const QDir dir(QFile::decodeName(root.first));
        const QStringList names = dir.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QString &name : names) {
            if (cancel && cancel->load())
                return out;
            // In the home folder itself, only hidden folders are app data; the rest is the user's.
            if (homeTop && !name.startsWith(QLatin1Char('.')))
                continue;
            const QByteArray path = root.first + '/' + QFile::encodeName(name);
            const FileId id = Fs::lstatId(path);
            if (!(id.isDir() || id.isRegular()) || id.uid != ::geteuid())
                continue;
            // The XDG folders themselves and other known places are never candidates.
            bool isRoot = false;
            for (const auto &r : paths.roots)
                if (r.first == path)
                    isRoot = true;
            if (isRoot || path == paths.home + "/.var" || path == paths.home + "/.local")
                continue;
            const QString n = normalizeAppName(name);
            if (isDesktopName(n) || known.matchesInstalled(name))
                continue;
            const QString removedPkg = known.matchesRemoved(name);
            const qint64 newest = newestChange(path, id, cancel);
            if (!removedPkg.isEmpty()) {
                add(LeftoverKind::RemovedPackage, path, name, removedPkg, root.second, id, newest);
            } else if (!homeTop && id.isDir() && newest < unusedCutoff) {
                add(LeftoverKind::Unmatched, path, name, QString(), root.second, id, newest);
            }
        }
    }

    // Flatpak data of apps that are no longer installed.
    const QDir flat(QFile::decodeName(paths.flatpakApps));
    for (const QString &appId : flat.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) {
        if (known.flatpaks.contains(appId))
            continue;
        const QByteArray path = paths.flatpakApps + '/' + QFile::encodeName(appId);
        const FileId id = Fs::lstatId(path);
        if (!id.isDir() || id.uid != ::geteuid())
            continue;
        add(LeftoverKind::FlatpakData, path, appId, appId, QStringLiteral("~/.var/app"), id, newestChange(path, id, cancel));
    }

    // Launchers in the menu whose program is gone.
    const QDir launchers(QFile::decodeName(paths.launchers));
    for (const QString &f : launchers.entryList({QStringLiteral("*.desktop")}, QDir::Files | QDir::Hidden)) {
        const QByteArray path = paths.launchers + '/' + QFile::encodeName(f);
        const FileId id = Fs::lstatId(path);
        if (!id.isRegular() || id.uid != ::geteuid())
            continue;
        const QByteArray text = readSmall(QFile::decodeName(path), 256 * 1024);
        // Hidden=true entries deliberately hide a system launcher: they are not broken.
        if (desktopValue(text, "Hidden").compare(QLatin1String("true"), Qt::CaseInsensitive) == 0)
            continue;
        const QString prog = launcherProgram(text);
        if (prog.isEmpty())
            continue;
        bool missing;
        if (prog.startsWith(QLatin1String("flatpak:")))
            missing = !known.flatpaks.contains(prog.mid(8));
        else if (prog.startsWith(QLatin1Char('/')))
            missing = !QFileInfo(prog).exists();
        else if (prog.contains(QLatin1Char('/')))
            continue; // relative paths: can't tell
        else
            missing = QStandardPaths::findExecutable(prog, known.pathDirs).isEmpty();
        if (missing)
            add(LeftoverKind::BrokenLauncher, path, f, prog, QStringLiteral("~/.local/share/applications"), id, id.mtimeSecs());
    }

    std::sort(out.begin(), out.end(), [](const Leftover &a, const Leftover &b) {
        return a.kind != b.kind ? a.kind < b.kind : a.item.bytes > b.item.bytes;
    });
    return out;
}
