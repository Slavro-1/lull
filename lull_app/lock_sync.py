"""Sonoma-style KDE lock-screen wallpaper continuity bridge for Lull."""
from __future__ import annotations

from contextlib import suppress
import json
import os
from pathlib import Path

from . import studio

LOCK_GROUP = '[Greeter][Wallpaper][org.kde.image][General]'


def _xdg_config_dir() -> Path:
    base = Path(os.environ.get('XDG_CONFIG_HOME', ''))
    return base if base.is_absolute() else Path.home() / '.config'


def _xdg_cache_dir() -> Path:
    base = Path(os.environ.get('XDG_CACHE_HOME', ''))
    return base if base.is_absolute() else Path.home() / '.cache'


def _kscreenlockerrc_path() -> Path:
    return _xdg_config_dir() / 'kscreenlockerrc'


def _prev_lockscreen_path() -> Path:
    return _xdg_cache_dir() / 'lull' / 'prev_lockscreen.json'


def _lockscreen_png_path() -> Path:
    return _xdg_cache_dir() / 'lull' / 'lockscreen_world.png'


def _read_lockscreen_image(path: Path) -> tuple[bool, str]:
    """Read ONLY [Greeter][Wallpaper][org.kde.image][General] Image without touching any other key."""
    if not path.is_file():
        return False, ''
    in_group = False
    for line in path.read_text(encoding='utf-8').splitlines():
        stripped = line.strip()
        if stripped.startswith('[') and stripped.endswith(']'):
            in_group = stripped == LOCK_GROUP
        elif in_group and '=' in stripped and not stripped.startswith('#'):
            key, val = stripped.split('=', 1)
            if key.strip() == 'Image':
                return True, val.strip()
    return False, ''


def _write_lockscreen_image(path: Path, image_value: str | None) -> None:
    """Surgically update or remove ONLY Image= in [Greeter][Wallpaper][org.kde.image][General].

    Never touches [Daemon], Autolock, Timeout, or any other section/key.
    """
    lines = path.read_text(encoding='utf-8').splitlines(keepends=True) if path.is_file() else []
    in_group = False
    group_start = -1
    group_end = len(lines)
    image_idx = -1

    for idx, line in enumerate(lines):
        stripped = line.strip()
        if stripped.startswith('[') and stripped.endswith(']'):
            if in_group:
                group_end = idx
                break
            if stripped == LOCK_GROUP:
                in_group = True
                group_start = idx
        elif in_group and '=' in stripped and not stripped.startswith('#'):
            if stripped.split('=', 1)[0].strip() == 'Image':
                image_idx = idx

    if image_value is None:
        if image_idx >= 0:
            del lines[image_idx]
    else:
        entry = f'Image={image_value}\n'
        if image_idx >= 0:
            lines[image_idx] = entry
        elif group_start >= 0:
            lines.insert(group_end, entry)
        else:
            if lines and not lines[-1].endswith('\n'):
                lines[-1] += '\n'
            if lines and lines[-1].strip():
                lines.append('\n')
            lines.extend([f'{LOCK_GROUP}\n', entry])

    studio._atomic_write(path, ''.join(lines).encode('utf-8'))


def lock_sync_cmd(action: str = 'status', world: str | None = None) -> int:
    """Apply, restore, or report status of KDE lock-screen wallpaper sync."""
    if action not in ('status', 'apply', 'restore'):
        raise ValueError(f'Unknown lock-sync action: {action}')

    prev_path = _prev_lockscreen_path()
    rc_path = _kscreenlockerrc_path()

    if action == 'status':
        if prev_path.is_file():
            with suppress(OSError, ValueError, TypeError):
                data = json.loads(prev_path.read_text(encoding='utf-8'))
                synced_world = data.get('world', '')
                print(f'lull lock-sync: active (world={synced_world})')
                return 0
        print('lull lock-sync: inactive')
        return 0

    if action == 'apply':
        target_world = (world or '').strip() or str(studio.load_settings().get('world') or '').strip() or 'alcove'
        png_path = _lockscreen_png_path()
        png_path.parent.mkdir(parents=True, exist_ok=True)
        rc = studio.export_world(target_world, png_path, mode='png')
        if rc != 0:
            return rc

        if not prev_path.is_file():
            had_image, prev_image = _read_lockscreen_image(rc_path)
            studio._write_json(prev_path, {
                'had_image': had_image,
                'image': prev_image,
                'world': target_world,
                'output': str(png_path),
            })
        else:
            with suppress(OSError, ValueError, TypeError):
                data = json.loads(prev_path.read_text(encoding='utf-8'))
                data['world'] = target_world
                studio._write_json(prev_path, data)

        _write_lockscreen_image(rc_path, f'file://{png_path}')
        print(f'lull lock-sync: applied (world={target_world})')
        return 0

    # action == 'restore'
    if prev_path.is_file():
        with suppress(OSError, ValueError, TypeError):
            data = json.loads(prev_path.read_text(encoding='utf-8'))
            if data.get('had_image'):
                _write_lockscreen_image(rc_path, str(data.get('image', '')))
            else:
                _write_lockscreen_image(rc_path, None)
        with suppress(OSError):
            prev_path.unlink(missing_ok=True)
    print('lull lock-sync: restored previous lockscreen wallpaper')
    return 0
