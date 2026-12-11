# Security policy

Please report security problems privately through GitHub's
"Report a vulnerability" button on this repository rather than in a public issue.

## Threat model in short

- The GUI runs unprivileged, refuses to run as root, and only removes files the user owns,
  inside the user's home folder, `/tmp`, `/var/tmp` or folders the user picked. System folders and
  the home folder itself are refused by `src/core/safepath.cpp`, whatever path is passed in.
- Removal never follows symlinks: every folder on the way is opened with `O_NOFOLLOW` and the file
  is checked against what was scanned (device, inode, type, size, modification time) right before
  it is moved to the Trash or deleted, so swapping a file for a link after the scan does nothing.
- The only privileged code is `helper/disk-control-helper.c`, reachable only through `pkexec` and the
  polkit actions `io.github.realact.diskcontrol.clean-system` and
  `io.github.realact.diskcontrol.purge-configs`. Changes to the helper, `helper/dc-patterns.h` or
  the policy need extra review: keep its input vocabulary fixed, never pass paths, environment or
  free-form text to it, and never make it setuid.
- External programs (Memory Control, the file manager) are started without a shell.

## Credits

Created by Eli Linares for https://deepinenespañol.org/ · https://realact.net
