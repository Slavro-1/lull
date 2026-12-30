#!/usr/bin/env bash
# Build a reproducible, portable, zero-sudo Linux .tar.xz release bundle containing prebuilt lull-stage.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(tr -d '[:space:]' < "$ROOT/VERSION")"
ARCH="$(uname -m)"
OUT_DIR="${1:-$ROOT/dist}"
mkdir -p "$OUT_DIR"

if [[ ! -x "$ROOT/qt_studio/bin/lull-studio" || ! -x "$ROOT/qt_studio/bin/lull-stage" ]]; then
  echo "Building native Qt 6.8 QRhi Studio and Stage binaries via CMake..."
  cmake -B "$ROOT/build-v2" -G Ninja -DCMAKE_BUILD_TYPE=Release "$ROOT"
  cmake --build "$ROOT/build-v2" --target lull-studio lull-stage
fi

EPOCH="${SOURCE_DATE_EPOCH:-$(git -C "$ROOT" log -1 --format=%ct 2>/dev/null || date +%s)}"
STAGE="$(mktemp -d "${TMPDIR:-/tmp}/lull-tar.XXXXXX")"
trap 'rm -rf "$STAGE"' EXIT

BUNDLE_NAME="lull-${VERSION}-linux-${ARCH}"
BUNDLE_DIR="$STAGE/$BUNDLE_NAME"
mkdir -p "$BUNDLE_DIR"

