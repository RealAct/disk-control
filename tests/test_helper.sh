#!/bin/sh
# Disk Control: Created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
# Checks that the helper rejects every input outside its fixed vocabulary,
# and refuses to act when not root. Never run as root in CI.
set -u
H="$1"
fail=0
expect() { want=$1; shift; "$H" "$@" >/dev/null 2>&1; got=$?; if [ "$got" -ne "$want" ]; then echo "FAIL: '$*' exited $got, wanted $want"; fail=1; fi; }
expect 2
expect 2 clean-system
expect 2 clean-system apt apt
expect 2 clean-system apt bogus
expect 2 clean-system /var/log
expect 2 clean-system "apt; rm -rf /"
expect 2 clean-system ../../etc/passwd
expect 2 clean-system apt logs crash journal apt
expect 2 clean-system APT
expect 2 purge-configs extra
expect 2 purge-configs vim
expect 2 clean
expect 2 --help
expect 2 rm -rf /
if [ "$(id -u)" -ne 0 ]; then
  expect 3 clean-system apt
  expect 3 clean-system apt logs crash journal
  expect 3 clean-system journal logs
  expect 3 purge-configs
fi
exit $fail
