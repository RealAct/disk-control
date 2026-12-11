// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "core/duplicates.h"
#include "core/format.h"
#include "core/junk.h"
#include "core/largefiles.h"
#include "core/leftovers.h"
#include "core/remover.h"
#include "core/safepath.h"
#include "core/trash.h"
#include "core/walker.h"
#include "dc-patterns.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#include <sys/time.h>
#include <unistd.h>

namespace {
QByteArray canon(const QString &p) { return Fs::canonical(QFile::encodeName(p)); }

void writeFile(const QByteArray &path, const QByteArray &content)
{
    QDir().mkpath(QFileInfo(QFile::decodeName(path)).absolutePath());
    QFile f(QFile::decodeName(path));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(content);
}

void setAge(const QByteArray &path, int days)
{
    const qint64 t = QDateTime::currentSecsSinceEpoch() - qint64(days) * 86400;
    struct timeval tv[2] = {{time_t(t), 0}, {time_t(t), 0}};
    QCOMPARE(::lutimes(path.constData(), tv), 0);
}

CleanItem item(const QByteArray &path)
{
    CleanItem it;
    it.path = path;
    it.id = Fs::lstatId(path);
    it.bytes = it.id.usage;
    return it;
}

SafePath::Policy sandboxPolicy(const QByteArray &home)
{
    // Only the sandbox: the real /tmp, where QTemporaryDir lives, is not allowed here.
    SafePath::Policy p = SafePath::defaultPolicy(home);
    p.allowedRoots = {home};
    return p;
}
} // namespace

class TestCore : public QObject
{
    Q_OBJECT
private slots:
    void patterns()
    {
        for (const char *yes : {"syslog.1", "dpkg.log.12", "kern.log.2.gz", "Xorg.0.log.old", "auth.log.1.xz", "messages.3.zst"})
            QVERIFY2(dc_is_rotated_log(yes), yes);
        for (const char *no : {"syslog", "Xorg.0.log", "dpkg.log", "lastlog", ".hidden.1", "", "..", "a/b.1", "wtmp", "x."})
            QVERIFY2(!dc_is_rotated_log(no), no);
        QVERIFY(dc_is_apt_package("vim_9.0_amd64.deb"));
        QVERIFY(!dc_is_apt_package("lock"));
        QVERIFY(!dc_is_apt_package(".deb"));
        QVERIFY(dc_is_apt_bin_cache("pkgcache.bin"));
        QVERIFY(!dc_is_apt_bin_cache("archives"));
        QVERIFY(dc_is_crash_report("_usr_bin_foo.1000.crash"));
        QVERIFY(!dc_is_crash_report("README"));
        QVERIFY(dc_is_core_dump("core.firefox.1000.abc.zst"));
        QVERIFY(dc_valid_package_name("libqt5core5a:amd64"));
        QVERIFY(dc_valid_package_name("g++"));
        for (const char *bad : {"", "a", "-rf", "Foo", "a b", "a;b", "a:b:c", "../x", "pkg:"})
            QVERIFY2(!dc_valid_package_name(bad), bad);
    }

    void format()
    {
        QCOMPARE(Format::bytes(512), QStringLiteral("512 bytes"));
        QCOMPARE(Format::bytes(1536 * 1024), QStringLiteral("1.5 MB"));
        QCOMPARE(Format::percent(0.456), QStringLiteral("46%"));
    }

    void paths()
    {
        QCOMPARE(Fs::clean("/a/b/"), QByteArray("/a/b"));
        QVERIFY(Fs::clean("a/b").isEmpty());
        QVERIFY(Fs::clean("/a/../b").isEmpty());
        QVERIFY(Fs::clean("/a//b").isEmpty());
        QVERIFY(Fs::clean("/a/./b").isEmpty());
        QVERIFY(Fs::isWithin("/home/u/x", "/home/u"));
        QVERIFY(!Fs::isWithin("/home/user2", "/home/u"));
        QVERIFY(Fs::isWithin("/home/u", "/home/u"));
        QByteArray parent, name;
        QVERIFY(Fs::splitParent("/a/b/c", &parent, &name));
        QCOMPARE(parent, QByteArray("/a/b"));
        QCOMPARE(name, QByteArray("c"));
        QVERIFY(!Fs::splitParent("/", &parent, &name));
    }