/usr/bin/python3 -I "$ROOT/packaging/stage_install.py" --destdir "$BUNDLE_DIR" --prefix "" --no-doc
if [[ -n "${LULL_BAKED_PLATES_DIR:-}" && -d "${LULL_BAKED_PLATES_DIR}" ]]; then
  for plate_dir in "${LULL_BAKED_PLATES_DIR}"/*; do
    wid="$(basename "$plate_dir")"
    if [[ -d "$plate_dir" && -d "$BUNDLE_DIR/lib/lull/worlds/$wid" ]]; then
      cp -f "$plate_dir"/*.png "$BUNDLE_DIR/lib/lull/worlds/$wid/" 2>/dev/null || true
    fi
  done
fi
/usr/bin/python3 -I "$ROOT/packaging/bundle_qt_linux.py" --stage-root "$BUNDLE_DIR/lib/lull/qt_studio"
cp -R "$ROOT/LICENSE" "$ROOT/LICENSES" "$BUNDLE_DIR/"

cat > "$BUNDLE_DIR/install-user.sh" <<'EOF'
#!/usr/bin/env bash
# Manifest-verified, zero-sudo per-user installer for Lull (Living Canvas).
# Supports --upgrade / --force to cleanly replace an existing Lull install without touching unrelated files.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
UPGRADE=0
PREFIX="$HOME/.local"
for arg in "$@"; do
  case "$arg" in
    --upgrade|--force) UPGRADE=1 ;;
    *) PREFIX="$arg" ;;
  esac
done
exec /usr/bin/python3 -I - "$HERE" "$PREFIX" "$UPGRADE" <<'PY'
import hashlib, json, os, shutil, sys
from pathlib import Path

here = Path(sys.argv[1]).resolve()
prefix = Path(sys.argv[2]).expanduser().resolve()
upgrade = sys.argv[3] == '1'
xdg_data = Path(os.environ.get('XDG_DATA_HOME') or (Path.home() / '.local' / 'share')).expanduser().resolve()
manifest_path = prefix / 'lib' / 'lull' / '.portable-manifest.json'

def sha256(p: Path) -> str:
    h = hashlib.sha256()
    with p.open('rb') as fh:
        for chunk in iter(lambda: fh.read(65536), b''):
            h.update(chunk)
    return h.hexdigest()

def quote_desktop_exec(path_str: str) -> str:
    if any(ch in path_str for ch in ' \t\n"\'\\'):
        esc = path_str.replace('\\', '\\\\').replace('"', '\\"')
        return f'"{esc}"'
    return path_str

def is_lull_owned_path(dst: Path) -> bool:
    s = str(dst)
    lull_lib = str(prefix / 'lib' / 'lull') + os.sep
    lull_lic = str(prefix / 'share' / 'licenses' / 'lull') + os.sep
    if s.startswith(lull_lib) or s.startswith(lull_lic):
        return True
    if dst.parent == prefix / 'bin' and dst.name in ('lull', 'lull-config', 'lull-idle', 'lull-tray'):
        return True
    if dst in (
        xdg_data / 'applications' / 'lull.desktop',
        xdg_data / 'icons' / 'hicolor' / '512x512' / 'apps' / 'lull.png',
        xdg_data / 'icons' / 'hicolor' / 'scalable' / 'apps' / 'lull.svg',
        xdg_data / 'icons' / 'hicolor' / 'scalable' / 'apps' / 'lull-symbolic.svg',
        xdg_data / 'icons' / 'hicolor' / 'scalable' / 'status' / 'lull-symbolic.svg',
        xdg_data / 'metainfo' / 'io.github.slavro_1.lull.metainfo.xml',
    ):
        return True
    return False

old_owned: dict[str, str] = {}
if manifest_path.is_file():
    try:
        old_owned = json.loads(manifest_path.read_text(encoding='utf-8')).get('files', {})
    except Exception as exc:
        if not upgrade:
            sys.exit(f'Refusing to proceed: unreadable manifest {manifest_path}: {exc}')

# Build source -> destination plan (bytes or source file)
plan: list[tuple[Path, Path | None, bytes | None, int]] = []
for sub in ('bin', 'lib/lull'):
    src_root = here / sub
    for src in sorted(src_root.rglob('*')):
        if src.is_file():
            rel = src.relative_to(here)
            mode = 0o755 if (os.access(src, os.X_OK) or sub == 'bin') else 0o644
            plan.append((prefix / rel, src, None, mode))

license_dir = prefix / 'share' / 'licenses' / 'lull'
for src in (here / 'LICENSE', *sorted((here / 'LICENSES').glob('*.txt'))):
    plan.append((license_dir / src.name, src, None, 0o644))

def rewrite_exec(raw_value: str) -> str:
    parts = raw_value.strip().split()
    if not parts:
        return raw_value
    exe = Path(parts[0]).name
    if exe in ('lull', 'lull-config', 'lull-idle', 'lull-tray'):
        parts[0] = quote_desktop_exec(str(prefix / 'bin' / exe))
    return ' '.join(parts)

desktop_src = (here / 'share' / 'applications' / 'lull.desktop').read_text(encoding='utf-8')
desktop_lines = []
for line in desktop_src.splitlines():
    if line.startswith('Exec='):
        desktop_lines.append('Exec=' + rewrite_exec(line[5:]))
    elif line.startswith('TryExec='):
        desktop_lines.append(f'TryExec={prefix / "bin" / "lull-config"}')
    else:
        desktop_lines.append(line)
plan.append((xdg_data / 'applications' / 'lull.desktop', None, ('\n'.join(desktop_lines) + '\n').encode('utf-8'), 0o644))
for rel in (
    'icons/hicolor/512x512/apps/lull.png',
    'icons/hicolor/scalable/apps/lull.svg',
    'icons/hicolor/scalable/apps/lull-symbolic.svg',
    'icons/hicolor/scalable/status/lull-symbolic.svg',
    'metainfo/io.github.slavro_1.lull.metainfo.xml',
):
    src = here / 'share' / rel
    if src.is_file():
        plan.append((xdg_data / rel, src, None, 0o644))

# Preflight: refuse to overwrite unowned or externally modified files unless upgrading Lull's own files
conflicts = []
for dst, _, _, _ in plan:
    if dst.exists() or dst.is_symlink():
        key = str(dst)
        if key not in old_owned or dst.is_symlink() or not dst.is_file() or sha256(dst) != old_owned[key]:
            if upgrade and is_lull_owned_path(dst):
                continue
            conflicts.append(key)
if conflicts:
    sys.stderr.write('Refusing to overwrite unowned or modified files:\n')
    for c in conflicts[:15]:
        sys.stderr.write(f'  {c}\n')
    sys.exit(1)

new_files: dict[str, str] = {}
for dst, src, payload, mode in plan:
    dst.parent.mkdir(parents=True, exist_ok=True)
    tmp = dst.with_name(f'.{dst.name}.tmp.{os.getpid()}')
    if src is not None:
        shutil.copy2(src, tmp)
    else:
        tmp.write_bytes(payload)
    os.chmod(tmp, mode)
    os.replace(tmp, dst)
    new_files[str(dst)] = sha256(dst)

# Remove obsolete files that belonged solely to the previous portable manifest
for old_path, old_hash in old_owned.items():
    if old_path not in new_files:
        p = Path(old_path)
        if p.is_file() and not p.is_symlink() and sha256(p) == old_hash:
            p.unlink()

manifest_path.parent.mkdir(parents=True, exist_ok=True)
manifest_tmp = manifest_path.with_name(f'.manifest.tmp.{os.getpid()}')
manifest_tmp.write_text(json.dumps({'version': 1, 'prefix': str(prefix), 'files': new_files}, indent=2) + '\n', encoding='utf-8')
os.replace(manifest_tmp, manifest_path)

print(f'Installed Lull (Living Canvas) into {prefix}')
if str(prefix / 'bin') not in os.environ.get('PATH', '').split(':'):
    print(f"Note: add {prefix / 'bin'} to your PATH to run 'lull' and 'lull-config' directly.")
print(f'Try it now: {prefix / "bin" / "lull"} --studio')
PY
EOF
chmod 0755 "$BUNDLE_DIR/install-user.sh"

cat > "$BUNDLE_DIR/uninstall-user.sh" <<'EOF'
#!/usr/bin/env bash
# Manifest-verified uninstaller for the portable Lull user install.
# Only removes files whose SHA-256 still matches the portable manifest; preserves ~/.config/lull.
set -euo pipefail
PREFIX="${1:-$HOME/.local}"
exec /usr/bin/python3 -I - "$PREFIX" <<'PY'
import hashlib, json, os, sys
from pathlib import Path

prefix = Path(sys.argv[1]).expanduser().resolve()
manifest_path = prefix / 'lib' / 'lull' / '.portable-manifest.json'
if not manifest_path.is_file():
    sys.exit(f'No portable manifest found at {manifest_path}; nothing removed.')

def sha256(p: Path) -> str:
    h = hashlib.sha256()
    with p.open('rb') as fh:
        for chunk in iter(lambda: fh.read(65536), b''):
            h.update(chunk)
    return h.hexdigest()

data = json.loads(manifest_path.read_text(encoding='utf-8'))
files = data.get('files', {})
skipped = []
removed = 0
for raw_path, expected in sorted(files.items(), reverse=True):
    p = Path(raw_path)
    if not p.exists() and not p.is_symlink():
        continue
    if p.is_symlink() or not p.is_file() or sha256(p) != expected:
        skipped.append(raw_path)
        continue
    p.unlink()
    removed += 1

if not skipped:
    manifest_path.unlink(missing_ok=True)
    lib_lull = prefix / 'lib' / 'lull'
    if lib_lull.is_dir():
        for pyc in sorted(lib_lull.rglob('__pycache__/*.pyc')):
            if pyc.is_file() and not pyc.is_symlink():
                pyc.unlink(missing_ok=True)
        for d in sorted(lib_lull.rglob('*'), reverse=True):
            if d.is_dir():
                try:
                    d.rmdir()
                except OSError:
                    pass
        try:
            lib_lull.rmdir()
        except OSError:
            pass
else:
    sys.stderr.write('Skipped modified or unowned files:\n')
    for s in skipped:
        sys.stderr.write(f'  {s}\n')
    sys.exit(1)

print(f'Removed {removed} manifest-verified Lull files from {prefix} (saved settings kept in ~/.config/lull).')
PY
EOF
chmod 0755 "$BUNDLE_DIR/uninstall-user.sh"

cat > "$BUNDLE_DIR/README-PORTABLE.txt" <<EOF
Lull ${VERSION} (Living Canvas) — Portable Linux Bundle (${ARCH})

Run directly without installing:
  ./bin/lull --studio
  ./bin/lull --windowed --world rainroom
  ./bin/lull --help

Or install for your user into ~/.local (no sudo required, manifest-verified):
  ./install-user.sh

Uninstall user installation (only removes manifest-verified files):
  ./uninstall-user.sh

Runtime notes:
- Built on Ubuntu 24.04-era glibc (>= 2.38). Works on Ubuntu 24.04+, Pop!_OS 24.04+,
  Debian 13+, Fedora 39+, and Arch Linux with Vulkan / OpenGL,
  PulseAudio/PipeWire, X11/Wayland, Python 3.11+, PyGObject, PyCairo, Pillow,
  and Qt 6.8+ (Quick, QML, Layouts, Network, ShaderTools, D-Bus).
- Graphics: Vulkan / OpenGL via Qt 6.8 QRhi with automatic fallback.
- For Studio on Wayland, install qt6-wayland (qt6-qtwayland on Fedora).
- Includes bundled MIT-licensed acoustic instrument SoundFont (data/lull_instruments.sf2).
- Optional: xprintidle (X11 idle detection), ffmpeg (custom video worlds & MP4 exports).

Licenses:
- See LICENSE for which files each license covers.
- Software: LICENSES/GPL-3.0-or-later.txt
- Original worlds, visual art, and audio assets: LICENSES/CC-BY-NC-SA-4.0.txt
EOF

TAR_PATH="$OUT_DIR/${BUNDLE_NAME}.tar.xz"
tar -C "$STAGE" --sort=name --mtime="@${EPOCH}" --owner=0 --group=0 --numeric-owner -cJf "$TAR_PATH" "$BUNDLE_NAME"
echo "Built: $TAR_PATH"
