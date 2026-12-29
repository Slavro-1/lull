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

if [[ ! -x "$ROOT/qt_studio/bin/lull-studio" || ! -x "$ROOT/qt_studio/bin/lull-stage" ]]; then
  echo "Building native Qt 6.8 QRhi Studio and Stage binaries via CMake..."
  cmake -B "$ROOT/build-v2" -G Ninja -DCMAKE_BUILD_TYPE=Release "$ROOT"
  cmake --build "$ROOT/build-v2" --target lull-studio lull-stage
fi

STAGE="$(mktemp -d "${TMPDIR:-/tmp}/lull-deb.XXXXXX")"
trap 'rm -rf "$STAGE"' EXIT

PKG_ROOT="$STAGE/pkg"
mkdir -p "$PKG_ROOT/DEBIAN"

/usr/bin/python3 -I "$ROOT/packaging/stage_install.py" --destdir "$PKG_ROOT" --prefix /usr
if [[ -n "${LULL_BAKED_PLATES_DIR:-}" && -d "${LULL_BAKED_PLATES_DIR}" ]]; then
  for plate_dir in "${LULL_BAKED_PLATES_DIR}"/*; do
    wid="$(basename "$plate_dir")"
    if [[ -d "$plate_dir" && -d "$PKG_ROOT/usr/lib/lull/worlds/$wid" ]]; then
      cp -f "$plate_dir"/*.png "$PKG_ROOT/usr/lib/lull/worlds/$wid/" 2>/dev/null || true
    fi
  done
fi
/usr/bin/python3 -I "$ROOT/packaging/bundle_qt_linux.py" --stage-root "$PKG_ROOT/usr/lib/lull/qt_studio"

# Compute installed size in KiB
INSTALLED_KB="$(du -sk "$PKG_ROOT/usr" | awk '{print $1}')"

# Runtime shared-library and Python deps (Qt 6.8.3 runtime is bundled under /usr/lib/lull/qt_studio/qt6)
DEPENDS="libc6 (>= 2.38), libopengl0, libgl1, libvulkan1, libegl1, libgl1-mesa-dri, libpulse0, libx11-6, libxext6, libxcb-cursor0, libxcb-icccm4, libxcb-image0, libxcb-keysyms1, libxcb-render-util0, libxcb-shape0, libxcb-xkb1, libxkbcommon0, libxkbcommon-x11-0, libwayland-client0, libwayland-cursor0, libwayland-egl1, libfontconfig1, libfreetype6, libglib2.0-0t64 | libglib2.0-0, libdbus-1-3, libssl3t64 | libssl3, python3 (>= 3.11), python3-gi, python3-cairo, python3-pil"
RECOMMENDS="xprintidle, ffmpeg, playerctl, wl-clipboard | xclip"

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
Description: Living Canvas — ambient worlds, musical soundscapes, and live wallpapers
 Lull (Living Canvas) ships 24 real-time GPU ambient worlds (Vulkan / OpenGL),
 custom photo and video worlds, real-instrument generative musical soundscapes,
 bespoke clocks, live X11 and Wayland (zwlr_layer_shell_v1) wallpapers,
 graphical-session auto-idle activation, and a StatusNotifierItem system tray.
EOF
chmod 0644 "$PKG_ROOT/DEBIAN/control"

# Deterministic timestamps if SOURCE_DATE_EPOCH is set
if [[ -n "${SOURCE_DATE_EPOCH:-}" ]]; then
  find "$PKG_ROOT" -exec touch -h -d "@${SOURCE_DATE_EPOCH}" {} +
fi

DEB_PATH="$OUT_DIR/lull_${VERSION}_${ARCH}.deb"
dpkg-deb --root-owner-group --build "$PKG_ROOT" "$DEB_PATH"
echo "Built: $DEB_PATH"