    void safety()
    {
        QVERIFY(SafePath::isSystemPath("/"));
        QVERIFY(SafePath::isSystemPath("/usr/lib"));
        QVERIFY(SafePath::isSystemPath("/etc"));
        QVERIFY(SafePath::isSystemPath("/var/log/syslog"));
        QVERIFY(!SafePath::isSystemPath("/var/tmp/x"));
        QVERIFY(!SafePath::isSystemPath("/home/u"));
        QVERIFY(!SafePath::isSystemPath("/media/u/USB"));
        QVERIFY(!SafePath::isSystemPath("/run/media/u/USB"));
        QVERIFY(SafePath::isSystemPath("/run/user/1000"));

        const SafePath::Policy p = SafePath::defaultPolicy("/home/u");
        QVERIFY(SafePath::mayDelete("/home/u/.cache/foo", p));
        QVERIFY(SafePath::mayDelete("/home/u/Videos/big.mkv", p));
        QVERIFY(SafePath::mayDelete("/tmp/old", p));
        QVERIFY(SafePath::mayDelete("/var/tmp/old", p));
        QVERIFY(!SafePath::mayDelete("/home/u", p));
        QVERIFY(!SafePath::mayDelete("/home", p));
        QVERIFY(!SafePath::mayDelete("/", p));
        QVERIFY(!SafePath::mayDelete("/home/u/.cache", p));
        QVERIFY(!SafePath::mayDelete("/home/u/.config", p));
        QVERIFY(!SafePath::mayDelete("/home/u/Documents", p));
        QVERIFY(!SafePath::mayDelete("/home/u/.ssh", p));
        QVERIFY(!SafePath::mayDelete("/tmp", p));
        QVERIFY(!SafePath::mayDelete("/etc/passwd", p));
        QVERIFY(!SafePath::mayDelete("/home/other/file", p));
        QVERIFY(!SafePath::mayDelete("/home/u/../other", p));
        QVERIFY(!SafePath::mayDelete("relative/path", p));
        QVERIFY(!SafePath::mayDelete("/media/u/USB/x", p)); // only once the user picked that folder
        SafePath::Policy withUsb = p;
        withUsb.allowedRoots.append("/media/u/USB");
        QVERIFY(SafePath::mayDelete("/media/u/USB/x", withUsb));

        SafePath::RootError err;
        QVERIFY(SafePath::scanRoot(QStringLiteral("/usr"), &err).isEmpty());
        QCOMPARE(err, SafePath::RootError::System);
        QVERIFY(SafePath::scanRoot(QStringLiteral("/nonexistent-dc"), &err).isEmpty());
        QCOMPARE(err, SafePath::RootError::Missing);
    }

    void walkerSkipsLinksAndHidden()
    {
        QTemporaryDir t, outside;
        const QByteArray r = canon(t.path());
        writeFile(r + "/a.txt", "a");
        writeFile(r + "/.hidden/b.txt", "b");
        writeFile(canon(outside.path()) + "/secret.txt", "s");
        QCOMPARE(::symlink(canon(outside.path()).constData(), (r + "/link").constData()), 0);
        QCOMPARE(::symlink((canon(outside.path()) + "/secret.txt").constData(), (r + "/filelink").constData()), 0);
        QList<QByteArray> seen;
        WalkOptions o;
        walkFiles(r, o, [&](const QByteArray &p, const FileId &) { seen.append(p); });
        QCOMPARE(seen, QList<QByteArray>{r + "/a.txt"});
        o.skipHidden = false;
        seen.clear();
        walkFiles(r, o, [&](const QByteArray &p, const FileId &) { seen.append(p); });
        std::sort(seen.begin(), seen.end());
        QCOMPARE(seen, (QList<QByteArray>{r + "/.hidden/b.txt", r + "/a.txt"}));
    }

