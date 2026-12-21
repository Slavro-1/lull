# Dependency preflight for install.sh. This file is sourced, not installed.

installer_distro() {
  local release_file ID=unknown
  for release_file in "$@"; do
    if [[ -r "$release_file" ]]; then
      source "$release_file"
      break
    fi
  done
  printf '%s\n' "$ID"
}

installer_package_manager() {
  case "$1" in
    debian|ubuntu|pop) printf 'apt\n' ;;
    fedora) printf 'dnf\n' ;;
    arch) printf 'pacman\n' ;;
    *) printf 'unsupported\n' ;;
  esac
}

PYTHON_CHECK='import sys, tomllib; sys.exit(sys.version_info < (3, 11))'
GI_CHECK='from gi.repository import Gio, GLib'
CAIRO_CHECK='import cairo'
PILLOW_CHECK='from PIL import Image, ImageDraw'
ENGINE_PKGCONFIG_MODS=(sdl2 gl egl gbm pangocairo libpulse-simple x11 xext xrandr wayland-client wayland-egl json-glib-1.0 zlib Qt6Core Qt6Gui Qt6OpenGL Qt6Qml Qt6Quick Qt6Network Qt6DBus Qt6Concurrent)

installer_engine_build_ready() {
  command -v g++ >/dev/null 2>&1 || return 1
  local tool
  for tool in /usr/lib/qt6/bin/qsb /usr/lib64/qt6/bin/qsb qsb-qt6 qsb; do
    if command -v "$tool" >/dev/null 2>&1; then break; fi
  done
  command -v "$tool" >/dev/null 2>&1 || return 1
  command -v cc >/dev/null 2>&1 || return 1
  command -v make >/dev/null 2>&1 || return 1
  command -v pkg-config >/dev/null 2>&1 || return 1
  command -v wayland-scanner >/dev/null 2>&1 || return 1
  pkg-config --exists "${ENGINE_PKGCONFIG_MODS[@]}" >/dev/null 2>&1
}

installer_python_ready() {
  "$1" -c "$PYTHON_CHECK" >/dev/null 2>&1
}

offer_packages() {
  local reason=$1 answer= status
  shift
  printf '\n%s\n  ' "$reason"
  printf '%q ' "$@"
  printf '\nRun this package installation command? [y/N] '
  if ! IFS= read -r answer || [[ ! ${answer,,} =~ ^(y|yes)$ ]]; then
    printf 'Permission not granted. Package command skipped.\n'
    return 1
  fi
  if "$@"; then
    return 0
  else
    status=$?
    printf 'Package command failed (exit %s). Check its output above.\n' "$status" >&2
    return 1
  fi
}

