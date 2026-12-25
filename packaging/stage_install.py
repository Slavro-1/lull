#!/usr/bin/env python3
"""Stage Lull (Living Canvas) files into DESTDIR/PREFIX for .deb, .rpm, Arch, or portable tarballs.

Uses only the Python standard library and reads the canonical installer/program-files.tsv manifest.
"""
import argparse
import os
from pathlib import Path
import shutil
import sys

ROOT = Path(__file__).resolve().parents[1]

DESKTOP_TEMPLATE = """[Desktop Entry]
Type=Application
Name=Lull
GenericName=Living Canvas — Ambient Worlds & Soundscapes
Comment=Open Lull Studio to browse ambient worlds, mix procedural soundscapes, and manage live wallpapers
Exec={prefix}/bin/lull-config
TryExec={prefix}/bin/lull-config
Icon=lull
Categories=Graphics;2DGraphics;
Keywords=screensaver;wallpaper;ambient;shader;opengl;lull;living canvas;soundscape;
Terminal=false
StartupWMClass=lull
Actions=Studio;Saver;Wallpaper;Ambient;Snooze;

[Desktop Action Studio]
Name=Open Lull Studio
Exec={prefix}/bin/lull --studio

[Desktop Action Saver]
Name=Start Screensaver Now
Exec={prefix}/bin/lull --saver

[Desktop Action Wallpaper]
Name=Toggle Live Wallpaper
Exec={prefix}/bin/lull wallpaper toggle

[Desktop Action Ambient]
Name=Toggle Ambient Soundscape
Exec={prefix}/bin/lull --ambient --toggle

[Desktop Action Snooze]
Name=Snooze Auto-Idle (1 hour)
Exec={prefix}/bin/lull-idle --pause 60
"""


def read_manifest(root: Path) -> list[tuple[str, str]]:
    manifest = root / 'installer' / 'program-files.tsv'
    entries: list[tuple[str, str]] = []
    for raw in manifest.read_text(encoding='utf-8').splitlines():
        line = raw.strip()
        if not line or line.startswith('#'):
            continue
        src, dst = line.split('\t')
        entries.append((src, dst))
    return entries


def install_file(src: Path, dst: Path, mode: int) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)
    os.chmod(dst, mode)


def stage(destdir: Path, prefix: str, include_desktop: bool = True, doc_dir: bool = True) -> None:
    prefix_rel = prefix.lstrip('/')
    base = destdir / prefix_rel if prefix_rel else destdir
    exec_prefix = '/' + prefix_rel if prefix_rel else ''

    for src_rel, dst_rel in read_manifest(ROOT):
        src = ROOT / src_rel
        if not src.is_file():
            raise FileNotFoundError(f'Missing payload file {src} (build engine first: make -C engine all)')
        dst = base / dst_rel
        is_exec = (
            dst_rel.startswith('bin/')
            or dst_rel in ('lib/lull/qt_studio/bin/lull-stage', 'lib/lull/qt_studio/bin/lull-studio')
            or dst_rel.endswith('.so')
        )
        install_file(src, dst, 0o755 if is_exec else 0o644)

    if include_desktop:
        desktop_dst = base / 'share' / 'applications' / 'lull.desktop'
        desktop_dst.parent.mkdir(parents=True, exist_ok=True)
        desktop_dst.write_text(DESKTOP_TEMPLATE.format(prefix=exec_prefix or '/usr'), encoding='utf-8')
        os.chmod(desktop_dst, 0o644)

        icon_src = ROOT / 'assets' / 'icons' / 'lull.svg'
        if icon_src.is_file():
            install_file(
                icon_src,
                base / 'share' / 'icons' / 'hicolor' / 'scalable' / 'apps' / 'lull.svg',
                0o644,
            )

        symbolic_src = ROOT / 'assets' / 'icons' / 'lull-symbolic.svg'
        if symbolic_src.is_file():
            for category in ('apps', 'status'):
                install_file(
                    symbolic_src,
                    base / 'share' / 'icons' / 'hicolor' / 'scalable' / category / 'lull-symbolic.svg',
                    0o644,
                )

        meta_src = ROOT / 'packaging' / 'io.github.slavro_1.lull.metainfo.xml'
        if meta_src.is_file():
            install_file(
                meta_src,
                base / 'share' / 'metainfo' / 'io.github.slavro_1.lull.metainfo.xml',
                0o644,
            )

    if doc_dir:
        install_file(
            ROOT / 'packaging' / 'debian-copyright',
            base / 'share' / 'doc' / 'lull' / 'copyright',
            0o644,
        )
        license_dir = base / 'share' / 'licenses' / 'lull'
        install_file(ROOT / 'LICENSE', license_dir / 'LICENSE', 0o644)
        for license_text in sorted((ROOT / 'LICENSES').glob('*.txt')):
            install_file(license_text, license_dir / license_text.name, 0o644)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description='Stage Lull files into DESTDIR/PREFIX.')
    ap.add_argument('--destdir', required=True, type=Path)
    ap.add_argument('--prefix', default='/usr')
    ap.add_argument('--no-desktop', action='store_true')
    ap.add_argument('--no-doc', action='store_true')
    args = ap.parse_args(argv)
    stage(args.destdir.resolve(), args.prefix, include_desktop=not args.no_desktop, doc_dir=not args.no_doc)
    return 0


if __name__ == '__main__':
    sys.exit(main())
