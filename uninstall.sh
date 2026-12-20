#!/usr/bin/env bash
# Removes Lull files installed by install.sh. Keeps saved settings in ~/.config/lull.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
user_mode=0
while (( $# )); do
  case "$1" in
    --user) user_mode=1; shift ;;
    -h|--help)
      printf '%s\n' \
        'Usage: ./uninstall.sh [--user]' \
        '  --user  Remove a ~/.local user installation without sudo.'
      exit 0 ;;
    *) printf 'Unknown option: %s (see ./uninstall.sh --help)\n' "$1" >&2; exit 2 ;;
  esac
done

if (( user_mode )); then
  /usr/bin/python3 -I "$HERE/installer/install_files.py" --user uninstall
else
  /usr/bin/python3 -I "$HERE/installer/install_files.py" uninstall
fi
printf 'Lull removed. Saved settings remain in ~/.config/lull.\n'
