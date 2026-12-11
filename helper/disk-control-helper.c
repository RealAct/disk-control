/*
 * disk-control-helper: the only privileged part of Disk Control.
 *
 * It is never installed setuid. The GUI runs it through pkexec, so polkit
 * decides whether the caller may use it (see the .policy file). The helper
 * accepts a tiny, fixed command vocabulary, takes no paths or free-form
 * input, ignores its environment and only deletes files that match the
 * fixed patterns in dc-patterns.h, inside fixed system folders:
 *
 *   clean-system <what>...   <what> is one or more of, each at most once:
 *       apt       downloaded packages in /var/cache/apt/archives (as apt-get clean)
 *       logs      rotated logs in /var/log (syslog.1, *.gz, *.old...), never live logs
 *       crash     crash reports in /var/crash and core dumps in /var/lib/systemd/coredump
 *       journal   journalctl --vacuum-time=2weeks (keeps the last two weeks)
 *     Prints "<what> <bytes freed>" for each.
 *
 *   purge-configs            purges the leftover settings of packages that were
 *                            removed but not purged (dpkg state "config-files").
 *                            The package list comes from dpkg-query, run here,
 *                            and is never taken from the caller.
 *     Prints "purged <count>".
 *
 * Every directory is opened one component at a time with O_NOFOLLOW, symlinks
 * are never followed, other file systems are never entered, and only regular
 * files are removed.
 *
 * Created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Eli Linares
 */
#define _GNU_SOURCE
#include "dc-patterns.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

/* Kept in the binary on purpose, so the credit travels with it. */
__attribute__((used)) static const char credits[] =
    "Disk Control helper. Created by Eli Linares for https://deepinenespa\xc3\xb1ol.org/ - https://realact.net";

enum {
    EXIT_OK = 0,
    EXIT_USAGE = 2,
    EXIT_NOT_ROOT = 3,
    EXIT_PARTIAL = 4,
    EXIT_TOOL_FAILED = 5,
};

#define MAX_PURGE 512

static char *const clean_env[] = {
    "PATH=/usr/sbin:/usr/bin:/sbin:/bin",
    "LANG=C.UTF-8",
    "DEBIAN_FRONTEND=noninteractive",
    NULL,
};

static void close_extra_fds(void)
{
#ifdef SYS_close_range
    if (syscall(SYS_close_range, 3U, ~0U, 0U) == 0)
        return;
#endif
    struct rlimit rl;
    long max = 1024;
    if (getrlimit(RLIMIT_NOFILE, &rl) == 0 && rl.rlim_cur != RLIM_INFINITY && rl.rlim_cur < 65536)
        max = (long)rl.rlim_cur;
    for (long fd = 3; fd < max; ++fd)
        close((int)fd);
}

