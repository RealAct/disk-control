# Disk Control

A lightweight, safety-first disk cleanup app for **Deepin** and other **Debian-based** desktops.
Clean junk files, find large and old files, spot duplicates and remove the leftovers of apps you
have uninstalled, from a clean, Deepin-style window or the system tray.
Disk Control is the sister app of [Memory Control](https://github.com/RealAct/memory-control).

![Overview](docs/screenshots/overview.png)

## Features

- **Overview**: how full your home disk is, with the space taken by junk files, large & old files,
  duplicates and app leftovers drawn in colour in the gauge, the rest in grey as Other files (legend on its left) and how much
  could be reclaimed under it; the system disk when it is separate, Deepin's Data partition
  (optional in Options → Overview) and the total size of your disks, as Deepin Disk Manager shows it.
  Each tool's card shows how much it found (junk and leftovers that can be cleaned, space held
  by duplicate copies, large files), measured once in the background at low priority, one tool
  after another, when the window first opens; and one-click access to every tool and to Memory Control.
- **Junk files**: app caches, thumbnails, Flatpak caches, the Trash, old temporary files and old
  logs in your home folder; plus, with an administrator password, downloaded package files
  (`apt clean`), rotated system logs, crash reports and the systemd journal (kept to 2 weeks).
- **Large & old files**: the biggest files under a folder you choose, optionally only those not
  changed for 3 months, 6 months, 1 year or 2 years.
- **Duplicates**: identical files grouped by content (size, then a quick partial hash, then a full
  SHA-256). One copy of every group is always kept, and you choose which one is pre-selected
  for keeping (oldest, newest or shortest path).
- **App leftovers**: settings, caches and data of removed `.deb` packages and Flatpaks, menu
  entries whose program is gone, and the settings dpkg keeps after a package is removed
  (`dpkg --purge`, with an administrator password).
- **System tray**: disk usage at a glance, Open Main Window, each tool, Open Memory Control,
  Options, About and Quit. A notification warns when the disk runs low (optional).
- **Memory Control button**: opens Memory Control when it is installed; otherwise a dialog offers
  to download it.
- **Deepin look**: built with DTK when available, with the same layout, colours and widgets as
  Memory Control. Without DTK it builds as a plain Qt app with the same layout.

| Junk files | Large & old files | Duplicates |
|---|---|---|
| ![Junk files](docs/screenshots/junk.png) | ![Large & old files](docs/screenshots/large-files.png) | ![Duplicates](docs/screenshots/duplicates.png) |

| App leftovers | Options | About | Credits |
|---|---|---|---|
| ![App leftovers](docs/screenshots/leftovers.png) | ![Options](docs/screenshots/options.png) | ![About](docs/screenshots/about.png) | ![Credits](docs/screenshots/credits.png) |

Screenshots are from a headless test session without a compositor or icon theme; on Deepin the
window is translucent with blur.

## Safety first

Disk Control is built so that a wrong click cannot cost you important files:

- **Nothing is removed without a preview and a confirmation.** Every tool scans first and shows
  exactly what it found; the confirmation dialog lists the items and their size, and its default
  button is Cancel.
- **Move to Trash is the default.** Files go to the standard freedesktop Trash (the one your file
  manager shows), so they can be restored. Permanent deletion is a separate, red button.
- **System folders are off limits.** User files are only removed under your home folder, `/tmp`,
  `/var/tmp` and folders you picked yourself; `/`, `/usr`, `/etc`, `/boot`, `/proc` and the like, and
  your home folder itself, are refused even if a path is crafted to point there.
- **Symlinks are never followed.** Scans don't follow links, and removal opens every folder on the
  way with `O_NOFOLLOW`, then checks that the file is still the one that was scanned (device,
  inode, size, modification time). A file swapped for a link after the scan is skipped.
- **Scans stay on one disk** and skip other mounted filesystems.
- **Duplicates keep one copy**: the copy being kept is hashed again right before any other copy is
  removed; if it changed or is gone, nothing in that group is touched.
- **Leftovers are matched conservatively**: nothing is shown that matches an installed package,
  a Flatpak, a running program or the desktop itself, and folders that don't match a removed
  package are only listed (unticked) when you ask for them.
- **Excluded folders** (Options) are never scanned or removed.

## Lightweight by design

- Native C++/Qt Widgets: no web engine, no QML, no scripting runtime.
- Scans run on one background thread with low CPU priority (`nice 10`) and idle I/O priority;
  duplicate hashing reads files with `O_NOATIME` and tells the kernel not to keep them in the page cache, so a scan of a big
  disk doesn't slow down what you are doing or push your apps out of memory.
- While the window is closed nothing runs: the tray only checks free space every 10 minutes (one
  `statvfs` call). The main window is created on first use, and the Overview's measurements run
  once per session, one tool at a time, at the same low priority as any other scan.