    void removerDeletesOnlyWhatWasScanned()
    {
        QTemporaryDir t;
        const QByteArray home = canon(t.path());
        const SafePath::Policy pol = sandboxPolicy(home);
        const QByteArray trash = home + "/.local/share/Trash";

        // A plain delete.
        writeFile(home + "/big.bin", QByteArray(10000, 'x'));
        RemoveReport r = Remover::remove({item(home + "/big.bin")}, RemoveMode::Delete, pol, trash);
        QCOMPARE(r.done, 1);
        QVERIFY(!QFile::exists(QFile::decodeName(home + "/big.bin")));

        // Changed since the scan: left alone.
        writeFile(home + "/changed.txt", "one");
        const CleanItem before = item(home + "/changed.txt");
        QTest::qWait(20);
        writeFile(home + "/changed.txt", "two two");
        r = Remover::remove({before}, RemoveMode::Delete, pol, trash);
        QCOMPARE(r.changed, 1);
        QVERIFY(QFile::exists(QFile::decodeName(home + "/changed.txt")));

        // Replaced by a symlink to something else: left alone, target untouched.
        QTemporaryDir other;
        const QByteArray victim = canon(other.path()) + "/precious.txt";
        writeFile(victim, "keep me");
        writeFile(home + "/swap.txt", "x");
        const CleanItem swapped = item(home + "/swap.txt");
        QVERIFY(QFile::remove(QFile::decodeName(home + "/swap.txt")));
        QCOMPARE(::symlink(victim.constData(), (home + "/swap.txt").constData()), 0);
        r = Remover::remove({swapped}, RemoveMode::Delete, pol, trash);
        QCOMPARE(r.changed, 1);
        QVERIFY(QFile::exists(QFile::decodeName(victim)));

        // A parent folder swapped for a symlink: refused, nothing outside is touched.
        writeFile(home + "/dir/inner.txt", "x");
        const CleanItem inner = item(home + "/dir/inner.txt");
        QVERIFY(QDir(QFile::decodeName(home + "/dir")).removeRecursively());
        writeFile(canon(other.path()) + "/inner.txt", "x");
        QCOMPARE(::symlink(canon(other.path()).constData(), (home + "/dir").constData()), 0);
        r = Remover::remove({inner}, RemoveMode::Delete, pol, trash);
        QCOMPARE(r.done, 0);
        QVERIFY(QFile::exists(QFile::decodeName(canon(other.path()) + "/inner.txt")));

        // Outside the policy: refused even though it exists.
        r = Remover::remove({item(victim)}, RemoveMode::Delete, pol, trash);
        QCOMPARE(r.refused, 1);
        QVERIFY(QFile::exists(QFile::decodeName(victim)));

        // The home folder itself: refused.
        r = Remover::remove({item(home)}, RemoveMode::Delete, pol, trash);
        QCOMPARE(r.refused, 1);

        // A folder tree with a symlink inside: the link goes, its target stays.
        writeFile(home + "/tree/a/b.txt", "b");
        QCOMPARE(::symlink(victim.constData(), (home + "/tree/a/link").constData()), 0);
        r = Remover::remove({item(home + "/tree")}, RemoveMode::Delete, pol, trash);
        QCOMPARE(r.done, 1);
        QVERIFY(!QFileInfo::exists(QFile::decodeName(home + "/tree")));
        QVERIFY(QFile::exists(QFile::decodeName(victim)));

        // Emptying a folder keeps the folder.
        writeFile(home + "/.cache/thumbnails/large/x.png", "png");
        CleanItem thumbs = item(home + "/.cache/thumbnails");
        thumbs.contentsOnly = true;
        r = Remover::remove({thumbs}, RemoveMode::Delete, pol, trash);
        QCOMPARE(r.done, 1);
        QVERIFY(QDir(QFile::decodeName(home + "/.cache/thumbnails")).exists());
        QVERIFY(QDir(QFile::decodeName(home + "/.cache/thumbnails")).isEmpty());
        // ...but the home folder can never be emptied.
        CleanItem everything = item(home);
        everything.contentsOnly = true;
        r = Remover::remove({everything}, RemoveMode::Delete, pol, trash);
        QCOMPARE(r.refused, 1);
        QVERIFY(QDir(QFile::decodeName(home + "/.cache")).exists());
    }

