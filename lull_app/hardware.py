"""Hardware display brightness guard & opt-in KDE global shortcuts helper for Lull."""
from __future__ import annotations

import atexit
from contextlib import suppress
import os
from pathlib import Path
import re
import shutil
import subprocess


def _xdg_config_dir() -> Path:
    base = Path(os.environ.get('XDG_CONFIG_HOME', ''))
    return base if base.is_absolute() else Path.home() / '.config'


def _xdg_data_dir() -> Path:
    base = Path(os.environ.get('XDG_DATA_HOME', ''))
    return base if base.is_absolute() else Path.home() / '.local/share'


def _run_cmd(cmd: list[str], timeout: float = 2.0) -> subprocess.CompletedProcess | None:
    try:
        return subprocess.run(
            cmd,
            capture_output=True,
            text=True,
            timeout=timeout,
            check=False,
        )
    except (OSError, subprocess.SubprocessError):
        return None


class HardwareBrightnessGuard:
    """Context manager that snapshots laptop/HDMI brightness and always restores exact levels."""

    def __init__(self, backlight_root: Path | None = None):
        self.backlight_root = backlight_root or Path('/sys/class/backlight')
        self._laptop_backend: str | None = None  # 'brightnessctl' | 'sysfs'
        self._laptop_device: str | None = None
        self._laptop_prev: int | None = None
        self._laptop_sysfs_path: Path | None = None
        self._ddc_prev: int | None = None
        self._snapshotted = False
        self._atexit_registered = False

    def snapshot(self) -> None:
        if self._snapshotted:
            return
        self._snapshotted = True

        # 1. Laptop backlight via brightnessctl -m or /sys/class/backlight/*
        bctl = shutil.which('brightnessctl')
        if bctl:
            res = _run_cmd([bctl, '-m'], timeout=2.0)
            if res and res.returncode == 0 and res.stdout.strip():
                parts = res.stdout.strip().splitlines()[0].split(',')
                if len(parts) >= 3:
                    with suppress(ValueError):
                        self._laptop_prev = int(parts[2])
                        self._laptop_device = parts[0]
                        self._laptop_backend = 'brightnessctl'

        if self._laptop_backend is None and self.backlight_root.is_dir():
            for dev in sorted(self.backlight_root.iterdir()):
                bright = dev / 'brightness'
                if bright.is_file():
                    with suppress(OSError, ValueError):
                        self._laptop_prev = int(bright.read_text().strip())
                        self._laptop_sysfs_path = bright
                        self._laptop_backend = 'sysfs'
                        break

        # 2. External HDMI monitor via ddcutil getvcp 10 --terse (2s timeout, optional)
        ddc = shutil.which('ddcutil')
        if ddc:
            res = _run_cmd([ddc, 'getvcp', '10', '--terse'], timeout=2.0)
            if res and res.returncode == 0:
                match = re.search(r'\bVCP\s+10\s+[A-Z]+\s+(\d+)\s+(\d+)', res.stdout)
                if match:
                    with suppress(ValueError):
                        self._ddc_prev = int(match.group(1))

        if not self._atexit_registered:
            atexit.register(self.restore)
            self._atexit_registered = True

    def dim_for_night(self, factor: float = 0.55) -> None:
        """Snapshot current brightness if needed and dim laptop + external display."""
        self.snapshot()
        clamped = max(0.05, min(1.0, float(factor)))

        if self._laptop_prev is not None:
            target = max(1, round(self._laptop_prev * clamped))
            if self._laptop_backend == 'brightnessctl':
                bctl = shutil.which('brightnessctl')
                if bctl:
                    cmd = [bctl]
                    if self._laptop_device:
                        cmd.extend(('-d', self._laptop_device))
                    cmd.extend(('set', str(target)))
                    _run_cmd(cmd, timeout=2.0)
            elif self._laptop_backend == 'sysfs' and self._laptop_sysfs_path is not None:
                if os.access(self._laptop_sysfs_path, os.W_OK):
                    with suppress(OSError):
                        self._laptop_sysfs_path.write_text(f'{target}\n')

        if self._ddc_prev is not None:
            ddc = shutil.which('ddcutil')
            if ddc:
                target_ddc = max(1, round(self._ddc_prev * clamped))
                _run_cmd([ddc, 'setvcp', '10', str(target_ddc)], timeout=2.0)

    def restore(self) -> None:
        """Restore exact prior brightness levels (idempotent, never raises)."""
        if self._laptop_prev is not None:
            val = self._laptop_prev
            self._laptop_prev = None
            if self._laptop_backend == 'brightnessctl':
                bctl = shutil.which('brightnessctl')
                if bctl:
                    cmd = [bctl]
                    if self._laptop_device:
                        cmd.extend(('-d', self._laptop_device))
                    cmd.extend(('set', str(val)))
                    _run_cmd(cmd, timeout=2.0)
            elif self._laptop_backend == 'sysfs' and self._laptop_sysfs_path is not None:
                if os.access(self._laptop_sysfs_path, os.W_OK):
                    with suppress(OSError):
                        self._laptop_sysfs_path.write_text(f'{val}\n')

        if self._ddc_prev is not None:
            ddc_val = self._ddc_prev
            self._ddc_prev = None
            ddc = shutil.which('ddcutil')
            if ddc:
                _run_cmd([ddc, 'setvcp', '10', str(ddc_val)], timeout=2.0)

        if self._atexit_registered:
            with suppress(Exception):
                atexit.unregister(self.restore)
            self._atexit_registered = False

    def __enter__(self) -> HardwareBrightnessGuard:
        self.snapshot()
        return self

    def __exit__(self, _exc_type, _exc, _tb) -> None:
        self.restore()