- Measured on Qt 6: about 3.3 MB of private memory in the tray, about 5.3 MB with the window open
  (the DTK build adds DTK's own shared libraries).

## Security

- **The app never runs as root** and refuses to start if it is. Files are created with `umask 077`.
- System-wide clean-ups are done by a separate, small C helper,
  `/usr/libexec/disk-control/disk-control-helper`. It is **not setuid**; the app runs it through
  `pkexec`, and the polkit actions `io.github.realact.diskcontrol.clean-system` and
  `io.github.realact.diskcontrol.purge-configs` require an administrator password
  (`auth_admin_keep`) for active local sessions and deny everything else.
- The helper accepts a fixed vocabulary only: `clean-system` with any of `apt`, `logs`, `crash`,
  `journal`, or `purge-configs`. It takes no paths, clears its environment, closes inherited file
  descriptors, removes only regular files that match fixed patterns in fixed system folders (never
  following symlinks), and runs `journalctl`, `dpkg-query` and `dpkg` by absolute path
  without a shell. The package names it purges come from dpkg itself, never from the app.
- Memory Control and your file manager are started with an argument list (no shell).
- Single-instance activation uses the session D-Bus, which only the same user can reach.
- Built with `-fstack-protector-strong`, `_FORTIFY_SOURCE`, full RELRO, PIE, stack-clash and
  CET protection.

See [SECURITY.md](SECURITY.md) to report a problem.

## Launching from Memory Control

Disk Control implements the contract in Memory Control's
[docs/SISTER-APP.md](https://github.com/RealAct/memory-control/blob/main/docs/SISTER-APP.md):

```
disk-control --module=<junk|large-files|duplicates|leftovers|overview>
```

An unknown or missing module opens the overview. If Disk Control is already running, a second
launch raises its window and switches to the requested tool (D-Bus service
`io.github.realact.DiskControl`, method `Activate(module)`), so it is safe to call repeatedly.

## Languages

The app follows the system language. English and **Spanish** are included; the desktop entry
and the polkit password prompt are translated too. To add a language, copy
`translations/disk-control_es.ts`, rename it for the new locale (for example
`disk-control_fr.ts`), translate it with Qt Linguist, and rebuild: every `translations/*.ts`
is compiled and embedded automatically. Refresh the source strings with
`lupdate -no-obsolete -locations none src -ts translations/*.ts`.

## Building

Deepin 23 / Debian 12 / Ubuntu 22.04 or newer:

```sh
sudo apt install build-essential cmake qtbase5-dev libqt5svg5-dev qttools5-dev qttools5-dev-tools libdtkwidget-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBEXECDIR=libexec
cmake --build build -j
ctest --test-dir build      # run as a normal user
sudo cmake --install build
```

Options:

| CMake option | Default | Meaning |
|---|---|---|
| `DC_DTK` | `AUTO` | Use DTK for the native Deepin look (`ON`, `OFF`, `AUTO`). |
| `DC_QT6` | `OFF` | Build against Qt 6 (and DTK 6 when found) instead of Qt 5. |
| `DC_BUILD_TESTS` | `ON` | Build the unit tests. |

Qt 6 without DTK: `sudo apt install qt6-base-dev qt6-svg-dev qt6-tools-dev qt6-tools-dev-tools qt6-l10n-tools` and add `-DDC_QT6=ON`.

### Debian package

Ready-made packages for **Deepin 23**, **Deepin 25** and **Debian 12** are built by the
`packages` workflow on every push to `main` (Actions → packages → Artifacts), and attached to a
GitHub release when a `v*` tag is pushed. Install the one matching your system with
`sudo apt install ./disk-control_<version>_amd64_<target>.deb`.

To build one yourself, on the system you want to install it on:

```sh
sudo apt install devscripts debhelper
dpkg-buildpackage -us -uc -b
sudo apt install ../disk-control_0.3.1_amd64.deb
```

The package build fails if any installed file is missing the credits (`tests/check-credits.sh`).

### Making a release

Bump the version in `CMakeLists.txt` (`project(... VERSION x.y.z)`), `debian/changelog` and the
AppStream `<releases>` entry, and merge that to `main`. The `packages` workflow sees a version with
no tag yet, builds the packages, and publishes release `vX.Y.Z` with them attached.

## Usage

```
disk-control                      # open the window (or raise the running one)
disk-control --module=duplicates  # open a tool
disk-control --background         # start in the tray, e.g. at login
```

"Launch at login" in Options writes an XDG autostart entry that uses `--background`.

## Layout

```
src/core/      scanners, safe paths, Trash and removal, no GUI (unit tested)
src/           controller, tray, polkit runner, settings, Memory Control launcher
src/ui/        main window, pages, dialogs and custom-painted widgets
helper/        the privileged helper (plain C) and the patterns it shares with the app
data/          desktop entry, polkit policy, AppStream metadata, icons, man page
debian/        Debian packaging
tests/         unit tests, helper input tests and the credits check
```

## Credits

Created by Eli Linares for [deepinenespañol.org](https://deepinenespañol.org/) ·
[realact.net](https://realact.net)

## License

GPL-3.0-or-later. See [LICENSE](LICENSE).