    void trashFollowsTheSpec()
    {
        QTemporaryDir t;
        const QByteArray home = canon(t.path());
        const QByteArray trash = home + "/.local/share/Trash";
        QDir().mkpath(QFile::decodeName(home + "/.local/share"));
        writeFile(home + "/Videos/movie one.mkv", "m");
        writeFile(home + "/Other/movie one.mkv", "n");
        RemoveReport r = Remover::remove({item(home + "/Videos/movie one.mkv"), item(home + "/Other/movie one.mkv")},
                                         RemoveMode::Trash, sandboxPolicy(home), trash);
        QCOMPARE(r.done, 2);
        QVERIFY(QFile::exists(QFile::decodeName(trash + "/files/movie one.mkv")));
        QVERIFY(QFile::exists(QFile::decodeName(trash + "/files/movie one.mkv.2")));
        QFile info(QFile::decodeName(trash + "/info/movie one.mkv.trashinfo"));
        QVERIFY(info.open(QIODevice::ReadOnly));
        const QByteArray text = info.readAll();
        QVERIFY(text.startsWith("[Trash Info]\nPath="));
        QVERIFY(text.contains("Path=" + (home + "/Videos/movie%20one.mkv") + '\n'));
        QVERIFY(text.contains("DeletionDate="));
        QVERIFY(QFile::exists(QFile::decodeName(trash + "/info/movie one.mkv.2.trashinfo")));
    }

    void junkScan()
    {
        QTemporaryDir t;
        const QByteArray home = canon(t.path());
        writeFile(home + "/.cache/app-one/blob", QByteArray(9000, 'a'));
        writeFile(home + "/.cache/app-two/blob", QByteArray(5000, 'a'));
        writeFile(home + "/.cache/thumbnails/normal/t.png", QByteArray(3000, 'a'));
        writeFile(home + "/.local/share/Trash/files/old.txt", QByteArray(3000, 'a'));
        writeFile(home + "/.local/share/Trash/info/old.txt.trashinfo", "[Trash Info]\n");
        writeFile(home + "/.var/app/org.example.App/cache/c", QByteArray(3000, 'a'));
        writeFile(home + "/.local/share/xorg/Xorg.0.log.old", QByteArray(3000, 'a'));
        writeFile(home + "/.local/share/xorg/Xorg.0.log", QByteArray(3000, 'a'));
        writeFile(home + "/tmp/old-download", QByteArray(3000, 'a'));
        writeFile(home + "/tmp/fresh", QByteArray(3000, 'a'));
        writeFile(home + "/tmp/olddir/x", QByteArray(3000, 'a'));
        writeFile(home + "/tmp/.X11-unix/X0", "s");
        setAge(home + "/tmp/old-download", 30);
        setAge(home + "/tmp/olddir/x", 30);
        setAge(home + "/tmp/olddir", 30);
        setAge(home + "/tmp/.X11-unix/X0", 30);

        JunkPaths p = JunkPaths::forHome(home, home + "/.local/share/Trash");
        p.cache = home + "/.cache";
        p.tempDirs = {home + "/tmp"};
        p.includeSystem = false;
        const QVector<JunkCategory> cats = scanJunk(p);
        auto find = [&](JunkKind k) {
            for (const JunkCategory &c : cats)
                if (c.kind == k)
                    return c;
            return JunkCategory();
        };
        const JunkCategory caches = find(JunkKind::AppCaches);
        QCOMPARE(caches.entries.size(), 2);
        QCOMPARE(caches.entries.first().label, QStringLiteral("app-one")); // biggest first
        QCOMPARE(find(JunkKind::Thumbnails).entries.size(), 1);
        QVERIFY(find(JunkKind::Thumbnails).entries.first().items.first().contentsOnly);
        QCOMPARE(find(JunkKind::Trash).entries.size(), 1);
        QCOMPARE(find(JunkKind::Trash).entries.first().items.size(), 2);
        QCOMPARE(find(JunkKind::FlatpakCaches).entries.size(), 1);
        QCOMPARE(find(JunkKind::OldUserLogs).entries.size(), 1);
        const JunkCategory temp = find(JunkKind::TempFiles);
        QStringList labels;
        for (const JunkEntry &e : temp.entries)
            labels << e.label;
        labels.sort();
        QCOMPARE(labels, (QStringList{QFile::decodeName(home + "/tmp/old-download"), QFile::decodeName(home + "/tmp/olddir")}));

        // Cleaning what was found works and keeps the trash folders.
        QVector<CleanItem> all;
        for (const JunkCategory &c : cats)
            for (const JunkEntry &e : c.entries)
                all += e.items;
        const RemoveReport r = Remover::remove(all, RemoveMode::Delete, sandboxPolicy(home), home + "/.local/share/Trash");
        if (!r.failedPaths.isEmpty()) qWarning() << r.failedPaths;
        QVERIFY(r.failedPaths.isEmpty());
        QCOMPARE(r.failed + r.refused + r.changed, 0);
        QVERIFY(QDir(QFile::decodeName(home + "/.local/share/Trash/files")).exists());
        QVERIFY(!QFile::exists(QFile::decodeName(home + "/.local/share/Trash/files/old.txt")));
        QVERIFY(QFile::exists(QFile::decodeName(home + "/.local/share/xorg/Xorg.0.log")));
        QVERIFY(QFile::exists(QFile::decodeName(home + "/tmp/fresh")));
    }