/* Opens an absolute directory path without following a symlink at any step. */
static int open_dir_nofollow(const char *path)
{
    if (path[0] != '/')
        return -1;
    int fd = open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    char part[256];
    const char *p = path + 1;
    while (fd >= 0 && *p) {
        const char *slash = strchr(p, '/');
        size_t len = slash ? (size_t)(slash - p) : strlen(p);
        if (len == 0 || len >= sizeof part) {
            close(fd);
            return -1;
        }
        memcpy(part, p, len);
        part[len] = '\0';
        if (dc_bad_name(part)) {
            close(fd);
            return -1;
        }
        int next = openat(fd, part, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        close(fd);
        fd = next;
        p = slash ? slash + 1 : p + len;
    }
    return fd;
}

typedef int (*name_filter)(const char *name);

/*
 * Removes the regular files directly in dirfd whose names pass the filter, and,
 * when depth > 0, does the same in subdirectories on the same file system.
 * Adds the space released to *freed. Returns the number of failures.
 */
static int remove_matching(int dirfd, name_filter filter, int depth, dev_t dev, unsigned long long *freed)
{
    int failures = 0;
    int dup = fcntl(dirfd, F_DUPFD_CLOEXEC, 3);
    if (dup < 0)
        return 1;
    DIR *d = fdopendir(dup);
    if (!d) {
        close(dup);
        return 1;
    }
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        const char *name = e->d_name;
        if (dc_bad_name(name))
            continue;
        struct stat st;
        if (fstatat(dirfd, name, &st, AT_SYMLINK_NOFOLLOW) != 0)
            continue;
        if (st.st_dev != dev)
            continue; /* never leave the file system */
        if (S_ISDIR(st.st_mode)) {
            if (depth <= 0 || dc_log_dir_skipped(name))
                continue;
            int sub = openat(dirfd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (sub < 0)
                continue;
            failures += remove_matching(sub, filter, depth - 1, dev, freed);
            close(sub);
            continue;
        }
        if (!S_ISREG(st.st_mode) || !filter(name))
            continue;
        if (unlinkat(dirfd, name, 0) == 0)
            *freed += (unsigned long long)st.st_blocks * 512ULL;
        else
            ++failures;
    }
    closedir(d);
    return failures;
}

static int clean_dir(const char *path, name_filter filter, int depth, unsigned long long *freed)
{
    int fd = open_dir_nofollow(path);
    if (fd < 0)
        return errno == ENOENT ? 0 : 1;
    struct stat st;
    int failures = 1;
    if (fstat(fd, &st) == 0)
        failures = remove_matching(fd, filter, depth, st.st_dev, freed);
    close(fd);
    return failures;
}

/* Disk space used by regular files below a directory (for the journal). */
static unsigned long long dir_usage(int dirfd, int depth, dev_t dev)
{
    unsigned long long total = 0;
    int dup = fcntl(dirfd, F_DUPFD_CLOEXEC, 3);
    if (dup < 0)
        return 0;
    DIR *d = fdopendir(dup);
    if (!d) {
        close(dup);
        return 0;
    }
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (dc_bad_name(e->d_name))
            continue;
        struct stat st;
        if (fstatat(dirfd, e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0 || st.st_dev != dev)
            continue;
        if (S_ISREG(st.st_mode)) {
            total += (unsigned long long)st.st_blocks * 512ULL;
        } else if (S_ISDIR(st.st_mode) && depth > 0) {
            int sub = openat(dirfd, e->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (sub >= 0) {
                total += dir_usage(sub, depth - 1, dev);
                close(sub);
            }
        }
    }
    closedir(d);
    return total;
}

static unsigned long long journal_usage(void)
{
    int fd = open_dir_nofollow(DC_JOURNAL_DIR);
    if (fd < 0)
        return 0;
    struct stat st;
    unsigned long long total = fstat(fd, &st) == 0 ? dir_usage(fd, 2, st.st_dev) : 0;
    close(fd);
    return total;
}

/* Runs a fixed program with a fixed argv and a clean environment; returns its exit code. */
static int run(const char *program, char *const argv[])
{
    pid_t pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0) {
        int devnull = open("/dev/null", O_RDONLY | O_CLOEXEC);
        if (devnull >= 0)
            dup2(devnull, STDIN_FILENO);
        /* Tool chatter goes to stderr, so stdout stays our own result lines. */
        dup2(STDERR_FILENO, STDOUT_FILENO);
        execve(program, argv, clean_env);
        _exit(127);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR)
            return -1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static int is_apt_archive_file(const char *name) { return dc_is_apt_package(name); }
static int is_crash_file(const char *name) { return dc_is_crash_report(name); }
static int is_core_file(const char *name) { return dc_is_core_dump(name); }

static int clean_one(const char *what)
{
    unsigned long long freed = 0;
    int failures = 0;
    if (strcmp(what, "apt") == 0) {
        failures += clean_dir(DC_APT_ARCHIVES, is_apt_archive_file, 0, &freed);
        failures += clean_dir(DC_APT_PARTIAL, is_apt_archive_file, 0, &freed);
        failures += clean_dir(DC_APT_CACHE, dc_is_apt_bin_cache, 0, &freed);
    } else if (strcmp(what, "logs") == 0) {
        failures += clean_dir(DC_VAR_LOG, dc_is_rotated_log, DC_LOG_MAX_DEPTH, &freed);
    } else if (strcmp(what, "crash") == 0) {
        failures += clean_dir(DC_CRASH_DIR, is_crash_file, 0, &freed);
        failures += clean_dir(DC_COREDUMP_DIR, is_core_file, 0, &freed);
    } else if (strcmp(what, "journal") == 0) {
        unsigned long long before = journal_usage();
        char *const argv[] = {"journalctl", "--vacuum-time=" DC_JOURNAL_KEEP, NULL};
        if (access("/usr/bin/journalctl", X_OK) == 0) {
            if (run("/usr/bin/journalctl", argv) != 0)
                ++failures;
        }
        unsigned long long after = journal_usage();
        freed = before > after ? before - after : 0;
    }
    printf("%s %llu\n", what, freed);
    fflush(stdout);
    return failures;
}

/*
 * Lists the packages in state "config-files" (removed, settings kept), asking
 * dpkg-query rather than parsing dpkg's database files. Returns the count, or -1.
 */
static int removed_packages(char *names[], int max)
{
    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0)
        return -1;
    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    if (pid == 0) {
        int devnull = open("/dev/null", O_RDONLY | O_CLOEXEC);
        if (devnull >= 0)
            dup2(devnull, STDIN_FILENO);
        dup2(fds[1], STDOUT_FILENO);
        char *const argv[] = {"dpkg-query", "-W", "-f", "${db:Status-Status} ${binary:Package}\\n", NULL};
        execve("/usr/bin/dpkg-query", argv, clean_env);
        _exit(127);
    }
    close(fds[1]);
    FILE *f = fdopen(fds[0], "r");
    if (!f) {
        close(fds[0]);
        waitpid(pid, NULL, 0);
        return -1;
    }
    int count = 0;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = '\0';
        static const char prefix[] = "config-files ";
        if (strncmp(line, prefix, sizeof prefix - 1) != 0)
            continue;
        const char *name = line + sizeof prefix - 1;
        if (count < max && dc_valid_package_name(name)) {
            names[count] = strdup(name);
            if (names[count])
                ++count;
        }
    }
    fclose(f);
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        for (int i = 0; i < count; ++i)
            free(names[i]);
        return -1;
    }
    return count;
}

