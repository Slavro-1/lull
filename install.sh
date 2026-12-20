#!/usr/bin/env bash
# Installs Lull (Living Canvas): native OpenGL 4.6 stage, Studio CLI, idle watcher, and system tray.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
PYTHON=/usr/bin/python3
require_source() {
  if [[ ! -f "$HERE/$1" ]]; then
    printf 'Missing %s. Run the installer from a complete checkout or extracted archive.\n' "$1" >&2
    exit 1
  fi
}

for file in installer/dependencies.sh installer/install_files.py installer/program-files.tsv; do
  require_source "$file"
done

user_mode=0
prebuilt_mode=0
while (( $# )); do
  case "$1" in
    --user) user_mode=1; shift ;;
    --prebuilt) prebuilt_mode=1; shift ;;
    -h|--help)
      printf '%s\n' \
        'Usage: ./install.sh [--user] [--prebuilt]' \
        '  --user      Install into ~/.local without sudo.' \
        '  --prebuilt  Skip rebuilding engine/bin/lull-stage if already present.'
      exit 0 ;;
    *) printf 'Unknown option: %s (see ./install.sh --help)\n' "$1" >&2; exit 2 ;;
  esac
done

while IFS=$'\t' read -r file _; do
  if [[ "$file" == "engine/bin/"* && -f "$HERE/engine/Makefile" ]]; then
    continue
  fi
  if [[ ( "$file" == "qt_studio/bin/"* || "$file" == "qt_studio/shaders/"*.qsb ) && -f "$HERE/qt_studio/Makefile" ]]; then
    continue
  fi
  require_source "$file"
done < "$HERE/installer/program-files.tsv"

admin=()
if (( user_mode )); then
  printf '%s\n' 'User install mode (--user): installing into ~/.local without sudo.'
elif (( EUID != 0 )); then
  if ! command -v sudo >/dev/null; then
    printf 'sudo is required to copy Lull into /usr/local (or pass --user to install into ~/.local).\n' >&2
    exit 1
  fi
  admin=(sudo)
  printf '%s\n' 'sudo is used for package commands you approve and for copying Lull into /usr/local.' \
    'It may ask for your password.'
elif [[ -n "${SUDO_USER:-}" ]]; then
  printf 'Run ./install.sh as your desktop user so login and menu entries are created for you.\n' >&2
  exit 1
fi

if (( ! user_mode )); then
  source "$HERE/installer/dependencies.sh"
  DISTRO_ID="$(installer_distro /etc/os-release /usr/lib/os-release)"
  check_dependencies "$PYTHON" "$DISTRO_ID" "${admin[@]}"
  if [[ -f "$HERE/engine/Makefile" ]] && ! ( (( prebuilt_mode )) && [[ -x "$HERE/engine/bin/lull-stage" ]] ) && declare -F check_native_engine_dependencies >/dev/null; then
    check_native_engine_dependencies "$PYTHON" "$DISTRO_ID" "${admin[@]}"
  fi
fi

if [[ -f "$HERE/engine/Makefile" ]]; then
  if (( prebuilt_mode )) && [[ -x "$HERE/engine/bin/lull-stage" ]]; then
    printf 'Using prebuilt native OpenGL 4.6 stage (lull-stage).\n'
  else
    printf 'Building native OpenGL 4.6 stage (lull-stage)...\n'
    make -C "$HERE/engine" all
  fi
fi
require_source "engine/bin/lull-stage"
if [[ -f "$HERE/qt_studio/Makefile" ]]; then
  if (( prebuilt_mode )) && [[ -x "$HERE/qt_studio/bin/lull-studio" ]]; then
    printf 'Using prebuilt native Qt 6 Quick Studio (lull-studio).\n'
  else
    printf 'Building native Qt 6 Quick Studio (lull-studio)...\n'
    make -C "$HERE/qt_studio" all
  fi
fi
require_source "qt_studio/bin/lull-studio"

printf '\nChecking the source files...\n'
if ! "$PYTHON" -I "$HERE/installer/install_files.py" validate; then
  printf 'Source validation failed. No Lull files were copied.\n' >&2
  exit 1
fi

if (( user_mode )); then
  "$PYTHON" -I "$HERE/installer/install_files.py" --user install
  printf '\n%s\n' 'Lull installed to ~/.local. Ensure ~/.local/bin is in your PATH.'
else
  "$PYTHON" -I "$HERE/installer/install_files.py" install
fi
printf '\n%s\n' 'Lull installed. Run lull --studio to open Studio or lull to start fullscreen.' \
  'Log out and back in to load the updated idle watcher. It starts when Auto-Idle is enabled.' \
  'Run lull-idle --diagnose to check idle detection for your session.'
