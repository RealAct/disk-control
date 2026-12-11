/*
 * dc-patterns.h: which system files Disk Control treats as junk.
 *
 * Shared, word for word, by the unprivileged app (to measure) and the privileged
 * helper (to delete), so both always agree on what "junk" means. Plain C, no
 * allocation, names only: callers must still check the file type themselves.
 *
 * Created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Eli Linares
 */
#ifndef DC_PATTERNS_H
#define DC_PATTERNS_H

#include <string.h>

#define DC_APT_ARCHIVES   "/var/cache/apt/archives"
#define DC_APT_PARTIAL    "/var/cache/apt/archives/partial"
#define DC_APT_CACHE      "/var/cache/apt"
#define DC_VAR_LOG        "/var/log"
#define DC_JOURNAL_DIR    "/var/log/journal"
#define DC_CRASH_DIR      "/var/crash"
#define DC_COREDUMP_DIR   "/var/lib/systemd/coredump"
/* What journal cleaning keeps: the most recent two weeks. */
#define DC_JOURNAL_KEEP   "2weeks"
/* /var/log is walked at most this deep (/var/log/a/b/c). */
#define DC_LOG_MAX_DEPTH  4

static inline int dc_ends_with(const char *s, const char *suffix)
{
    size_t n = strlen(s), m = strlen(suffix);
    return n > m && memcmp(s + n - m, suffix, m) == 0;
}

/* A name that never names a real file: empty, ".", ".." or containing '/'. */
static inline int dc_bad_name(const char *name)
{
    return name[0] == '\0' || strcmp(name, ".") == 0 || strcmp(name, "..") == 0 || strchr(name, '/') != NULL;
}

/* Downloaded packages: /var/cache/apt/archives{,/partial}/<name>.deb */
static inline int dc_is_apt_package(const char *name)
{
    return !dc_bad_name(name) && dc_ends_with(name, ".deb");
}

/* APT's binary caches, /var/cache/apt/<name>.bin, rebuilt on the next apt run. */
static inline int dc_is_apt_bin_cache(const char *name)
{
    return strcmp(name, "pkgcache.bin") == 0 || strcmp(name, "srcpkgcache.bin") == 0;
}

/*
 * A log that has been rotated away: syslog.1, dpkg.log.2.gz, Xorg.0.log.old,
 * kern.log.1.xz... The live logs (syslog, Xorg.0.log, dpkg.log) never match.
 */
static inline int dc_is_rotated_log(const char *name)
{
    static const char *const compressed[] = {".gz", ".xz", ".bz2", ".zst", ".lz4", ".old", NULL};
    if (dc_bad_name(name) || name[0] == '.')
        return 0;
    for (int i = 0; compressed[i]; ++i)
        if (dc_ends_with(name, compressed[i]))
            return 1;
    /* Last dot-separated part is all digits: "syslog.1", "dpkg.log.12". */
    const char *dot = strrchr(name, '.');
    if (!dot || dot == name || dot[1] == '\0')
        return 0;
    for (const char *p = dot + 1; *p; ++p)
        if (*p < '0' || *p > '9')
            return 0;
    return 1;
}

/* Crash reports in /var/crash (apport, whoopsie) and systemd core dumps. */
static inline int dc_is_crash_report(const char *name)
{
    if (dc_bad_name(name) || name[0] == '.')
        return 0;
    return dc_ends_with(name, ".crash") || dc_ends_with(name, ".upload") || dc_ends_with(name, ".uploaded");
}

static inline int dc_is_core_dump(const char *name)
{
    return !dc_bad_name(name) && strncmp(name, "core.", 5) == 0;
}

/* Directories under /var/log that log cleaning never enters. */
static inline int dc_log_dir_skipped(const char *name)
{
    return strcmp(name, "journal") == 0 || strcmp(name, "private") == 0 || name[0] == '.';
}

/* A Debian package name, optionally with ":arch" (policy 5.6.1). */
static inline int dc_valid_package_name(const char *s)
{
    size_t n = strlen(s);
    if (n < 2 || n > 128)
        return 0;
    if (!((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= '0' && s[0] <= '9')))
        return 0;
    int colon = 0;
    for (size_t i = 1; i < n; ++i) {
        char c = s[i];
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.')
            continue;
        if (c == ':' && !colon && i + 1 < n) {
            colon = 1;
            continue;
        }
        return 0;
    }
    return 1;
}

#endif