    void largeFiles()
    {
        QTemporaryDir t;
        const QByteArray r = canon(t.path());
        writeFile(r + "/small", QByteArray(100, 'a'));
        writeFile(r + "/big", QByteArray(5000, 'a'));
        writeFile(r + "/bigger", QByteArray(9000, 'a'));
        writeFile(r + "/old-big", QByteArray(6000, 'a'));
        setAge(r + "/old-big", 400);
        LargeFileOptions o;
        o.root = r;
        o.minSize = 4000;
        QVector<FoundFile> f = findLargeFiles(o);
        QCOMPARE(f.size(), 3);
        QCOMPARE(f.first().path, r + "/bigger");
        o.olderThanDays = 365;
        f = findLargeFiles(o);
        QCOMPARE(f.size(), 1);
        QCOMPARE(f.first().path, r + "/old-big");
        o.olderThanDays = 0;
        o.maxResults = 2;
        f = findLargeFiles(o);
        QCOMPARE(f.size(), 2);
        QCOMPARE(f.last().path, r + "/old-big");
    }

    void duplicates()
    {
        QTemporaryDir t;
        const QByteArray r = canon(t.path());
        const QByteArray same(200000, 'z');
        QByteArray differentMiddle = same;
        differentMiddle[100000] = 'y';
        writeFile(r + "/a/one.iso", same);
        writeFile(r + "/b/two.iso", same);
        writeFile(r + "/c/three.iso", same);
        writeFile(r + "/d/near.iso", differentMiddle); // same size and edges, other content
        writeFile(r + "/small1", "hello");
        writeFile(r + "/small2", "hello");
        QCOMPARE(::link((r + "/a/one.iso").constData(), (r + "/a/hardlink.iso").constData()), 0);
        DuplicateOptions o;
        o.root = r;
        o.minSize = 1000;
        const QVector<DuplicateGroup> g = findDuplicates(o);
        QCOMPARE(g.size(), 1);
        QCOMPARE(g.first().files.size(), 3); // the hard link counts once, near.iso differs
        QCOMPARE(g.first().wasted(), qint64(2 * 200000));
        o.minSize = 1;
        QCOMPARE(findDuplicates(o).size(), 2);
    }

    void dpkgParsing()
    {
        const QByteArray status = "Package: vim\nStatus: install ok installed\nArchitecture: amd64\n\n"
                                  "Package: old-app\nStatus: deinstall ok config-files\n\n"
                                  "Package: Bad Name\nStatus: deinstall ok config-files\n\n"
                                  "Package: gone\nStatus: purge ok not-installed\n";
        QSet<QString> installed;
        QStringList configOnly;
        parseDpkgStatus(status, &installed, &configOnly);
        QCOMPARE(installed, QSet<QString>{QStringLiteral("vim")});
        QCOMPARE(configOnly, QStringList{QStringLiteral("old-app")});

        QHash<QString, QString> removed;
        parseDpkgLog("2026-01-01 10:00:00 remove google-chrome-stable:amd64 120 <none>\n"
                     "2026-01-01 10:00:01 status installed vim:amd64 9\n"
                     "2026-01-02 10:00:00 purge slack-desktop:amd64 4 <none>\n"
                     "garbage line\n",
                     &removed);
        QCOMPARE(removed.size(), 2);
        QCOMPARE(removed.value(QStringLiteral("googlechromestable")), QStringLiteral("google-chrome-stable"));
        QCOMPARE(removed.value(QStringLiteral("slackdesktop")), QStringLiteral("slack-desktop"));

        QCOMPARE(launcherProgram("[Desktop Entry]\nExec=/opt/app/run %U\n"), QStringLiteral("/opt/app/run"));
        QCOMPARE(launcherProgram("[Desktop Entry]\nExec=env A=1 B=2 \"my app\" --x\n"), QStringLiteral("my app"));
        QCOMPARE(launcherProgram("[Desktop Entry]\nExec=flatpak run --branch=stable org.x.Thing\n"),
                 QStringLiteral("flatpak:org.x.Thing"));
        QCOMPARE(launcherProgram("[Desktop Action new]\nExec=nope\n"), QString());
        QCOMPARE(normalizeAppName(QStringLiteral("Google-Chrome")), QStringLiteral("googlechrome"));
        QVERIFY(isDesktopName(QStringLiteral("dconf")));
        QVERIFY(isDesktopName(QStringLiteral("deepinterminal")));
        QVERIFY(!isDesktopName(QStringLiteral("googlechrome")));
    }

