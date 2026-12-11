// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "junk.h"
#include "dc-patterns.h"
#include "walker.h"

#include <QDateTime>
#include <algorithm>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

QString JunkCategory::helperWord() const
{
    switch (kind) {
    case JunkKind::AptCache: return QStringLiteral("apt");
    case JunkKind::SystemLogs: return QStringLiteral("logs");
    case JunkKind::CrashReports: return QStringLiteral("crash");
    case JunkKind::Journal: return QStringLiteral("journal");
    default: return {};
    }
}

JunkPaths JunkPaths::forHome(const QByteArray &home, const QByteArray &trash)
{
    JunkPaths p;
    p.home = home;
    QByteArray cache = qgetenv("XDG_CACHE_HOME");
    p.cache = Fs::clean(cache).isEmpty() ? home + "/.cache" : Fs::clean(cache);
    p.trash = trash;
    p.flatpakApps = home + "/.var/app";
    p.xorgLogs = home + "/.local/share/xorg";
    p.tempDirs = {QByteArrayLiteral("/tmp"), QByteArrayLiteral("/var/tmp")};
    p.aptArchives = DC_APT_ARCHIVES;
    p.aptPartial = DC_APT_PARTIAL;
    p.aptCache = DC_APT_CACHE;
    p.varLog = DC_VAR_LOG;
    p.crash = DC_CRASH_DIR;
    p.coredump = DC_COREDUMP_DIR;
    p.journal = DC_JOURNAL_DIR;
    return p;
}