SHORTCUT_SPECS = (
    ('lull-studio.desktop', 'lull --studio', 'Launch Lull Studio', 'Meta+Shift+S'),
    ('lull-saver.desktop', 'lull --saver', 'Start Lull Screensaver', 'Meta+Shift+Z'),
)


def _update_ini_group_key(path: Path, group: str, key: str, value: str | None) -> None:
    """Surgically set or remove key in [group] without altering any other sections/keys."""
    lines = path.read_text(encoding='utf-8').splitlines(keepends=True) if path.is_file() else []
    header = f'[{group}]'
    in_group = False
    group_start = -1
    group_end = len(lines)
    key_idx = -1

    for idx, line in enumerate(lines):
        stripped = line.strip()
        if stripped.startswith('[') and stripped.endswith(']'):
            if in_group:
                group_end = idx
                break
            if stripped == header:
                in_group = True
                group_start = idx
        elif in_group and '=' in stripped and not stripped.startswith('#'):
            k = stripped.split('=', 1)[0].strip()
            if k == key:
                key_idx = idx

    if value is None:
        if key_idx >= 0:
            del lines[key_idx]
    else:
        entry = f'{key}={value}\n'
        if key_idx >= 0:
            lines[key_idx] = entry
        elif group_start >= 0:
            lines.insert(group_end, entry)
        else:
            if lines and not lines[-1].endswith('\n'):
                lines[-1] += '\n'
            if lines and lines[-1].strip():
                lines.append('\n')
            lines.extend([f'{header}\n', entry])

    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(''.join(lines), encoding='utf-8')


def _reload_kglobalaccel() -> None:
    qdbus = shutil.which('qdbus6') or shutil.which('qdbus')
    service, path, method = 'org.kde.kglobalaccel', '/kglobalaccel', 'org.kde.KGlobalAccel.reloadConfig'
    if qdbus:
        result = _run_cmd([qdbus, service, path, method], timeout=2.0)
        if result is not None and result.returncode == 0:
            return
    if dbus_send := shutil.which('dbus-send'):
        _run_cmd([dbus_send, '--session', '--print-reply', f'--dest={service}', path, method], timeout=2.0)


def shortcuts_cmd(action: str = 'status') -> int:
    """Manage opt-in KDE global shortcuts (Meta+Shift+S -> studio, Meta+Shift+Z -> saver)."""
    if action not in ('status', 'install', 'remove'):
        raise ValueError(f'Unknown shortcuts action: {action}')

    apps_dir = _xdg_data_dir() / 'applications'
    kglobal_rc = _xdg_config_dir() / 'kglobalshortcutsrc'
    kwrite = shutil.which('kwriteconfig5')

    if action == 'status':
        installed = all((apps_dir / desktop_id).is_file() for desktop_id, *_ in SHORTCUT_SPECS)
        rc_text = kglobal_rc.read_text(encoding='utf-8') if kglobal_rc.is_file() else ''
        active = installed and all(f'[{desktop_id}]' in rc_text for desktop_id, *_ in SHORTCUT_SPECS)
        state = 'installed' if active else 'not installed'
        print(f'lull shortcuts: {state} (Meta+Shift+S -> lull --studio, Meta+Shift+Z -> lull --saver)')
        return 0

    if action == 'install':
        apps_dir.mkdir(parents=True, exist_ok=True)
        for desktop_id, exec_cmd, title, combo in SHORTCUT_SPECS:
            desktop_path = apps_dir / desktop_id
            desktop_body = (
                '[Desktop Entry]\n'
                'Type=Application\n'
                f'Name={title}\n'
                f'Exec={exec_cmd}\n'
                'Icon=preferences-desktop-screensaver\n'
                'NoDisplay=true\n'
                'Categories=Utility;\n'
            )
            desktop_path.write_text(desktop_body, encoding='utf-8')
            shortcut_val = f'{combo},none,{title}'
            if kwrite:
                _run_cmd([kwrite, '--file', str(kglobal_rc), '--group', desktop_id,
                          '--key', '_launch', shortcut_val], timeout=2.0)
            else:
                _update_ini_group_key(kglobal_rc, desktop_id, '_launch', shortcut_val)
        _reload_kglobalaccel()
        print('lull shortcuts: installed Meta+Shift+S (Studio) and Meta+Shift+Z (Screensaver)')
        return 0

    # action == 'remove'
    for desktop_id, *_ in SHORTCUT_SPECS:
        with suppress(OSError):
            (apps_dir / desktop_id).unlink(missing_ok=True)
        if kwrite:
            _run_cmd([kwrite, '--file', str(kglobal_rc), '--group', desktop_id,
                      '--key', '_launch', '--delete'], timeout=2.0)
        else:
            _update_ini_group_key(kglobal_rc, desktop_id, '_launch', None)
    _reload_kglobalaccel()
    print('lull shortcuts: removed')
    return 0