static int purge_configs(void)
{
    char *names[MAX_PURGE];
    int n = removed_packages(names, MAX_PURGE);
    if (n < 0) {
        fputs("disk-control-helper: dpkg-query failed\n", stderr);
        return EXIT_TOOL_FAILED;
    }
    if (n == 0) {
        puts("purged 0");
        return EXIT_OK;
    }
    char *argv[MAX_PURGE + 4];
    int a = 0;
    argv[a++] = "dpkg";
    argv[a++] = "--purge";
    for (int i = 0; i < n; ++i)
        argv[a++] = names[i];
    argv[a] = NULL;
    int rc = run("/usr/bin/dpkg", argv);
    for (int i = 0; i < n; ++i)
        free(names[i]);
    if (rc != 0) {
        fprintf(stderr, "disk-control-helper: dpkg --purge failed (%d)\n", rc);
        return EXIT_TOOL_FAILED;
    }
    printf("purged %d\n", n);
    return EXIT_OK;
}

static int usage(void)
{
    fputs("usage: disk-control-helper clean-system apt|logs|crash|journal...\n"
          "       disk-control-helper purge-configs\n", stderr);
    return EXIT_USAGE;
}

int main(int argc, char **argv)
{
    /* Start from a known-clean process state before looking at anything. */
    clearenv();
    umask(022);
    close_extra_fds();

    static const char *const items[] = {"apt", "logs", "crash", "journal"};
    enum { NITEMS = 4 };
    int wanted[NITEMS] = {0};

    if (argc < 2)
        return usage();
    if (strcmp(argv[1], "clean-system") == 0) {
        if (argc < 3 || argc > 2 + NITEMS)
            return usage();
        for (int i = 2; i < argc; ++i) {
            int found = 0;
            for (int k = 0; k < NITEMS; ++k) {
                if (strcmp(argv[i], items[k]) == 0) {
                    if (wanted[k])
                        return usage(); /* each at most once */
                    wanted[k] = found = 1;
                }
            }
            if (!found)
                return usage();
        }
    } else if (strcmp(argv[1], "purge-configs") == 0) {
        if (argc != 2)
            return usage();
    } else {
        return usage();
    }

    if (geteuid() != 0 || getuid() != 0) {
        fputs("disk-control-helper: must be run through pkexec\n", stderr);
        return EXIT_NOT_ROOT;
    }
    if (chdir("/") != 0)
        return EXIT_TOOL_FAILED;

    if (strcmp(argv[1], "purge-configs") == 0)
        return purge_configs();

    int failures = 0;
    for (int k = 0; k < NITEMS; ++k)
        if (wanted[k])
            failures += clean_one(items[k]);
    return failures ? EXIT_PARTIAL : EXIT_OK;
}