manual_dependencies() {
  local python=$1
  shift
  if (( $# )); then
    printf 'Ask your system administrator to make these distro packages available: %s\n' "$*"
  fi
  printf '%s\n' 'Use your distribution’s package manager to install system Python 3.11 or newer,' \
    'PyGObject (GLib/Gio), PyCairo, and Pillow.' \
    'To check the required Python dependencies, run:'
  printf "  %q -c '%s'\n" "$python" "$PYTHON_CHECK" "$python" "$GI_CHECK" "$python" "$PILLOW_CHECK"
  printf '%s\n' 'Rerun ./install.sh when the required checks pass.'
}

check_dependencies() {
  local python=$1 distro=$2 manager python_package gi_package cairo_package pillow_package
  shift 2
  local -a admin=("$@") install_command=() required=()
  local automatic=false python_state=missing gi_state='not checked' cairo_state='not checked' pillow_state='not checked'
  manager=$(installer_package_manager "$distro")
  case "$manager" in
    apt)
      install_command=("${admin[@]}" apt install)
      python_package=python3
      gi_package=python3-gi
      cairo_package=python3-cairo
      pillow_package=python3-pil
      ;;
    dnf)
      install_command=("${admin[@]}" dnf install)
      python_package=python3
      gi_package=python3-gobject
      cairo_package=python3-cairo
      pillow_package=python3-pillow
      ;;
    pacman)
      install_command=("${admin[@]}" pacman -S --needed)
      python_package=python
      gi_package=python-gobject
      cairo_package=python-cairo
      pillow_package=python-pillow
      ;;
  esac

  if [[ "$manager" == unsupported ]]; then
    printf 'Automatic package installation is unavailable for distro ID %s.\n' "$distro"
  elif command -v "$manager" >/dev/null; then
    automatic=true
    printf 'Package manager: %s (%s)\n' "$manager" "$distro"
  else
    printf 'Automatic package installation is unavailable because %s was not found.\n' "$manager"
  fi

  if installer_python_ready "$python"; then
    python_state=present
    gi_state=missing
    cairo_state=missing
    pillow_state=missing
    if "$python" -c "$GI_CHECK" >/dev/null 2>&1; then gi_state=present; fi
    if "$python" -c "$CAIRO_CHECK" >/dev/null 2>&1; then cairo_state=present; fi
    if "$python" -c "$PILLOW_CHECK" >/dev/null 2>&1; then pillow_state=present; fi
  elif [[ -e "$python" ]]; then
    python_state='unusable (3.11+ required)'
  fi

  printf '\nDependency check\n'
  printf '  Required     Python 3.11+ (%s): %s\n' "$python" "$python_state"
  printf '  Required     Pillow (world plate generation): %s\n' "$pillow_state"
  printf '  Recommended  PyGObject (lull-tray SNI): %s\n' "$gi_state"
  printf '  Recommended  PyCairo (lull-tray icon): %s\n' "$cairo_state"

  if [[ "$python_state" != missing && "$python_state" != present ]]; then
    printf '\nThe system Python must support Python 3.11 or newer. You may need a newer distro release.\n' >&2
    manual_dependencies "$python"
    printf 'Installation stopped before copying any Lull files.\n' >&2
    return 1
  fi

  if [[ "$python_state" != present || "$pillow_state" != present ]]; then
    if ! $automatic; then
      manual_dependencies "$python" ${python_package:+"$python_package"} ${pillow_package:+"$pillow_package"}
      printf 'Installation stopped before copying any Lull files.\n' >&2
      return 1
    fi
    if [[ "$python_state" == missing ]]; then required+=("$python_package"); fi
    if [[ "$pillow_state" != present ]]; then required+=("$pillow_package"); fi
    if ! offer_packages 'Install required Python packages for Lull.' \
      "${install_command[@]}" "${required[@]}"; then
      printf 'Installation stopped before copying any Lull files. Required dependencies are still unverified.\n' >&2
      return 1
    fi
    if ! installer_python_ready "$python" || ! "$python" -c "$PILLOW_CHECK"; then
      printf 'The required Python or Pillow import check still fails. No Lull files were copied.\n' >&2
      manual_dependencies "$python"
      return 1
    fi
  fi

  local -a tray_pkgs=()
  if ! "$python" -c "$GI_CHECK" >/dev/null 2>&1 && [[ -n "${gi_package:-}" ]]; then tray_pkgs+=("$gi_package"); fi
  if ! "$python" -c "$CAIRO_CHECK" >/dev/null 2>&1 && [[ -n "${cairo_package:-}" ]]; then tray_pkgs+=("$cairo_package"); fi
  if (( ${#tray_pkgs[@]} )) && $automatic; then
    offer_packages 'Install PyGObject and PyCairo for the lull-tray system tray (recommended).' \
      "${install_command[@]}" "${tray_pkgs[@]}" || true
  fi
}

check_native_engine_dependencies() {
  local python=$1 distro=$2 manager qt_wayland_package
  shift 2
  local -a admin=("$@") install_command=() engine_packages=()
  manager=$(installer_package_manager "$distro")
  case "$manager" in
    apt)
      install_command=("${admin[@]}" apt install)
      qt_wayland_package=qt6-wayland
      engine_packages=(build-essential pkg-config libsdl2-dev libgl-dev libegl-dev libgbm-dev libcairo2-dev libpango1.0-dev libpulse-dev libx11-dev libxext-dev libxrandr-dev libwayland-dev wayland-protocols libjson-glib-dev zlib1g-dev qt6-base-dev libqt6opengl6-dev qt6-declarative-dev qt6-shader-baker "$qt_wayland_package" qml6-module-qtquick qml6-module-qtquick-layouts qml6-module-qtqml-workerscript)
      ;;
    dnf)
      install_command=("${admin[@]}" dnf install)
      qt_wayland_package=qt6-qtwayland
      engine_packages=(gcc make pkgconf-pkg-config SDL2-devel mesa-libGL-devel mesa-libEGL-devel mesa-libgbm-devel cairo-devel pango-devel pulseaudio-libs-devel libX11-devel libXext-devel libXrandr-devel wayland-devel wayland-protocols-devel json-glib-devel zlib-devel gcc-c++ qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtshadertools-devel "$qt_wayland_package")
      ;;
    pacman)
      install_command=("${admin[@]}" pacman -S --needed)
      qt_wayland_package=qt6-wayland
      engine_packages=(base-devel pkgconf sdl2 mesa cairo pango libpulse libx11 libxext libxrandr wayland wayland-protocols json-glib zlib qt6-base qt6-declarative qt6-shadertools "$qt_wayland_package")
      ;;
  esac

  local engine_state=missing
  if installer_engine_build_ready; then engine_state=present; fi
  printf '  Required     Native OpenGL 4.3+ / Wayland / Qt 6 build toolchain: %s\n' "$engine_state"

  if [[ "$engine_state" != present ]]; then
    if [[ "$manager" != unsupported ]] && command -v "$manager" >/dev/null; then
      offer_packages 'Install native OpenGL 4.3+ / Wayland / Qt 6 build dependencies.' \
        "${install_command[@]}" "${engine_packages[@]}" || true
    else
      printf 'Install C and C++20 compilers, Qt 6 moc and qsb, make, pkg-config, wayland-scanner, and development headers for: %s\n' "${ENGINE_PKGCONFIG_MODS[*]}" >&2
    fi
    if ! installer_engine_build_ready; then
      printf 'Native OpenGL engine build dependencies are still missing. Install them or use a prebuilt release (.deb / .tar.xz).\n' >&2
      return 1
    fi
  fi

  if [[ "${XDG_SESSION_TYPE:-}" == wayland || -n "${WAYLAND_DISPLAY:-}" ]]; then
    local qt_libdir qt_platform_dir
    qt_libdir=$(pkg-config --variable=libdir Qt6Gui)
    qt_platform_dir="$qt_libdir/qt6/plugins/platforms"
    if [[ ! -f "$qt_platform_dir/libqwayland.so" && ! -f "$qt_platform_dir/libqwayland-generic.so" ]]; then
      if [[ "$manager" != unsupported ]] && command -v "$manager" >/dev/null; then
        offer_packages 'Install the Qt 6 Wayland platform plugin for Lull Studio (recommended).' \
          "${install_command[@]}" "$qt_wayland_package" || true
      else
        printf 'Install the Qt 6 Wayland platform plugin to run Lull Studio on Wayland.\n'
      fi
    fi
  fi
}
