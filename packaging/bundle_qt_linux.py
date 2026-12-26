#!/usr/bin/env python3
"""Bundle a self-contained Qt 6.8 runtime into a staged Linux Lull tree.

Places Qt shared libraries, plugins, and QML modules under:
  <stage-root>/qt6/{lib,plugins,qml}
and writes <stage-root>/bin/qt.conf so lull-studio and lull-stage work on
any glibc >= 2.38 Linux distro (Ubuntu 24.04, Zorin OS 18, Pop!_OS, Debian,
Fedora, Arch) regardless of what Qt 6 version the system ships.
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

PLUGIN_GROUPS = {
    'platforms': {'libqxcb.so', 'libqwayland-generic.so', 'libqwayland-egl.so', 'libqoffscreen.so'},
    'xcbglintegrations': None,
    'wayland-graphics-integration-client': None,
    'wayland-decoration-client': None,
    'wayland-shell-integration': None,
    'platforminputcontexts': None,
    'platformthemes': None,
    'imageformats': None,
    'tls': None,
    'networkinformation': None,
    'iconengines': None,
    'egldeviceintegrations': None,
}

QML_SUBDIRS = [
    'QtCore',
    'QtQml',
    'QtQuick/Window',
    'QtQuick/Layouts',
    'QtQuick/Dialogs',
    'QtQuick/Templates',
    'QtQuick/Controls',
    'QtQuick/NativeStyle',
    'Qt/labs/folderlistmodel',
]

SKIP_SUFFIXES = ('.a', '.prl', '.debug', '.la', '.cmake')


def detect_qt_root(explicit: str | None, binaries: list[Path]) -> Path:
    candidates: list[Path] = []
    if explicit:
        candidates.append(Path(explicit))
    for env_key in ('QT_ROOT_DIR', 'Qt6_DIR'):
        val = os.environ.get(env_key, '').strip()
        if val:
            p = Path(val)
            candidates.append(p)
            candidates.append(p.parent.parent.parent)

    # Probe ldd on lull-studio to find the exact Qt 6.8 prefix it was linked against
    for b in binaries:
        if b.is_file():
            try:
                out = subprocess.check_output(['ldd', str(b)], text=True, stderr=subprocess.DEVNULL)
                for line in out.splitlines():
                    if 'libQt6Core.so.6' in line and '=>' in line:
                        lib_path = Path(line.split('=>', 1)[1].strip().split()[0]).resolve()
                        candidates.append(lib_path.parent.parent)
            except Exception:
                pass

    candidates.append(Path.home() / '.local' / 'opt' / 'Qt' / '6.8.3' / 'gcc_64')

    for cand in candidates:
        try:
            r = cand.resolve()
        except OSError:
            continue
        if (r / 'lib' / 'libQt6Core.so.6').exists() and (r / 'plugins').is_dir() and (r / 'qml').is_dir():
            return r

    raise RuntimeError(
        'Could not locate Qt 6.8 root directory (pass --qt-root or set QT_ROOT_DIR / Qt6_DIR).'
    )


def copy_file(src: Path, dst: Path, mode: int | None = None) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    real = src.resolve()
    shutil.copy2(real, dst)
    if mode is not None:
        os.chmod(dst, mode)


def copy_qml_tree(src_dir: Path, dst_dir: Path) -> list[Path]:
    copied_sos: list[Path] = []
    if not src_dir.is_dir():
        return copied_sos
    for item in sorted(src_dir.rglob('*')):
        if not item.is_file():
            continue
        if any(item.name.endswith(s) for s in SKIP_SUFFIXES):
            continue
        rel = item.relative_to(src_dir)
        # Skip designer/tooling extras inside Controls
        if 'designer' in rel.parts:
            continue
        dst = dst_dir / rel
        is_so = '.so' in item.name
        copy_file(item, dst, 0o755 if is_so else 0o644)
        if is_so:
            copied_sos.append(dst)
    return copied_sos


def ldd_deps(elf: Path, qt_lib_dir: Path) -> list[tuple[str, Path]]:
    env = os.environ.copy()
    existing = env.get('LD_LIBRARY_PATH', '')
    env['LD_LIBRARY_PATH'] = f'{qt_lib_dir}:{existing}' if existing else str(qt_lib_dir)
    try:
        out = subprocess.check_output(['ldd', str(elf)], text=True, stderr=subprocess.DEVNULL, env=env)
    except Exception:
        return []
    deps: list[tuple[str, Path]] = []
    for line in out.splitlines():
        m = re.match(r'\s*(\S+)\s+=>\s+(\S+)\s+\(', line)
        if not m:
            continue
        soname, resolved = m.group(1), Path(m.group(2))
        try:
            real = resolved.resolve()
        except OSError:
            continue
        if qt_lib_dir in real.parents or real.parent == qt_lib_dir:
            deps.append((soname, real))
    return deps


def bundle_qt(qt_root: Path, stage_qt_studio: Path) -> None:
    bin_dir = stage_qt_studio / 'bin'
    binaries = [bin_dir / 'lull-studio', bin_dir / 'lull-stage']
    for b in binaries:
        if not b.is_file():
            raise FileNotFoundError(f'Missing staged binary: {b}')

    qt_lib_src = (qt_root / 'lib').resolve()
    qt_plugins_src = qt_root / 'plugins'
    qt_qml_src = qt_root / 'qml'

    out_qt = stage_qt_studio / 'qt6'
    out_lib = out_qt / 'lib'
    out_plugins = out_qt / 'plugins'
    out_qml = out_qt / 'qml'
    out_lib.mkdir(parents=True, exist_ok=True)
    out_plugins.mkdir(parents=True, exist_ok=True)
    out_qml.mkdir(parents=True, exist_ok=True)

    scan_queue: list[Path] = list(binaries)

    # 1. Copy Qt plugins
    for group, allowlist in PLUGIN_GROUPS.items():
        g_src = qt_plugins_src / group
        if not g_src.is_dir():
            continue
        for item in sorted(g_src.iterdir()):
            if not item.is_file() or not item.name.endswith('.so'):
                continue
            if allowlist is not None and item.name not in allowlist:
                continue
            dst = out_plugins / group / item.name
            copy_file(item, dst, 0o755)
            scan_queue.append(dst)

    # 2. Copy root QtQuick qmldir + plugin and required QML subdirs
    for fname in ('qmldir', 'libqtquick2plugin.so'):
        src = qt_qml_src / 'QtQuick' / fname
        if src.is_file():
            dst = out_qml / 'QtQuick' / fname
            is_so = fname.endswith('.so')
            copy_file(src, dst, 0o755 if is_so else 0o644)
            if is_so:
                scan_queue.append(dst)

    for sub in QML_SUBDIRS:
        scan_queue.extend(copy_qml_tree(qt_qml_src / sub, out_qml / sub))

    # 3. Iteratively resolve and copy all Qt6 / ICU shared libraries from qt_root/lib
    bundled_libs: dict[str, Path] = {}
    idx = 0
    while idx < len(scan_queue):
        target = scan_queue[idx]
        idx += 1
        for soname, real_path in ldd_deps(target, qt_lib_src):
            if soname in bundled_libs:
                continue
            dst = out_lib / soname
            copy_file(real_path, dst, 0o755)
            bundled_libs[soname] = dst
            scan_queue.append(dst)

    # 4. Write qt.conf next to lull-studio & lull-stage
    qt_conf = bin_dir / 'qt.conf'
    qt_conf.write_text(
        '[Paths]\n'
        'Prefix = ../qt6\n'
        'Libraries = lib\n'
        'Plugins = plugins\n'
        'Imports = qml\n'
        'Qml2Imports = qml\n',
        encoding='utf-8',
    )
    os.chmod(qt_conf, 0o644)

    # 5. Strip build-machine RPATH when patchelf is available
    patchelf = shutil.which('patchelf')
    if patchelf:
        for b in binaries:
            subprocess.run([patchelf, '--set-rpath', '$ORIGIN/../qt6/lib', str(b)], check=True)

    # 6. Verify both binaries resolve every Qt6/ICU library from our bundled qt6/lib
    clean_env = {k: v for k, v in os.environ.items() if k != 'LD_LIBRARY_PATH'}
    out_lib_resolved = out_lib.resolve()
    for b in binaries:
        out = subprocess.check_output(['ldd', str(b)], text=True, env=clean_env)
        for line in out.splitlines():
            if 'not found' in line:
                raise RuntimeError(f'Unresolved library in {b.name}: {line.strip()}')
            if ('libQt6' in line or 'libicu' in line) and '=>' in line:
                resolved = Path(line.split('=>', 1)[1].strip().split()[0]).resolve()
                if resolved.parent != out_lib_resolved:
                    raise RuntimeError(
                        f'{b.name} resolved {line.strip()} outside bundled {out_lib_resolved}!'
                    )

    total_mb = sum(p.stat().st_size for p in out_qt.rglob('*') if p.is_file()) / (1024 * 1024)
    print(f'Bundled Qt 6.8 runtime ({len(bundled_libs)} libs, {total_mb:.1f} MiB uncompressed) into {out_qt}')


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description='Bundle Qt 6.8 runtime into staged Lull qt_studio directory.')
    ap.add_argument('--stage-root', required=True, type=Path, help='Path to staged .../lib/lull/qt_studio')
    ap.add_argument('--qt-root', default=None, help='Path to Qt 6.8 prefix (e.g. .../6.8.3/gcc_64)')
    args = ap.parse_args(argv)
    stage_root = args.stage_root.resolve()
    qt_root = detect_qt_root(args.qt_root, [stage_root / 'bin' / 'lull-studio', stage_root / 'bin' / 'lull-stage'])
    bundle_qt(qt_root, stage_root)
    return 0


if __name__ == '__main__':
    sys.exit(main())