namespace {
struct Child
{
    QByteArray name, path;
    FileId id;
};

QList<Child> children(const QByteArray &dir)
{
    QList<Child> out;
    const int fd = Fs::openDirNoFollow(dir);
    if (fd < 0)
        return out;
    const int dup = ::fcntl(fd, F_DUPFD_CLOEXEC, 3);
    DIR *d = dup >= 0 ? ::fdopendir(dup) : nullptr;
    if (!d) {
        if (dup >= 0)
            ::close(dup);
        ::close(fd);
        return out;
    }
    while (struct dirent *e = ::readdir(d)) {
        if (dc_bad_name(e->d_name))
            continue;
        struct stat st;
        if (::fstatat(fd, e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0)
            continue;
        const QByteArray name(e->d_name);
        out.append({name, dir + '/' + name, FileId::fromStat(st)});
    }
    ::closedir(d);
    ::close(fd);
    return out;
}

CleanItem itemFor(const Child &c, qint64 bytes, bool contentsOnly = false)
{
    CleanItem it;
    it.path = c.path;
    it.id = c.id;
    it.bytes = bytes;
    it.contentsOnly = contentsOnly;
    return it;
}

// A folder (or file) as one entry whose contents are emptied.
bool contentsEntry(const QByteArray &dir, const QString &label, JunkCategory &cat, const CancelFlag *cancel)
{
    const FileId id = Fs::lstatId(dir);
    if (!id.isDir())
        return false;
    const qint64 bytes = Fs::usage(dir, cancel) - id.usage;
    if (bytes <= 0)
        return false;
    JunkEntry e;
    e.label = label;
    e.bytes = bytes;
    CleanItem it;
    it.path = dir;
    it.id = id;
    it.bytes = bytes;
    it.contentsOnly = true;
    e.items.append(it);
    cat.bytes += bytes;
    cat.entries.append(e);
    return true;
}

// Newest modification time anywhere below path (stops early once it is recent).
qint64 newestMtime(const QByteArray &path, const FileId &id, qint64 recentSecs, const CancelFlag *cancel)
{
    qint64 newest = id.mtimeSecs();
    if (!id.isDir() || newest >= recentSecs)
        return newest;
    WalkOptions o;
    o.skipHidden = false;
    o.systemFolders = true; // /var/tmp is under /var
    o.cancel = cancel;
    o.maxDepth = 16;
    walkFiles(path, o, [&](const QByteArray &, const FileId &f) { newest = qMax(newest, f.mtimeSecs()); });
    return newest;
}

qint64 sumMatching(const QByteArray &dir, bool (*match)(const char *), int depth, const CancelFlag *cancel,
                   std::atomic<qint64> *filesSeen)
{
    qint64 total = 0;
    WalkOptions o;
    o.skipHidden = true;
    o.systemFolders = true;
    o.maxDepth = depth;
    o.cancel = cancel;
    o.filesSeen = filesSeen;
    o.skipDir = [](const char *name) { return dc_log_dir_skipped(name) != 0; };
    walkFiles(dir, o, [&](const QByteArray &path, const FileId &f) {
        const int slash = path.lastIndexOf('/');
        if (match(path.constData() + slash + 1))
            total += f.usage;
    });
    return total;
}

bool aptPackage(const char *n) { return dc_is_apt_package(n); }
bool aptBin(const char *n) { return dc_is_apt_bin_cache(n); }
bool rotatedLog(const char *n) { return dc_is_rotated_log(n); }
bool crashReport(const char *n) { return dc_is_crash_report(n); }
bool coreDump(const char *n) { return dc_is_core_dump(n); }
} // namespace

QVector<JunkCategory> scanJunk(const JunkPaths &p, const CancelFlag *cancel, std::atomic<qint64> *filesSeen)
{
    QVector<JunkCategory> out;
    auto bump = [filesSeen](qint64 n) { if (filesSeen) filesSeen->fetch_add(n); };

    // ---- App caches: each folder in ~/.cache is one entry, deleted whole ----
    JunkCategory caches(JunkKind::AppCaches);
    for (const Child &c : children(p.cache)) {
        if (cancel && cancel->load())
            break;
        if (c.name == "thumbnails" || !(c.id.isDir() || c.id.isRegular()))
            continue;
        qint64 files = 0;
        const qint64 bytes = Fs::usage(c.path, cancel, &files);
        bump(files);
        if (bytes <= 0)
            continue;
        JunkEntry e;
        e.label = Fs::decode(c.name);
        e.bytes = bytes;
        e.items.append(itemFor(c, bytes));
        caches.bytes += bytes;
        caches.entries.append(e);
    }
    out.append(caches);

    // ---- Thumbnails ----
    JunkCategory thumbs(JunkKind::Thumbnails);
    contentsEntry(p.cache + "/thumbnails", QStringLiteral("thumbnails"), thumbs, cancel);
    contentsEntry(p.home + "/.thumbnails", QStringLiteral(".thumbnails"), thumbs, cancel);
    out.append(thumbs);

    // ---- Flatpak app caches: ~/.var/app/<id>/cache ----
    JunkCategory flat(JunkKind::FlatpakCaches);
    for (const Child &c : children(p.flatpakApps))
        if (c.id.isDir())
            contentsEntry(c.path + "/cache", Fs::decode(c.name), flat, cancel);
    out.append(flat);

    // ---- Trash: files and their info, emptied in place ----
    JunkCategory trash(JunkKind::Trash);
    {
        JunkCategory tmp(JunkKind::Trash);
        contentsEntry(p.trash + "/files", QStringLiteral("files"), tmp, cancel);
        contentsEntry(p.trash + "/info", QStringLiteral("info"), tmp, cancel);
        contentsEntry(p.trash + "/expunged", QStringLiteral("expunged"), tmp, cancel);
        if (!tmp.entries.isEmpty()) {
            JunkEntry e;
            e.label = QStringLiteral("Trash");
            for (const JunkEntry &x : tmp.entries) {
                e.bytes += x.bytes;
                e.items += x.items;
            }
            trash.bytes = e.bytes;
            trash.entries.append(e);
        }
    }
    out.append(trash);

    // ---- Old temporary files the user owns ----
    JunkCategory temp(JunkKind::TempFiles);
    const qint64 cutoff = QDateTime::currentSecsSinceEpoch() - qint64(p.tempAgeDays) * 86400;
    const uid_t uid = ::geteuid();
    for (const QByteArray &dir : p.tempDirs) {
        for (const Child &c : children(dir)) {
            if (cancel && cancel->load())
                break;
            // Hidden entries (X11 and ICE sockets...), others' files and special files are left alone.
            if (c.name.startsWith('.') || c.id.uid != uid || !(c.id.isDir() || c.id.isRegular()))
                continue;
            if (c.name.startsWith("systemd-private-") || c.name.startsWith("ssh-") || c.name.startsWith("tmux-")
                || c.name.startsWith("dbus-") || c.name.startsWith("pulse-") || c.name.startsWith("gpg-")
                || c.name.startsWith("krb5cc") || c.name.startsWith("orbit-"))
                continue;
            if (newestMtime(c.path, c.id, cutoff, cancel) >= cutoff)
                continue;
            const qint64 bytes = Fs::usage(c.path, cancel);
            if (bytes <= 0)
                continue;
            JunkEntry e;
            e.label = Fs::decode(c.path);
            e.bytes = bytes;
            e.items.append(itemFor(c, bytes));
            temp.bytes += bytes;
            temp.entries.append(e);
        }
    }
    out.append(temp);

    // ---- The desktop session's old logs ----
    JunkCategory logs(JunkKind::OldUserLogs);
    QList<Child> logCandidates = children(p.xorgLogs);
    for (const Child &c : children(p.home))
        if (c.name == ".xsession-errors.old")
            logCandidates.append(c);
    for (const Child &c : logCandidates) {
        if (!c.id.isRegular() || !dc_is_rotated_log(c.name.constData()) || c.id.usage <= 0)
            continue;
        JunkEntry e;
        e.label = Fs::decode(c.name);
        e.bytes = c.id.usage;
        e.items.append(itemFor(c, c.id.usage));
        logs.bytes += e.bytes;
        logs.entries.append(e);
    }
    out.append(logs);

    // ---- System (measured here, cleaned by the helper) ----
    if (p.includeSystem) {
        JunkCategory apt(JunkKind::AptCache);
        apt.bytes = sumMatching(p.aptArchives, aptPackage, 0, cancel, filesSeen)
                    + sumMatching(p.aptPartial, aptPackage, 0, cancel, filesSeen)
                    + sumMatching(p.aptCache, aptBin, 0, cancel, filesSeen);
        out.append(apt);
        JunkCategory sys(JunkKind::SystemLogs);
        sys.bytes = sumMatching(p.varLog, rotatedLog, DC_LOG_MAX_DEPTH, cancel, filesSeen);
        out.append(sys);
        JunkCategory crash(JunkKind::CrashReports);
        crash.bytes = sumMatching(p.crash, crashReport, 0, cancel, filesSeen)
                      + sumMatching(p.coredump, coreDump, 0, cancel, filesSeen);
        out.append(crash);
        JunkCategory journal(JunkKind::Journal);
        journal.bytes = Fs::usage(p.journal, cancel);
        journal.upTo = true;
        out.append(journal);
    }

    for (JunkCategory &c : out)
        std::sort(c.entries.begin(), c.entries.end(),
                  [](const JunkEntry &a, const JunkEntry &b) { return a.bytes > b.bytes; });
    return out;
}
