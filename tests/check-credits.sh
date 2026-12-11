#!/bin/sh
# Disk Control: Created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#
# Checks that every file in a package tree (or in a .deb) carries the author
# credits, as the project requires. Usage:
#   check-credits.sh <directory>     e.g. debian/disk-control before building the .deb
#   check-credits.sh <file.deb>
set -eu
target="$1"
tmp=""
if [ -f "$target" ]; then
  tmp="$(mktemp -d)"
  dpkg-deb -R "$target" "$tmp"
  target="$tmp"
fi
fail=0
for f in $(find "$target" -type f ! -path '*/DEBIAN/md5sums' | sort); do
  case "$f" in
    *.gz) content="$(zcat "$f" | LC_ALL=C tr -d '\0')" ;;
    *) content="$(LC_ALL=C strings -n 6 "$f" 2>/dev/null || cat "$f")" ;;
  esac
  if printf '%s' "$content" | grep -q 'Eli Linares' &&
     printf '%s' "$content" | grep -q 'realact.net' &&
     printf '%s' "$content" | grep -q 'deepinenespa'; then
    echo "ok       ${f#$target}"
  else
    echo "MISSING  ${f#$target}"
    fail=1
  fi
done
[ -n "$tmp" ] && rm -rf "$tmp"
exit $fail