    void leftovers()
    {
        // The test home is a temporary folder: don't let the runner's own XDG folders
        // (CI sets XDG_CONFIG_HOME, for example) point the scan somewhere else.
        for (const char *v : {"XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"})
            qunsetenv(v);
        QTemporaryDir t;
        const QByteArray home = canon(t.path());
        writeFile(home + "/.config/google-chrome/Default/Prefs", "x");     // removed package
        writeFile(home + "/.config/vim-stuff/x", "x");                      // installed (prefix of vim? no: matched by "vimstuff"?)
        writeFile(home + "/.config/gimp/x", "x");                           // installed
        writeFile(home + "/.config/dconf/user", "x");                       // desktop, never listed
        writeFile(home + "/.config/ancientapp/x", "x");                     // unmatched, old
        writeFile(home + "/.config/recentapp/x", "x");                      // unmatched, recent
        writeFile(home + "/.slack/x", "x");                                 // hidden home folder of a removed package
        writeFile(home + "/.mystery/x", "x");                               // hidden home folder, unknown: never listed
        writeFile(home + "/Documents/slack-notes.txt", "x");                // user's own: never listed
        writeFile(home + "/.var/app/org.gone.App/data/x", "x");
        writeFile(home + "/.var/app/org.kept.App/data/x", "x");
        writeFile(home + "/.local/share/applications/broken.desktop", "[Desktop Entry]\nExec=/nonexistent/dc-test %U\n");
        writeFile(home + "/.local/share/applications/fine.desktop", "[Desktop Entry]\nExec=sh -c true\n");
        writeFile(home + "/.local/share/applications/hidden.desktop", "[Desktop Entry]\nHidden=true\nExec=/nonexistent/x\n");
        for (const char *p : {"/.config/ancientapp/x", "/.config/ancientapp"})
            setAge(home + p, 400);

        KnownApps k;
        k.installed = {QStringLiteral("gimp"), QStringLiteral("vimstuff"), QStringLiteral("sh")};
        k.removedPackages = {{QStringLiteral("googlechromestable"), QStringLiteral("google-chrome-stable")},
                             {QStringLiteral("slack"), QStringLiteral("slack")}};
        k.flatpaks = {QStringLiteral("org.kept.App")};
        k.pathDirs = QStringList{QStringLiteral("/bin"), QStringLiteral("/usr/bin")};
        const QVector<Leftover> found = findLeftovers(LeftoverPaths::forHome(home), k, 90);
        QStringList names;
        for (const Leftover &l : found)
            names << l.name;
        names.sort();
        QCOMPARE(names, (QStringList{QStringLiteral(".slack"), QStringLiteral("ancientapp"), QStringLiteral("broken.desktop"),
                                     QStringLiteral("google-chrome"), QStringLiteral("org.gone.App")}));
        for (const Leftover &l : found) {
            if (l.name == QLatin1String("google-chrome")) {
                QCOMPARE(l.kind, LeftoverKind::RemovedPackage);
                QCOMPARE(l.reason, QStringLiteral("google-chrome-stable"));
            }
            if (l.name == QLatin1String("ancientapp"))
                QCOMPARE(l.kind, LeftoverKind::Unmatched);
            QVERIFY(SafePath::mayDelete(l.item.path, SafePath::defaultPolicy(home)));
        }
    }
};

QTEST_GUILESS_MAIN(TestCore)
#include "test_core.moc"
