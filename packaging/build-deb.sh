#!/usr/bin/env bash
# Build a reproducible Debian/Ubuntu/Pop!_OS .deb package without root.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(tr -d '[:space:]' < "$ROOT/VERSION")"
ARCH="$(dpkg --print-architecture 2>/dev/null || uname -m)"
case "$ARCH" in
  x86_64) ARCH=amd64 ;;
  aarch64) ARCH=arm64 ;;
esac

OUT_DIR="${1:-$ROOT/dist}"
mkdir -p "$OUT_DIR"

echo "Ensuring native engine (lull-stage, liblull_engine.so) and Qt 6 Studio are up to date..."
make -C "$ROOT/engine" all
make -C "$ROOT/qt_studio" all

STAGE="$(mktemp -d "${TMPDIR:-/tmp}/lull-deb.XXXXXX")"
trap 'rm -rf "$STAGE"' EXIT

PKG_ROOT="$STAGE/pkg"
mkdir -p "$PKG_ROOT/DEBIAN"

/usr/bin/python3 -I "$ROOT/packaging/stage_install.py" --destdir "$PKG_ROOT" --prefix /usr

# Compute installed size in KiB
INSTALLED_KB="$(du -sk "$PKG_ROOT/usr" | awk '{print $1}')"

# Runtime shared-library and Python deps: match Ubuntu 24.04 / Debian 13+ / Pop!_OS 24.04+
DEPENDS="libc6 (>= 2.38), libsdl2-2.0-0, libgl1, libegl1, libegl-mesa0, libglx-mesa0, libgl1-mesa-dri, libgbm1, libcairo2, libpango-1.0-0, libpangocairo-1.0-0, libpulse0, libx11-6, libxext6, libxrandr2, libwayland-client0, libwayland-egl1, libjson-glib-1.0-0, libglib2.0-0, zlib1g, libqt6core6t64 | libqt6core6, libqt6gui6t64 | libqt6gui6, libqt6opengl6t64 | libqt6opengl6, libqt6qml6, libqt6qmlmodels6, libqt6quick6, libqt6network6t64 | libqt6network6, libqt6dbus6t64 | libqt6dbus6, qml6-module-qtqml, qml6-module-qtqml-models, qml6-module-qtqml-workerscript, qml6-module-qtquick, qml6-module-qtquick-window, qml6-module-qtquick-layouts, python3 (>= 3.11), python3-gi, python3-cairo, python3-pil, gir1.2-gtk-4.0, gir1.2-adw-1"
RECOMMENDS="qt6-wayland, xprintidle, ffmpeg, playerctl, wl-clipboard | xclip"

cat > "$PKG_ROOT/DEBIAN/control" <<EOF
Package: lull
Version: ${VERSION}
Section: graphics
Priority: optional
Architecture: ${ARCH}
Maintainer: Slavro-1 <Slavro-1@users.noreply.github.com>
Homepage: https://github.com/Slavro-1/lull
Installed-Size: ${INSTALLED_KB}
Depends: ${DEPENDS}
Recommends: ${RECOMMENDS}
Description: Living Canvas — OpenGL 4.3+ ambient worlds, soundscapes, and live wallpapers
 Lull (Living Canvas) ships 24 ambient worlds with OpenGL 4.3+ and an
 OpenGL 3.3 fallback for fragment worlds. It includes bespoke clocks,
 a two-layer procedural soundscape mixer, live X11 and Wayland
 (zwlr_layer_shell_v1) wallpapers, graphical-session idle activation,
 and a StatusNotifierItem system tray.
EOF
chmod 0644 "$PKG_ROOT/DEBIAN/control"

# Deterministic timestamps if SOURCE_DATE_EPOCH is set
if [[ -n "${SOURCE_DATE_EPOCH:-}" ]]; then
  find "$PKG_ROOT" -exec touch -h -d "@${SOURCE_DATE_EPOCH}" {} +
fi

DEB_PATH="$OUT_DIR/lull_${VERSION}_${ARCH}.deb"
dpkg-deb --root-owner-group --build "$PKG_ROOT" "$DEB_PATH"
echo "Built: $DEB_PATH"
